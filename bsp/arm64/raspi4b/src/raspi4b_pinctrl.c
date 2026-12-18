/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pinctrl.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arm64/barriers.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_gpio.h"
#include "raspi4b_pinctrl.h"

static struct bcm2711_pinctrl_s g_pinctrl;
static struct raspi4b_gpio_window_s g_window;

static int pin_read(void *context, unsigned int offset, uint32_t *value)
{
  struct bcm2711_gpio_s *gpio = context;
  if (value == NULL || (offset & 3u) != 0 ||
      offset >= BCM2711_PINCTRL_SIZE || gpio == NULL ||
      gpio->base == NULL || gpio->size < BCM2711_PINCTRL_SIZE)
    {
      return -EINVAL;
    }
  *value = gpio->base[offset / sizeof(uint32_t)];
  return 0;
}

static int pin_write_disabled(void *context, unsigned int offset,
                              uint32_t value)
{
  (void)context;
  (void)offset;
  (void)value;
  return -EPERM;
}

static void pin_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

int raspi4b_pinctrl_initialize(void)
{
  struct bcm2711_gpio_s *gpio;
  struct raspi4b_gpio_window_s window;
  struct bcm2711_pinctrl_ops_s ops =
  {
    .read = pin_read,
    .write = pin_write_disabled,
    .barrier = pin_barrier
  };
  int ret;

  if (g_pinctrl.gpio != NULL)
    {
      return 0;
    }
  ret = raspi4b_gpio_pinctrl_prepare(&window);
  if (ret < 0)
    {
      return ret;
    }
  gpio = raspi4b_gpio_controller();
  if (gpio == NULL || gpio->size < BCM2711_PINCTRL_SIZE ||
      (uintptr_t)gpio->base != window.base || gpio->size != window.access_size)
    {
      return -EINVAL;
    }
  ops.context = gpio;
  ret = bcm2711_pinctrl_initialize(&g_pinctrl, gpio, &ops);
  if (ret == 0)
    {
      g_window = window;
    }
  return ret;
}

int raspi4b_pinctrl_read(unsigned int pin, struct bcm2711_pin_state_s *state)
{
  if (pin < RASPI4B_PIN_FIRST || pin > RASPI4B_PIN_LAST || state == NULL)
    {
      return -EINVAL;
    }
  if (g_pinctrl.gpio == NULL)
    {
      return -ENODEV;
    }
  return bcm2711_pinctrl_read(&g_pinctrl, pin, state);
}

int raspi4b_pinctrl_snapshot(struct raspi4b_pinctrl_snapshot_s *snapshot)
{
  unsigned int pin;
  int ret;
  if (snapshot == NULL)
    {
      return -EINVAL;
    }
  memset(snapshot, 0, sizeof(*snapshot));
  ret = raspi4b_pinctrl_initialize();
  if (ret == 0)
    {
      snapshot->window = g_window;
    }
  for (pin = RASPI4B_PIN_FIRST; ret == 0 && pin <= RASPI4B_PIN_LAST; pin++)
    {
      ret = raspi4b_pinctrl_read(pin, &snapshot->pins[pin - RASPI4B_PIN_FIRST]);
      if (ret == 0)
        {
          snapshot->count++;
        }
    }
  return ret;
}
