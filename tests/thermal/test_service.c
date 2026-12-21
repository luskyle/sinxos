/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_thermal_service.h"
#include "bsp/arm64/raspi4b/src/raspi4b_thermal_guard.h"

static struct raspi4b_thermal_guard_s *g_seen;
static unsigned int g_start_calls;
static unsigned int g_snapshot_calls;
static int g_init_error;
static int g_start_error;
static int g_read_error;
int raspi4b_thermal_get_sensor(struct bcm2711_thermal_s *sensor)
{
  assert(sensor != NULL);
  *sensor = (struct bcm2711_thermal_s)
    { .base = 0xfd5d2000u, .size = 0xf00u, .slope = 1000, .offset = -100000 };
  return 0;
}

int bcm2711_thermal_read(const struct bcm2711_thermal_s *sensor,
                         uint32_t *raw, uint32_t *code, int *millidegrees)
{
  assert(sensor != NULL && raw != NULL && code != NULL &&
         millidegrees != NULL);
  if (g_read_error < 0)
    {
      return g_read_error;
    }
  *raw = 0x12345u;
  *code = 0x2345u;
  *millidegrees = 65000;
  return 0;
}

int raspi4b_thermal_guard_initialize(
  struct raspi4b_thermal_guard_s *guard,
  const struct raspi4b_thermal_guard_config_s *config)
{
  assert(guard != NULL && config != NULL &&
         config->warning_millidegrees == 80000 && config->maximum_failures == 3);
  if (g_init_error < 0)
    {
      return g_init_error;
    }
  memset(guard, 0, sizeof(*guard));
  guard->identity = guard;
  g_seen = guard;
  return 0;
}

int raspi4b_thermal_guard_start(struct raspi4b_thermal_guard_s *guard)
{
  assert(guard == g_seen);
  g_start_calls++;
  return g_start_error;
}

int raspi4b_thermal_guard_snapshot(
  const struct raspi4b_thermal_guard_s *guard,
  struct raspi4b_thermal_guard_event_s *events,
  struct raspi4b_thermal_worker_stats_s *stats)
{
  assert(guard == g_seen && events != NULL && stats != NULL);
  g_snapshot_calls++;
  memset(events, 0, sizeof(*events));
  memset(stats, 0, sizeof(*stats));
  events->samples = 12;
  events->warnings = 2;
  events->criticals = 1;
  events->faults = 0;
  events->millidegrees = 70000;
  events->last_action = BCM2711_THERMAL_MONITOR_ENTERED_WARNING;
  stats->monitor.level = BCM2711_THERMAL_MONITOR_WARNING;
  stats->last_error = -EIO;
  return 0;
}

int raspi4b_thermal_guard_uninitialize(struct raspi4b_thermal_guard_s *guard)
{
  assert(guard == g_seen);
  memset(guard, 0, sizeof(*guard));
  g_seen = NULL;
  return 0;
}

int main(void)
{
  struct raspi4b_thermal_status_s status;
  assert(raspi4b_thermal_service_status(NULL) == -EINVAL);
  assert(raspi4b_thermal_service_status(&status) == 0);
  assert(!status.guard_active && status.millidegrees == 65000 &&
         status.raw == 0x12345u && g_snapshot_calls == 0);
  g_read_error = -EIO;
  assert(raspi4b_thermal_service_status(&status) == -EIO);
  g_read_error = 0;
  g_init_error = -ENODEV;
  assert(raspi4b_thermal_service_start() == -ENODEV);
  g_init_error = 0;
  g_start_error = -EBUSY;
  assert(raspi4b_thermal_service_start() == -EBUSY);
  assert(g_seen == NULL);
  g_start_error = 0;
  assert(raspi4b_thermal_service_start() == 0);
  assert(g_seen != NULL && g_start_calls == 2);
  assert(raspi4b_thermal_service_status(&status) == 0);
  assert(status.guard_active && status.millidegrees == 70000 &&
         status.samples == 12 && status.warnings == 2 &&
         status.criticals == 1 && status.faults == 0 &&
         status.level == BCM2711_THERMAL_MONITOR_WARNING &&
         status.last_action == BCM2711_THERMAL_MONITOR_ENTERED_WARNING &&
         status.last_error == -EIO && g_snapshot_calls == 1);
  puts("Pi 4B thermal service tests passed.");
  return 0;
}
