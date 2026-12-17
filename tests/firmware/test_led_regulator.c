/****************************************************************************
 * tests/firmware/test_led_regulator.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "drivers/leds/gpio_led.h"
#include "drivers/regulator/regulator_gpio.h"

static bool level;
static bool written;
static bool write_level;
static int level_ret;
static unsigned int last_gpio;

static int get_level(void *context, unsigned int gpio, bool *value)
{
  assert(context == (void *)0x1234);
  last_gpio = gpio;
  if (level_ret < 0)
    {
      return level_ret;
    }

  *value = level;
  return 0;
}

static int set_level(void *context, unsigned int gpio, bool value)
{
  assert(context == (void *)0x1234);
  last_gpio = gpio;
  written = true;
  write_level = value;
  return 0;
}

int main(void)
{
  static const struct gpio_led_ops_s ops = { get_level, set_level };
  struct regulator_gpio_s regulator;
  struct gpio_led_s led;
  uint32_t microvolts;
  bool enabled;
  bool on;

  assert(gpio_led_active_high(0));
  assert(!gpio_led_active_high(1));
  assert(!gpio_led_active_high(0x11));

  led.name = "ACT";
  led.gpio = 42;
  led.active_high = true;
  led.ops = &ops;
  led.context = (void *)0x1234;
  level = true;
  assert(gpio_led_get(&led, &on) == 0 && on && last_gpio == 42);
  level = false;
  assert(gpio_led_get(&led, &on) == 0 && !on);
  level_ret = -EIO;
  assert(gpio_led_get(&led, &on) == -EIO);
  level_ret = 0;

  led.active_high = false;
  level = true;
  assert(gpio_led_get(&led, &on) == 0 && !on);
  level = false;
  assert(gpio_led_get(&led, &on) == 0 && on);
  assert(gpio_led_set(&led, true) == 0 && written && !write_level);
  assert(gpio_led_set(&led, false) == 0 && written && write_level);
  led.ops = NULL;
  assert(gpio_led_get(&led, &on) == -EINVAL);
  assert(gpio_led_set(&led, true) == -EINVAL);

  regulator.has_gpio = false;
  regulator.always_on = true;
  regulator.boot_on = false;
  regulator.fixed_microvolts = 5000000;
  assert(regulator_gpio_get(&regulator, &enabled, &microvolts) == 0);
  assert(enabled && microvolts == 5000000);
  regulator.always_on = false;
  assert(regulator_gpio_get(&regulator, &enabled, &microvolts) == 0);
  assert(!enabled);

  regulator.has_gpio = true;
  regulator.gpio = 4;
  regulator.active_high = true;
  regulator.get_level = get_level;
  regulator.context = (void *)0x1234;
  regulator.state_count = 0;
  regulator.fixed_microvolts = 3300000;
  level = true;
  assert(regulator_gpio_get(&regulator, &enabled, &microvolts) == 0);
  assert(enabled && microvolts == 3300000 && last_gpio == 4);
  level = false;
  assert(regulator_gpio_get(&regulator, &enabled, &microvolts) == 0);
  assert(!enabled);

  regulator.state_count = 2;
  regulator.state_voltage[0] = 1800000;
  regulator.state_value[0] = 1;
  regulator.state_voltage[1] = 3300000;
  regulator.state_value[1] = 0;
  level = true;
  assert(regulator_gpio_get(&regulator, &enabled, &microvolts) == 0);
  assert(enabled && microvolts == 1800000);
  level = false;
  assert(regulator_gpio_get(&regulator, &enabled, &microvolts) == 0);
  assert(enabled && microvolts == 3300000);
  regulator.active_high = false;
  level = false;
  assert(regulator_gpio_get(&regulator, &enabled, &microvolts) == 0);
  assert(enabled && microvolts == 1800000);
  level = true;
  assert(regulator_gpio_get(&regulator, &enabled, &microvolts) == 0);
  assert(enabled && microvolts == 3300000);
  regulator.state_value[0] = 0;
  regulator.state_value[1] = 0;
  level = false;
  assert(regulator_gpio_get(&regulator, &enabled, &microvolts) == -EIO);
  assert(regulator_gpio_get(NULL, &enabled, &microvolts) == -EINVAL);
  assert(regulator_gpio_get(&regulator, NULL, &microvolts) == -EINVAL);
  assert(regulator_gpio_get(&regulator, &enabled, NULL) == -EINVAL);
  level_ret = -ETIMEDOUT;
  assert(regulator_gpio_get(&regulator, &enabled, &microvolts) ==
         -ETIMEDOUT);

  puts("GPIO LED and regulator tests passed.");
  return 0;
}
