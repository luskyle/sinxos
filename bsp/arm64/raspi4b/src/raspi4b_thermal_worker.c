/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_worker.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/clock.h"
#include "sinxos/string.h"
#include "raspi4b_thermal_worker.h"

static bool initialized(const struct raspi4b_thermal_worker_s *worker)
{
  return worker != NULL && worker->identity == worker &&
         worker->queue != NULL;
}

static int normalize(int result)
{
  return result > 0 ? -EIO : result;
}

static uint64_t current_time_us(void)
{
  return (uint64_t)clock_systime_ticks() * USEC_PER_TICK;
}

static void worker_function(void *argument)
{
  struct raspi4b_thermal_worker_s *worker = argument;
  irqstate_t flags = enter_critical_section();
  if (!initialized(worker))
    {
      leave_critical_section(flags);
      return;
    }
  if (worker->stats.state != RASPI4B_THERMAL_WORKER_RUNNING &&
      worker->stop_requested)
    {
      worker->running = false;
      worker->stop_requested = false;
      worker->stats.state = RASPI4B_THERMAL_WORKER_CLOSED;
      leave_critical_section(flags);
      return;
    }
  worker->running = true;
  leave_critical_section(flags);

  int32_t millidegrees;
  uint8_t level;
  int action = bcm2711_thermal_monitor_poll(
    &worker->monitor, current_time_us(), &millidegrees, &level);
  flags = enter_critical_section();
  worker->stats.polls++;
  worker->stats.last_action = action;
  (void)bcm2711_thermal_monitor_status(&worker->monitor,
                                       &worker->stats.monitor);
  raspi4b_thermal_report_fn report = worker->report;
  void *report_argument = worker->report_argument;
  struct bcm2711_thermal_monitor_status_s status = worker->stats.monitor;
  if (action < 0)
    {
      worker->stats.last_error = normalize(action);
      worker->stats.state = RASPI4B_THERMAL_WORKER_FAILED;
      worker->running = false;
      leave_critical_section(flags);
      return;
    }
  bool fault = action == BCM2711_THERMAL_MONITOR_ENTERED_FAULT ||
               worker->stats.monitor.level ==
                 BCM2711_THERMAL_MONITOR_FAULT;
  if (fault)
    {
      worker->stats.last_error = worker->stats.monitor.last_error;
      worker->stats.state = RASPI4B_THERMAL_WORKER_FAILED;
    }
  leave_critical_section(flags);

  if (report != NULL && action != BCM2711_THERMAL_MONITOR_WAIT)
    {
      report(report_argument, &status, (uint8_t)action);
    }
  if (fault)
    {
      flags = enter_critical_section();
      worker->running = false;
      leave_critical_section(flags);
      return;
    }

  flags = enter_critical_section();
  if (worker->stop_requested)
    {
      worker->stop_requested = false;
      worker->stats.state = RASPI4B_THERMAL_WORKER_CLOSED;
    }
  else
    {
      int scheduled = work_queue_wq(
        worker->queue, &worker->work, worker_function, worker,
        worker->sample_ticks);
      if (scheduled < 0)
        {
          worker->stats.last_error = normalize(scheduled);
          worker->stats.state = RASPI4B_THERMAL_WORKER_FAILED;
        }
    }
  worker->running = false;
  leave_critical_section(flags);
}

int raspi4b_thermal_worker_initialize(
  struct raspi4b_thermal_worker_s *worker,
  const struct raspi4b_thermal_worker_config_s *config)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (worker == NULL || config == NULL || config->sample_ticks == 0 ||
      config->sample_ticks > (unsigned long)(INT64_MAX / USEC_PER_TICK))
    {
      return -EINVAL;
    }
  if (worker->identity != NULL)
    {
      return -EBUSY;
    }
  struct bcm2711_thermal_monitor_config_s monitor_config =
    {config->warning_millidegrees, config->warning_clear_millidegrees,
     config->critical_millidegrees, config->critical_clear_millidegrees,
     (uint64_t)config->sample_ticks * USEC_PER_TICK,
     config->maximum_failures};
  memset(worker, 0, sizeof(*worker));
  int ret = bcm2711_thermal_monitor_initialize(
    &worker->monitor, &config->sensor, &monitor_config);
  if (ret < 0)
    {
      memset(worker, 0, sizeof(*worker));
      return ret;
    }
  struct kwork_wqueue_s *queue = work_queue_create(
    "thermal", RASPI4B_THERMAL_WORKER_PRIORITY, NULL,
    RASPI4B_THERMAL_WORKER_STACK, 1);
  if (queue == NULL)
    {
      (void)bcm2711_thermal_monitor_uninitialize(&worker->monitor);
      memset(worker, 0, sizeof(*worker));
      return -ENOMEM;
    }
  worker->queue = queue;
  worker->sample_ticks = config->sample_ticks;
  worker->report = config->report;
  worker->report_argument = config->report_argument;
  worker->stats.state = RASPI4B_THERMAL_WORKER_IDLE;
  worker->stats.last_action = BCM2711_THERMAL_MONITOR_WAIT;
  worker->identity = worker;
  return 0;
}

int raspi4b_thermal_worker_start(struct raspi4b_thermal_worker_s *worker)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!initialized(worker))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  uint8_t state = worker->stats.state;
  if (state != RASPI4B_THERMAL_WORKER_IDLE &&
      state != RASPI4B_THERMAL_WORKER_CLOSED)
    {
      leave_critical_section(flags);
      return state == RASPI4B_THERMAL_WORKER_FAILED ? -EUCLEAN : -EBUSY;
    }
  if (worker->monitor.level == BCM2711_THERMAL_MONITOR_FAULT)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  if (!work_available(&worker->work) || worker->running)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  int ret = normalize(work_queue_wq(worker->queue, &worker->work,
                                    worker_function, worker, 0));
  if (ret < 0)
    {
      leave_critical_section(flags);
      return ret;
    }
  worker->stop_requested = false;
  worker->stats.state = RASPI4B_THERMAL_WORKER_RUNNING;
  worker->stats.last_action = BCM2711_THERMAL_MONITOR_WAIT;
  worker->stats.last_error = 0;
  leave_critical_section(flags);
  return 0;
}

int raspi4b_thermal_worker_stop(struct raspi4b_thermal_worker_s *worker)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!initialized(worker))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  uint8_t state = worker->stats.state;
  if (state == RASPI4B_THERMAL_WORKER_IDLE ||
      state == RASPI4B_THERMAL_WORKER_CLOSED ||
      state == RASPI4B_THERMAL_WORKER_STOPPING)
    {
      leave_critical_section(flags);
      return 0;
    }
  if (state == RASPI4B_THERMAL_WORKER_FAILED)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  worker->stop_requested = true;
  if (worker->running)
    {
      worker->stats.state = RASPI4B_THERMAL_WORKER_STOPPING;
      leave_critical_section(flags);
      return 0;
    }
  bool pending = !work_available(&worker->work);
  if (!pending)
    {
      worker->stop_requested = false;
      worker->stats.state = RASPI4B_THERMAL_WORKER_CLOSED;
      leave_critical_section(flags);
      return 0;
    }
  worker->stats.state = RASPI4B_THERMAL_WORKER_STOPPING;
  leave_critical_section(flags);

  int ret = normalize(work_cancel_sync_wq(worker->queue, &worker->work));
  flags = enter_critical_section();
  if (ret < 0 && ret != -ENOENT)
    {
      worker->stats.last_error = ret;
      worker->stats.state = RASPI4B_THERMAL_WORKER_FAILED;
    }
  else
    {
      worker->stop_requested = false;
      worker->stats.state = RASPI4B_THERMAL_WORKER_CLOSED;
      ret = 0;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_thermal_worker_status(
  const struct raspi4b_thermal_worker_s *worker,
  struct raspi4b_thermal_worker_stats_s *stats)
{
  if (worker == NULL || stats == NULL)
    {
      return -EINVAL;
    }
  if (!initialized(worker))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  *stats = worker->stats;
  int ret = bcm2711_thermal_monitor_status(&worker->monitor,
                                            &stats->monitor);
  leave_critical_section(flags);
  return ret;
}

int raspi4b_thermal_worker_recover(struct raspi4b_thermal_worker_s *worker)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!initialized(worker))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (worker->stats.state != RASPI4B_THERMAL_WORKER_FAILED ||
      worker->running || !work_available(&worker->work))
    {
      leave_critical_section(flags);
      return -EINVAL;
    }
  int ret = bcm2711_thermal_monitor_recover(&worker->monitor,
                                             current_time_us());
  if (ret == 0)
    {
      worker->stats.state = RASPI4B_THERMAL_WORKER_CLOSED;
      worker->stats.last_action = BCM2711_THERMAL_MONITOR_WAIT;
      worker->stats.last_error = 0;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_thermal_worker_uninitialize(
  struct raspi4b_thermal_worker_s *worker)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!initialized(worker))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (worker->running ||
      worker->stats.state == RASPI4B_THERMAL_WORKER_RUNNING ||
      worker->stats.state == RASPI4B_THERMAL_WORKER_STOPPING ||
      !work_available(&worker->work))
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  leave_critical_section(flags);
  int ret = normalize(work_queue_free(worker->queue));
  if (ret < 0)
    {
      flags = enter_critical_section();
      worker->stats.last_error = ret;
      worker->stats.state = RASPI4B_THERMAL_WORKER_FAILED;
      leave_critical_section(flags);
      return ret;
    }
  (void)bcm2711_thermal_monitor_uninitialize(&worker->monitor);
  memset(worker, 0, sizeof(*worker));
  return 0;
}
