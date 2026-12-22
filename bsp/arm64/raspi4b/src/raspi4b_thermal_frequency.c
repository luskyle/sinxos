/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_frequency.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"

#include "raspi4b_cpu_frequency.h"
#include "raspi4b_thermal_frequency.h"

int raspi4b_thermal_frequency_action(
  void *argument, const struct bcm2711_thermal_monitor_status_s *status,
  uint8_t action)
{
  if (argument == NULL || status == NULL)
    {
      return -EINVAL;
    }
  uint8_t level;
  switch (action)
    {
      case BCM2711_THERMAL_MONITOR_ENTERED_NORMAL:
        level = RASPI4B_CPU_FREQUENCY_NORMAL;
        break;
      case BCM2711_THERMAL_MONITOR_ENTERED_WARNING:
        level = RASPI4B_CPU_FREQUENCY_WARNING;
        break;
      case BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL:
      case BCM2711_THERMAL_MONITOR_ENTERED_FAULT:
        level = RASPI4B_CPU_FREQUENCY_CRITICAL;
        break;
      default:
        return 0;
    }
  uint32_t actual;
  return raspi4b_cpu_frequency_set_level(argument, level, &actual);
}
