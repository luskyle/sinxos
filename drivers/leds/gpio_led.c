/****************************************************************************
 * drivers/leds/gpio_led.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "gpio_led.h"

bool gpio_led_active_high(uint32_t flags)
{
  return (flags & 1u) == 0;
}

int gpio_led_get(const struct gpio_led_s *led, bool *on)
{
  bool level;
  int ret;

  if (led == NULL || on == NULL || led->ops == NULL ||
      led->ops->get_level == NULL)
    {
      return -EINVAL;
    }

  ret = led->ops->get_level(led->context, led->gpio, &level);
  if (ret < 0)
    {
      return ret;
    }

  *on = (level != 0) == led->active_high;
  return 0;
}

int gpio_led_set(const struct gpio_led_s *led, bool on)
{
  bool level;

  if (led == NULL || led->ops == NULL || led->ops->set_level == NULL)
    {
      return -EINVAL;
    }

  level = on ? led->active_high : !led->active_high;
  return led->ops->set_level(led->context, led->gpio, level);
}
