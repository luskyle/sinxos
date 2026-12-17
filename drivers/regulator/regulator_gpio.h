/****************************************************************************
 * drivers/regulator/regulator_gpio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define REGULATOR_GPIO_MAX_STATES 4u

struct regulator_gpio_s
{
  bool has_gpio;
  unsigned int gpio;
  bool active_high;
  bool always_on;
  bool boot_on;
  uint32_t fixed_microvolts;

  unsigned int state_count;
  uint32_t state_voltage[REGULATOR_GPIO_MAX_STATES];
  uint32_t state_value[REGULATOR_GPIO_MAX_STATES];

  int (*get_level)(void *context, unsigned int gpio, bool *level);
  void *context;
};

/* Read-only state description for regulator-fixed and regulator-gpio.
 * state_value[] holds the logical GPIO value from the DT states property.
 */

int regulator_gpio_get(const struct regulator_gpio_s *regulator,
                       bool *enabled, uint32_t *microvolts);
