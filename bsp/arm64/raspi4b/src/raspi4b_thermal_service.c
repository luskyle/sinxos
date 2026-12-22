/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_service.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"
#include "sinxos/errno.h"
#include "sinxos/libs/clock.h"
#include "sinxos/string.h"

#include "raspi4b_thermal.h"
#include "raspi4b_thermal_guard.h"
#include "raspi4b_thermal_service.h"

static struct raspi4b_thermal_guard_s g_guard;

int raspi4b_thermal_service_start(void)
{
  if (g_guard.identity != NULL)
    {
      return -EBUSY;
    }
  const struct raspi4b_thermal_guard_config_s config =
    {
      80000, 75000, 85000, 80000,
      (unsigned long)(USEC_PER_TICK != 0 ? 1000000u / USEC_PER_TICK : 1u),
      3, NULL, NULL
    };
  int ret = raspi4b_thermal_guard_initialize(&g_guard, &config);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_thermal_guard_start(&g_guard);
  if (ret < 0)
    {
      (void)raspi4b_thermal_guard_uninitialize(&g_guard);
      return ret;
    }
  return 0;
}

int raspi4b_thermal_service_status(struct raspi4b_thermal_status_s *status)
{
  if (status == NULL)
    {
      return -EINVAL;
    }
  struct raspi4b_thermal_status_s result;
  memset(&result, 0, sizeof(result));
  if (g_guard.identity != NULL)
    {
      struct raspi4b_thermal_guard_event_s events;
      struct raspi4b_thermal_worker_stats_s stats;
      int ret = raspi4b_thermal_guard_snapshot(&g_guard, &events, &stats);
      if (ret < 0)
        {
          return ret;
        }
      result.guard_active = true;
      result.millidegrees = events.millidegrees;
      result.samples = events.samples;
      result.warnings = events.warnings;
      result.criticals = events.criticals;
      result.faults = events.faults;
      result.level = stats.monitor.level;
      result.last_action = events.last_action;
      result.last_error = stats.last_error;
    }
  else
    {
      struct bcm2711_thermal_s sensor;
      uint32_t raw;
      uint32_t code;
      int millidegrees;
      int ret = raspi4b_thermal_get_sensor(&sensor);
      if (ret == 0)
        {
          ret = bcm2711_thermal_read(&sensor, &raw, &code, &millidegrees);
        }
      if (ret < 0)
        {
          return ret;
        }
      result.millidegrees = millidegrees;
      result.raw = raw;
      result.level = BCM2711_THERMAL_MONITOR_NORMAL;
    }
  *status = result;
  return 0;
}
