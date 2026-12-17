/****************************************************************************
 * drivers/leds/gpio_led.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct gpio_led_ops_s
{
  int (*get_level)(void *context, unsigned int gpio, bool *level);
  int (*set_level)(void *context, unsigned int gpio, bool level);
};

struct gpio_led_s
{
  const char *name;
  unsigned int gpio;
  bool active_high;
  const struct gpio_led_ops_s *ops;
  void *context;
};

/* GPIO flags bit 0 is GPIO_ACTIVE_LOW in the Linux device-tree binding. */

bool gpio_led_active_high(uint32_t flags);
int gpio_led_get(const struct gpio_led_s *led, bool *on);
int gpio_led_set(const struct gpio_led_s *led, bool on);
