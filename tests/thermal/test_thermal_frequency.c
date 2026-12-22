/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>

#include "bsp/arm64/raspi4b/src/raspi4b_cpu_frequency.h"
#include "bsp/arm64/raspi4b/src/raspi4b_thermal_frequency.h"

static struct raspi4b_cpu_frequency_s g_cpu;
static unsigned int g_calls;
static uint8_t g_level;
static int g_result;

_Thread_local bool test_irq;
_Thread_local unsigned int critical_depth;

int raspi4b_cpu_frequency_initialize(
  struct raspi4b_cpu_frequency_s *controller,
  const struct raspi4b_cpu_frequency_config_s *config)
{
  (void)controller;
  (void)config;
  return -ENOSYS;
}

int raspi4b_cpu_frequency_uninitialize(
  struct raspi4b_cpu_frequency_s *controller)
{
  (void)controller;
  return -ENOSYS;
}

int raspi4b_cpu_frequency_start(struct raspi4b_cpu_frequency_s *controller)
{
  (void)controller;
  return -ENOSYS;
}

int raspi4b_cpu_frequency_stop(struct raspi4b_cpu_frequency_s *controller)
{
  (void)controller;
  return -ENOSYS;
}

int raspi4b_cpu_frequency_recover_close(
  struct raspi4b_cpu_frequency_s *controller)
{
  (void)controller;
  return -ENOSYS;
}

int raspi4b_cpu_frequency_status(
  const struct raspi4b_cpu_frequency_s *controller,
  struct raspi4b_cpu_frequency_status_s *status)
{
  (void)controller;
  (void)status;
  return -ENOSYS;
}

int raspi4b_thermal_guard_initialize(
  struct raspi4b_thermal_guard_s *guard,
  const struct raspi4b_thermal_guard_config_s *config)
{
  (void)guard;
  (void)config;
  return -ENOSYS;
}

int raspi4b_thermal_guard_start(struct raspi4b_thermal_guard_s *guard)
{
  (void)guard;
  return -ENOSYS;
}

int raspi4b_thermal_guard_stop(struct raspi4b_thermal_guard_s *guard)
{
  (void)guard;
  return -ENOSYS;
}

int raspi4b_thermal_guard_recover(struct raspi4b_thermal_guard_s *guard)
{
  (void)guard;
  return -ENOSYS;
}

int raspi4b_thermal_guard_snapshot(
  const struct raspi4b_thermal_guard_s *guard,
  struct raspi4b_thermal_guard_event_s *events,
  struct raspi4b_thermal_worker_stats_s *stats)
{
  (void)guard;
  (void)events;
  (void)stats;
  return -ENOSYS;
}

int raspi4b_thermal_guard_uninitialize(struct raspi4b_thermal_guard_s *guard)
{
  (void)guard;
  return -ENOSYS;
}

int raspi4b_cpu_frequency_set_level(
  struct raspi4b_cpu_frequency_s *controller, uint8_t level,
  uint32_t *actual_hz)
{
  assert(controller == &g_cpu && actual_hz != NULL);
  g_calls++;
  g_level = level;
  *actual_hz = 700000000u;
  return g_result;
}

static void check(uint8_t action, uint8_t expected_level)
{
  struct bcm2711_thermal_monitor_status_s status = { 0 };
  unsigned int before = g_calls;
  assert(raspi4b_thermal_frequency_action(&g_cpu, &status,
                                           action) == 0);
  assert(g_calls == before + 1u && g_level == expected_level);
}

int main(void)
{
  struct bcm2711_thermal_monitor_status_s status = { 0 };
  assert(raspi4b_thermal_frequency_action(NULL, &status,
           BCM2711_THERMAL_MONITOR_ENTERED_NORMAL) == -EINVAL);
  assert(raspi4b_thermal_frequency_action(&g_cpu, NULL,
           BCM2711_THERMAL_MONITOR_ENTERED_NORMAL) == -EINVAL);
  assert(g_calls == 0);

  check(BCM2711_THERMAL_MONITOR_ENTERED_NORMAL,
        RASPI4B_CPU_FREQUENCY_NORMAL);
  check(BCM2711_THERMAL_MONITOR_ENTERED_WARNING,
        RASPI4B_CPU_FREQUENCY_WARNING);
  check(BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL,
        RASPI4B_CPU_FREQUENCY_CRITICAL);
  check(BCM2711_THERMAL_MONITOR_ENTERED_FAULT,
        RASPI4B_CPU_FREQUENCY_CRITICAL);

  unsigned int calls = g_calls;
  assert(raspi4b_thermal_frequency_action(&g_cpu, &status,
           BCM2711_THERMAL_MONITOR_WAIT) == 0 && g_calls == calls);
  assert(raspi4b_thermal_frequency_action(&g_cpu, &status,
           BCM2711_THERMAL_MONITOR_SAMPLED) == 0 && g_calls == calls);
  assert(raspi4b_thermal_frequency_action(&g_cpu, &status,
           BCM2711_THERMAL_MONITOR_SAMPLE_FAILED) == 0 &&
         g_calls == calls);

  g_result = -EUCLEAN;
  assert(raspi4b_thermal_frequency_action(&g_cpu, &status,
           BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL) == -EUCLEAN &&
         g_calls == calls + 1u &&
         g_level == RASPI4B_CPU_FREQUENCY_CRITICAL);

  puts("Pi 4B thermal frequency adapter tests passed.");
  return 0;
}
