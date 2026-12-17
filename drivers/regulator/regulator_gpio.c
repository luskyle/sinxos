/****************************************************************************
 * drivers/regulator/regulator_gpio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "regulator_gpio.h"

int regulator_gpio_get(const struct regulator_gpio_s *regulator,
                       bool *enabled, uint32_t *microvolts)
{
  bool raw;
  bool logical;
  unsigned int i;
  int ret;

  if (regulator == NULL || enabled == NULL || microvolts == NULL)
    {
      return -EINVAL;
    }

  if (!regulator->has_gpio)
    {
      *enabled = regulator->always_on || regulator->boot_on;
      *microvolts = regulator->fixed_microvolts;
      return 0;
    }

  if (regulator->get_level == NULL)
    {
      return -EINVAL;
    }

  ret = regulator->get_level(regulator->context, regulator->gpio, &raw);
  if (ret < 0)
    {
      return ret;
    }

  logical = (raw != 0) == regulator->active_high;
  if (regulator->state_count == 0)
    {
      *enabled = logical;
      *microvolts = regulator->fixed_microvolts;
      return 0;
    }

  for (i = 0; i < regulator->state_count; i++)
    {
      if (regulator->state_value[i] == (logical ? 1u : 0u))
        {
          *enabled = true;
          *microvolts = regulator->state_voltage[i];
          return 0;
        }
    }

  return -EIO;
}
