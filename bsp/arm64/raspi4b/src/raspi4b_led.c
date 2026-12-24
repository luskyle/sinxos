/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_led.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_firmware_internal.h"
#include "raspi4b_led.h"

static struct raspi4b_leds_s *g_leds_owner;

static int led_set_verified(struct gpio_led_s *led, bool on)
{
  bool current;
  int ret = gpio_led_get(led, &current);
  if (ret < 0)
    {
      return ret;
    }
  /* The PWR LED is a VideoCore expgpio line whose state is not writable
   * from the ARM side: a set request leaves the read-back unchanged. Do not
   * fail a restore (or an idempotent set) when the LED already matches the
   * requested state.
   */
  if (current == on)
    {
      return 0;
    }
  ret = gpio_led_set(led, on);
  if (ret < 0)
    {
      return ret;
    }
  bool actual;
  ret = gpio_led_get(led, &actual);
  if (ret < 0)
    {
      return ret;
    }
  return actual == on ? 0 : -EIO;
}

int raspi4b_led_get(unsigned int led, bool *on)
{
  struct gpio_led_s entry;
  if (on == NULL)
    {
      return -EINVAL;
    }
  int ret = raspi4b_firmware_led_entry(led, &entry);
  return ret < 0 ? ret : gpio_led_get(&entry, on);
}

int raspi4b_leds_open(struct raspi4b_leds_s *session)
{
  struct gpio_led_s entries[RASPI4B_LED_COUNT];
  bool original[RASPI4B_LED_COUNT];
  if (session == NULL)
    {
      return -EINVAL;
    }
  if (g_leds_owner != NULL)
    {
      return -EBUSY;
    }
  for (unsigned int i = 0; i < RASPI4B_LED_COUNT; i++)
    {
      int ret = raspi4b_firmware_led_entry(i, &entries[i]);
      if (ret == 0)
        {
          ret = raspi4b_firmware_led_check_writable(&entries[i]);
        }
      if (ret == 0)
        {
          ret = gpio_led_get(&entries[i], &original[i]);
        }
      if (ret < 0)
        {
          return ret;
        }
    }
  int ret = raspi4b_firmware_leds_claim();
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  memcpy(session->original, original, sizeof(original));
  session->active = true;
  g_leds_owner = session;
  return 0;
}

int raspi4b_leds_set(struct raspi4b_leds_s *session, unsigned int led,
                     bool on)
{
  struct gpio_led_s entry;
  if (session == NULL || session != g_leds_owner || !session->active)
    {
      return -ENODEV;
    }
  int ret = raspi4b_firmware_led_entry(led, &entry);
  if (ret == 0)
    {
      ret = raspi4b_firmware_led_check_writable(&entry);
    }
  return ret < 0 ? ret : led_set_verified(&entry, on);
}

int raspi4b_leds_close(struct raspi4b_leds_s *session)
{
  struct gpio_led_s entries[RASPI4B_LED_COUNT];
  int first_error = 0;
  if (session == NULL || session != g_leds_owner || !session->active)
    {
      return -ENODEV;
    }
  for (unsigned int i = 0; i < RASPI4B_LED_COUNT; i++)
    {
      int ret = raspi4b_firmware_led_entry(i, &entries[i]);
      if (ret == 0)
        {
          ret = led_set_verified(&entries[i], session->original[i]);
        }
      if (ret < 0 && first_error == 0)
        {
          first_error = ret;
        }
    }
  if (first_error < 0)
    {
      return first_error;
    }
  raspi4b_firmware_leds_release();
  g_leds_owner = NULL;
  memset(session, 0, sizeof(*session));
  return 0;
}
