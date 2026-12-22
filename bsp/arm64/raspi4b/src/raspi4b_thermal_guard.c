/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_guard.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_thermal.h"
#include "raspi4b_thermal_guard.h"

static bool valid(const struct raspi4b_thermal_guard_s *guard)
{
  return guard != NULL && guard->identity == guard;
}

static bool transition(uint8_t action)
{
  return action == BCM2711_THERMAL_MONITOR_ENTERED_NORMAL ||
         action == BCM2711_THERMAL_MONITOR_ENTERED_WARNING ||
         action == BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL ||
         action == BCM2711_THERMAL_MONITOR_ENTERED_FAULT;
}

static void report(void *argument,
                   const struct bcm2711_thermal_monitor_status_s *status,
                   uint8_t action)
{
  struct raspi4b_thermal_guard_s *guard = argument;
  irqstate_t flags = enter_critical_section();
  guard->events.samples = status->sample_attempts;
  guard->events.millidegrees = status->millidegrees;
  guard->events.level = status->level;
  guard->events.last_action = action;
  if (action == BCM2711_THERMAL_MONITOR_ENTERED_WARNING)
    {
      guard->events.warnings++;
    }
  else if (action == BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL)
    {
      guard->events.criticals++;
    }
  else if (action == BCM2711_THERMAL_MONITOR_ENTERED_FAULT)
    {
      guard->events.faults++;
    }
  raspi4b_thermal_guard_action_fn callback = guard->action;
  void *callback_argument = guard->action_argument;
  leave_critical_section(flags);
  if (callback != NULL && transition(action))
    {
      int ret = callback(callback_argument, status, action);
      flags = enter_critical_section();
      guard->events.last_action_error = ret;
      if (ret < 0)
        {
          guard->events.action_failures++;
        }
      leave_critical_section(flags);
    }
}

int raspi4b_thermal_guard_initialize(
  struct raspi4b_thermal_guard_s *guard,
  const struct raspi4b_thermal_guard_config_s *config)
{
  if (guard == NULL || config == NULL || up_interrupt_context())
    {
      return guard == NULL || config == NULL ? -EINVAL : -EPERM;
    }
  if (guard->identity != NULL)
    {
      return -EBUSY;
    }
  struct bcm2711_thermal_s sensor;
  int ret = raspi4b_thermal_get_sensor(&sensor);
  if (ret < 0)
    {
      return ret;
    }
  struct raspi4b_thermal_worker_config_s worker =
    {
      .sensor = sensor,
      .warning_millidegrees = config->warning_millidegrees,
      .warning_clear_millidegrees = config->warning_clear_millidegrees,
      .critical_millidegrees = config->critical_millidegrees,
      .critical_clear_millidegrees = config->critical_clear_millidegrees,
      .sample_ticks = config->sample_ticks,
      .maximum_failures = config->maximum_failures,
      .report = report,
      .report_argument = guard
    };
  memset(guard, 0, sizeof(*guard));
  ret = raspi4b_thermal_worker_initialize(&guard->worker, &worker);
  if (ret < 0)
    {
      memset(guard, 0, sizeof(*guard));
      return ret;
    }
  guard->events.millidegrees = 0;
  guard->events.level = BCM2711_THERMAL_MONITOR_STARTING;
  guard->events.last_action = BCM2711_THERMAL_MONITOR_WAIT;
  guard->action = config->action;
  guard->action_argument = config->action_argument;
  guard->identity = guard;
  return 0;
}

int raspi4b_thermal_guard_start(struct raspi4b_thermal_guard_s *guard)
{
  return valid(guard) ? raspi4b_thermal_worker_start(&guard->worker) :
                        -ENODEV;
}

int raspi4b_thermal_guard_stop(struct raspi4b_thermal_guard_s *guard)
{
  return valid(guard) ? raspi4b_thermal_worker_stop(&guard->worker) :
                        -ENODEV;
}

int raspi4b_thermal_guard_snapshot(
  const struct raspi4b_thermal_guard_s *guard,
  struct raspi4b_thermal_guard_event_s *events,
  struct raspi4b_thermal_worker_stats_s *stats)
{
  if (!valid(guard) || events == NULL || stats == NULL)
    {
      return -EINVAL;
    }
  irqstate_t flags = enter_critical_section();
  *events = guard->events;
  leave_critical_section(flags);
  return raspi4b_thermal_worker_status(&guard->worker, stats);
}

int raspi4b_thermal_guard_recover(struct raspi4b_thermal_guard_s *guard)
{
  if (!valid(guard))
    {
      return -ENODEV;
    }
  int ret = raspi4b_thermal_worker_recover(&guard->worker);
  if (ret == 0)
    {
      irqstate_t flags = enter_critical_section();
      guard->events.last_action = BCM2711_THERMAL_MONITOR_WAIT;
      leave_critical_section(flags);
    }
  return ret;
}

int raspi4b_thermal_guard_uninitialize(struct raspi4b_thermal_guard_s *guard)
{
  if (!valid(guard))
    {
      return -ENODEV;
    }
  int ret = raspi4b_thermal_worker_uninitialize(&guard->worker);
  if (ret == 0)
    {
      memset(guard, 0, sizeof(*guard));
    }
  return ret;
}
