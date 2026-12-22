/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "bsp/arm64/raspi4b/src/raspi4b_thermal_guard.h"

_Thread_local bool test_irq;
_Thread_local unsigned int critical_depth;

static struct raspi4b_thermal_worker_config_s g_config;
static struct raspi4b_thermal_worker_s *g_worker;
static struct raspi4b_thermal_worker_stats_s g_stats;
static int g_sensor_error;
static int g_init_error;
static int g_start_error;
static int g_stop_error;
static int g_recover_error;
static int g_uninit_error;
static unsigned int g_starts;
static unsigned int g_stops;
static unsigned int g_recovers;
static unsigned int g_uninits;
static bool g_locked;
static unsigned int g_actions;
static int g_action_result;
static uint8_t g_action_level;

static int action(void *argument,
                  const struct bcm2711_thermal_monitor_status_s *status,
                  uint8_t action)
{
  assert(argument == &g_actions && status != NULL);
  g_actions++;
  g_action_level = action;
  return g_action_result;
}

int raspi4b_thermal_get_sensor(struct bcm2711_thermal_s *sensor)
{
  assert(sensor != NULL && !g_locked);
  if (g_sensor_error < 0)
    {
      return g_sensor_error;
    }
  *sensor = (struct bcm2711_thermal_s)
    { .base = 0xfd5d2000u, .size = 0xf00u, .slope = 1000, .offset = -100000 };
  return 0;
}

int raspi4b_thermal_worker_initialize(
  struct raspi4b_thermal_worker_s *worker,
  const struct raspi4b_thermal_worker_config_s *config)
{
  assert(worker != NULL && config != NULL && !g_locked);
  if (g_init_error < 0)
    {
      return g_init_error;
    }
  g_config = *config;
  g_worker = worker;
  memset(worker, 0, sizeof(*worker));
  worker->identity = worker;
  return 0;
}

int raspi4b_thermal_worker_start(struct raspi4b_thermal_worker_s *worker)
{
  assert(worker == g_worker && !g_locked);
  g_starts++;
  return g_start_error;
}

int raspi4b_thermal_worker_stop(struct raspi4b_thermal_worker_s *worker)
{
  assert(worker == g_worker && !g_locked);
  g_stops++;
  return g_stop_error;
}

int raspi4b_thermal_worker_status(
  const struct raspi4b_thermal_worker_s *worker,
  struct raspi4b_thermal_worker_stats_s *stats)
{
  assert(worker == g_worker && stats != NULL && !g_locked);
  *stats = g_stats;
  return 0;
}

int raspi4b_thermal_worker_recover(struct raspi4b_thermal_worker_s *worker)
{
  assert(worker == g_worker && !g_locked);
  g_recovers++;
  return g_recover_error;
}

int raspi4b_thermal_worker_uninitialize(struct raspi4b_thermal_worker_s *worker)
{
  assert(worker == g_worker && !g_locked);
  g_uninits++;
  if (g_uninit_error == 0)
    {
      memset(worker, 0, sizeof(*worker));
    }
  return g_uninit_error;
}

int main(void)
{
  struct raspi4b_thermal_guard_s guard;
  struct raspi4b_thermal_guard_config_s config =
    { 80000, 75000, 85000, 80000, 1000, 3, action, &g_actions };
  struct raspi4b_thermal_guard_event_s events;
  struct raspi4b_thermal_worker_stats_s stats;
  struct bcm2711_thermal_monitor_status_s status =
    { BCM2711_THERMAL_MONITOR_NORMAL, true, 65000, 0, 0, 1 };
  memset(&guard, 0, sizeof(guard));

  assert(raspi4b_thermal_guard_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_thermal_guard_initialize(&guard, NULL) == -EINVAL);
  g_sensor_error = -ENODEV;
  assert(raspi4b_thermal_guard_initialize(&guard, &config) == -ENODEV);
  g_sensor_error = 0;
  g_init_error = -ENOMEM;
  assert(raspi4b_thermal_guard_initialize(&guard, &config) == -ENOMEM);
  g_init_error = 0;
  assert(raspi4b_thermal_guard_initialize(&guard, &config) == 0);
  assert(guard.identity == &guard && g_config.sensor.base == 0xfd5d2000u &&
         g_config.warning_millidegrees == 80000 &&
         g_config.maximum_failures == 3 && g_config.report != NULL &&
         guard.action == action && guard.action_argument == &g_actions);
  assert(raspi4b_thermal_guard_initialize(&guard, &config) == -EBUSY);
  assert(raspi4b_thermal_guard_start(&guard) == 0 && g_starts == 1);
  assert(raspi4b_thermal_guard_stop(&guard) == 0 && g_stops == 1);

  g_config.report(g_config.report_argument, &status,
                  BCM2711_THERMAL_MONITOR_ENTERED_WARNING);
  assert(g_actions == 1u &&
         g_action_level == BCM2711_THERMAL_MONITOR_ENTERED_WARNING);
  g_config.report(g_config.report_argument, &status,
                  BCM2711_THERMAL_MONITOR_ENTERED_WARNING);
  assert(g_actions == 2u);
  g_config.report(g_config.report_argument, &status,
                  BCM2711_THERMAL_MONITOR_SAMPLED);
  assert(g_actions == 2u);
  status.level = BCM2711_THERMAL_MONITOR_CRITICAL;
  status.millidegrees = 90000;
  g_config.report(g_config.report_argument, &status,
                  BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL);
  assert(g_actions == 3u &&
         g_action_level == BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL);
  status.level = BCM2711_THERMAL_MONITOR_FAULT;
  status.sample_attempts = 8;
  g_action_result = -EIO;
  g_config.report(g_config.report_argument, &status,
                  BCM2711_THERMAL_MONITOR_ENTERED_FAULT);
  assert(g_actions == 4u &&
         g_action_level == BCM2711_THERMAL_MONITOR_ENTERED_FAULT);
  assert(raspi4b_thermal_guard_snapshot(&guard, &events, &stats) == 0);
  assert(events.samples == 8 && events.warnings == 2 &&
         events.criticals == 1 && events.faults == 1 &&
         events.millidegrees == 90000 && events.last_action ==
         BCM2711_THERMAL_MONITOR_ENTERED_FAULT &&
         events.action_failures == 1u && events.last_action_error == -EIO);
  assert(raspi4b_thermal_guard_snapshot(&guard, NULL, &stats) == -EINVAL);
  assert(raspi4b_thermal_guard_recover(&guard) == 0 && g_recovers == 1);
  assert(raspi4b_thermal_guard_snapshot(&guard, &events, &stats) == 0 &&
         events.last_action == BCM2711_THERMAL_MONITOR_WAIT);
  assert(raspi4b_thermal_guard_uninitialize(&guard) == 0 && g_uninits == 1 &&
         guard.identity == NULL);
  assert(raspi4b_thermal_guard_start(&guard) == -ENODEV);
  assert(raspi4b_thermal_guard_stop(&guard) == -ENODEV);
  assert(raspi4b_thermal_guard_recover(&guard) == -ENODEV);
  assert(raspi4b_thermal_guard_uninitialize(&guard) == -ENODEV);
  puts("Pi 4B thermal guard tests passed.");
  return 0;
}
