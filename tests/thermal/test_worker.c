/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sinxos/libs/clock.h"
#include "bsp/arm64/raspi4b/src/raspi4b_thermal_worker.h"

#define BASE 0xfd5d2000u

_Thread_local bool test_irq;
_Thread_local unsigned int critical_depth;

struct kwork_wqueue_s
{
  bool live;
};

static struct kwork_wqueue_s model_queue;
static struct work_s *model_work;
static void (*model_worker)(void *);
static void *model_argument;
static unsigned long model_delay;
static bool model_running;
static bool create_fail, queue_fail, cancel_fail, free_fail;
static unsigned int create_calls, queue_calls, cancel_calls, free_calls;
static clock_t model_ticks;
static uint32_t status_register;
static unsigned int read_calls;
static struct raspi4b_thermal_worker_s *active_worker;

struct report_model_s
{
  unsigned int calls;
  uint8_t action;
  struct bcm2711_thermal_monitor_status_s status;
  bool stop_in_callback;
  int stop_result;
  bool query_status;
  int status_result;
  bool uninitialize_on_fault;
  int uninitialize_result;
  struct raspi4b_thermal_worker_stats_s nested;
};

static struct report_model_s report;

uint32_t getreg32(unsigned long address)
{
  assert(address == BASE + BCM2711_THERMAL_REG_OFFSET);
  read_calls++;
  return status_register;
}

struct kwork_wqueue_s *work_queue_create(const char *name, int priority,
                                        void *stack, int size, int threads)
{
  assert(!critical_depth && !strcmp(name, "thermal") && priority ==
         RASPI4B_THERMAL_WORKER_PRIORITY && stack == NULL &&
         size == RASPI4B_THERMAL_WORKER_STACK && threads == 1 &&
         !model_queue.live);
  create_calls++;
  if (create_fail)
    {
      return NULL;
    }
  model_queue.live = true;
  return &model_queue;
}

int work_queue_free(struct kwork_wqueue_s *queue)
{
  assert(!critical_depth && queue == &model_queue && queue->live &&
         !model_work && !model_running);
  free_calls++;
  if (free_fail)
    {
      return -EIO;
    }
  queue->live = false;
  return 0;
}

int work_queue_wq(struct kwork_wqueue_s *queue, struct work_s *work,
                  void (*worker)(void *), void *argument,
                  unsigned long delay)
{
  assert(critical_depth && queue == &model_queue && queue->live &&
         work_available(work) && !model_work && worker != NULL);
  queue_calls++;
  if (queue_fail)
    {
      return -EIO;
    }
  work->worker = worker;
  work->arg = argument;
  model_work = work;
  model_worker = worker;
  model_argument = argument;
  model_delay = delay;
  return 0;
}

int work_cancel_sync_wq(struct kwork_wqueue_s *queue, struct work_s *work)
{
  assert(!critical_depth && queue == &model_queue && queue->live &&
         !model_running);
  cancel_calls++;
  if (cancel_fail)
    {
      return -EIO;
    }
  if (model_work == NULL)
    {
      return -ENOENT;
    }
  assert(model_work == work);
  work->worker = NULL;
  work->arg = NULL;
  model_work = NULL;
  return 0;
}

clock_t clock_systime_ticks(void)
{
  return model_ticks;
}

static bool deliver_work(void)
{
  assert(!critical_depth && !model_running);
  if (model_work == NULL)
    {
      return false;
    }
  struct work_s *work = model_work;
  void (*worker)(void *) = model_worker;
  void *argument = model_argument;
  model_work = NULL;
  model_worker = NULL;
  model_argument = NULL;
  work->worker = NULL;
  work->arg = NULL;
  model_running = true;
  worker(argument);
  model_running = false;
  assert(!critical_depth);
  return true;
}

static void report_callback(
  void *argument, const struct bcm2711_thermal_monitor_status_s *status,
  uint8_t action)
{
  assert(argument == &report);
  report.calls++;
  report.action = action;
  report.status = *status;
  if (report.query_status)
    {
      report.status_result = raspi4b_thermal_worker_status(
        active_worker, &report.nested);
    }
  if (report.stop_in_callback)
    {
      report.stop_result = raspi4b_thermal_worker_stop(active_worker);
    }
  if (report.uninitialize_on_fault &&
      action == BCM2711_THERMAL_MONITOR_ENTERED_FAULT)
    {
      report.uninitialize_result =
        raspi4b_thermal_worker_uninitialize(active_worker);
    }
}

static struct raspi4b_thermal_worker_config_s make_config(void)
{
  struct raspi4b_thermal_worker_config_s config;
  memset(&config, 0, sizeof(config));
  config.sensor.base = BASE;
  config.sensor.size = 0xf00;
  config.sensor.slope = 1;
  config.sensor.offset = 0;
  config.warning_millidegrees = 700;
  config.warning_clear_millidegrees = 600;
  config.critical_millidegrees = 900;
  config.critical_clear_millidegrees = 800;
  config.sample_ticks = 1;
  config.maximum_failures = 2;
  config.report = report_callback;
  config.report_argument = &report;
  return config;
}

static void reset_model(void)
{
  memset(&model_queue, 0, sizeof(model_queue));
  model_work = NULL;
  model_worker = NULL;
  model_argument = NULL;
  model_delay = 0;
  model_running = false;
  create_fail = false;
  queue_fail = false;
  cancel_fail = false;
  free_fail = false;
  create_calls = 0;
  queue_calls = 0;
  cancel_calls = 0;
  free_calls = 0;
  model_ticks = 0;
  read_calls = 0;
  test_irq = false;
  memset(&report, 0, sizeof(report));
}

static void set_temperature(unsigned int millidegrees)
{
  assert(millidegrees <= 0x3ffu);
  status_register = (1u << 16) | millidegrees;
}

static void initialize(struct raspi4b_thermal_worker_s *worker,
                       const struct raspi4b_thermal_worker_config_s *config)
{
  memset(worker, 0, sizeof(*worker));
  assert(!raspi4b_thermal_worker_initialize(worker, config));
  active_worker = worker;
}

static void initialization_validation(void)
{
  struct raspi4b_thermal_worker_s worker;
  struct raspi4b_thermal_worker_config_s config = make_config();
  reset_model();
  memset(&worker, 0, sizeof(worker));
  test_irq = true;
  assert(raspi4b_thermal_worker_initialize(&worker, &config) == -EPERM);
  test_irq = false;
  assert(raspi4b_thermal_worker_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_thermal_worker_initialize(&worker, NULL) == -EINVAL);
  config.sample_ticks = 0;
  assert(raspi4b_thermal_worker_initialize(&worker, &config) == -EINVAL);
  config.sample_ticks = (unsigned long)(INT64_MAX / USEC_PER_TICK) + 1u;
  assert(raspi4b_thermal_worker_initialize(&worker, &config) == -EINVAL);
  config.sample_ticks = (unsigned long)(UINT64_MAX / USEC_PER_TICK) + 1u;
  assert(raspi4b_thermal_worker_initialize(&worker, &config) == -EINVAL);
  config = make_config();
  config.sensor.base = 0;
  assert(raspi4b_thermal_worker_initialize(&worker, &config) == -EINVAL);
  config = make_config();
  config.warning_clear_millidegrees = config.warning_millidegrees;
  assert(raspi4b_thermal_worker_initialize(&worker, &config) == -EINVAL);
  assert(create_calls == 0 && read_calls == 0);

  config = make_config();
  create_fail = true;
  assert(raspi4b_thermal_worker_initialize(&worker, &config) == -ENOMEM);
  assert(worker.identity == NULL && create_calls == 1 && read_calls == 0);
  create_fail = false;
  initialize(&worker, &config);
  assert(worker.identity == &worker && worker.queue == &model_queue &&
         worker.stats.state == RASPI4B_THERMAL_WORKER_IDLE &&
         worker.stats.last_action == BCM2711_THERMAL_MONITOR_WAIT &&
         worker.monitor.level == BCM2711_THERMAL_MONITOR_STARTING &&
         worker.monitor.config.sample_period_us == USEC_PER_TICK &&
         queue_calls == 0 && read_calls == 0);
  assert(raspi4b_thermal_worker_initialize(&worker, &config) == -EBUSY);
  struct raspi4b_thermal_worker_stats_s stats;
  assert(raspi4b_thermal_worker_status(NULL, &stats) == -EINVAL);
  assert(raspi4b_thermal_worker_status(&worker, NULL) == -EINVAL);
  struct raspi4b_thermal_worker_s invalid;
  memset(&invalid, 0, sizeof(invalid));
  assert(raspi4b_thermal_worker_status(&invalid, &stats) == -ENODEV);
  assert(!raspi4b_thermal_worker_stop(&worker));
  assert(raspi4b_thermal_worker_recover(&worker) == -EINVAL);
  test_irq = true;
  assert(raspi4b_thermal_worker_start(&worker) == -EPERM);
  assert(raspi4b_thermal_worker_stop(&worker) == -EPERM);
  assert(raspi4b_thermal_worker_recover(&worker) == -EPERM);
  assert(raspi4b_thermal_worker_uninitialize(&worker) == -EPERM);
  test_irq = false;
  assert(!raspi4b_thermal_worker_uninitialize(&worker));
  assert(!memcmp(&worker, &invalid, sizeof(worker)) &&
         !model_queue.live && free_calls == 1);
  assert(raspi4b_thermal_worker_uninitialize(&worker) == -ENODEV);
}

static void continuous_sampling_and_stop(void)
{
  struct raspi4b_thermal_worker_config_s config = make_config();
  struct raspi4b_thermal_worker_s worker;
  struct raspi4b_thermal_worker_stats_s stats;
  reset_model();
  initialize(&worker, &config);
  report.query_status = true;
  assert(!raspi4b_thermal_worker_start(&worker));
  assert(worker.stats.state == RASPI4B_THERMAL_WORKER_RUNNING &&
         queue_calls == 1 && model_delay == 0 && model_work != NULL &&
         read_calls == 0);
  assert(raspi4b_thermal_worker_start(&worker) == -EBUSY);
  assert(raspi4b_thermal_worker_uninitialize(&worker) == -EBUSY);

  set_temperature(650);
  assert(deliver_work());
  assert(report.calls == 1 && report.action ==
           BCM2711_THERMAL_MONITOR_ENTERED_NORMAL &&
         report.status.millidegrees == 650 &&
         report.status.level == BCM2711_THERMAL_MONITOR_NORMAL &&
         !report.status_result &&
         report.nested.state == RASPI4B_THERMAL_WORKER_RUNNING &&
         report.nested.monitor.millidegrees == 650 && read_calls == 1 &&
         worker.stats.polls == 1 && model_delay == 1 && model_work != NULL);
  worker.stats.state = RASPI4B_THERMAL_WORKER_IDLE;
  assert(raspi4b_thermal_worker_start(&worker) == -EBUSY);
  worker.stats.state = RASPI4B_THERMAL_WORKER_RUNNING;
  assert(!raspi4b_thermal_worker_status(&worker, &stats) &&
         stats.state == RASPI4B_THERMAL_WORKER_RUNNING &&
         stats.last_action == BCM2711_THERMAL_MONITOR_ENTERED_NORMAL &&
         stats.monitor.millidegrees == 650);

  model_ticks = 1;
  set_temperature(700);
  assert(deliver_work());
  assert(report.calls == 2 && report.action ==
           BCM2711_THERMAL_MONITOR_ENTERED_WARNING && read_calls == 2 &&
         worker.stats.polls == 2 && model_work != NULL);
  assert(!raspi4b_thermal_worker_stop(&worker));
  assert(cancel_calls == 1 && model_work == NULL &&
         worker.stats.state == RASPI4B_THERMAL_WORKER_CLOSED &&
         !deliver_work());
  assert(!raspi4b_thermal_worker_stop(&worker) && cancel_calls == 1);

  assert(!raspi4b_thermal_worker_start(&worker));
  assert(model_work != NULL && model_delay == 0);
  assert(deliver_work());
  assert(worker.stats.polls == 3 && report.calls == 2 &&
         model_delay == 1 && model_work != NULL && read_calls == 2);
  model_ticks = 2;
  set_temperature(900);
  assert(deliver_work());
  assert(report.calls == 3 && report.action ==
           BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL && read_calls == 3);
  assert(!raspi4b_thermal_worker_stop(&worker));
  assert(!raspi4b_thermal_worker_uninitialize(&worker));
}

static void callback_stop_and_fault_recovery(void)
{
  struct raspi4b_thermal_worker_config_s config = make_config();
  struct raspi4b_thermal_worker_s worker;
  struct raspi4b_thermal_worker_stats_s stats;
  reset_model();
  initialize(&worker, &config);
  report.stop_in_callback = true;
  set_temperature(700);
  assert(!raspi4b_thermal_worker_start(&worker) && deliver_work());
  assert(report.calls == 1 && report.stop_result == 0 &&
         worker.stats.state == RASPI4B_THERMAL_WORKER_CLOSED &&
         model_work == NULL && !worker.stop_requested &&
         !worker.running);
  assert(!raspi4b_thermal_worker_uninitialize(&worker));

  reset_model();
  initialize(&worker, &config);
  set_temperature(750);
  assert(!raspi4b_thermal_worker_start(&worker) && deliver_work());
  assert(report.calls == 1 && report.action ==
           BCM2711_THERMAL_MONITOR_ENTERED_WARNING && model_work != NULL);
  status_register = 0;
  model_ticks = 1;
  report.uninitialize_on_fault = true;
  assert(deliver_work());
  assert(report.calls == 2 && report.action ==
           BCM2711_THERMAL_MONITOR_SAMPLE_FAILED &&
         worker.stats.state == RASPI4B_THERMAL_WORKER_RUNNING &&
         model_work != NULL);
  model_ticks = 2;
  assert(deliver_work());
  assert(report.calls == 3 && report.action ==
           BCM2711_THERMAL_MONITOR_ENTERED_FAULT &&
         report.uninitialize_result == -EBUSY &&
         worker.stats.state == RASPI4B_THERMAL_WORKER_FAILED &&
         worker.stats.last_error == -EIO && model_work == NULL);
  assert(!raspi4b_thermal_worker_status(&worker, &stats) &&
         stats.monitor.level == BCM2711_THERMAL_MONITOR_FAULT &&
         stats.monitor.last_error == -EIO);
  assert(raspi4b_thermal_worker_start(&worker) == -EUCLEAN);
  worker.stats.state = RASPI4B_THERMAL_WORKER_CLOSED;
  assert(raspi4b_thermal_worker_start(&worker) == -EUCLEAN);
  worker.stats.state = RASPI4B_THERMAL_WORKER_FAILED;
  assert(raspi4b_thermal_worker_stop(&worker) == -EUCLEAN);
  model_ticks = 3;
  assert(!raspi4b_thermal_worker_recover(&worker));
  assert(worker.stats.state == RASPI4B_THERMAL_WORKER_CLOSED &&
         worker.stats.last_error == 0 &&
         worker.monitor.level == BCM2711_THERMAL_MONITOR_STARTING &&
         model_work == NULL);
  assert(!raspi4b_thermal_worker_start(&worker));
  set_temperature(650);
  assert(deliver_work());
  assert(report.calls == 4 && report.action ==
           BCM2711_THERMAL_MONITOR_ENTERED_NORMAL && model_work != NULL);
  assert(!raspi4b_thermal_worker_stop(&worker));
  assert(!raspi4b_thermal_worker_uninitialize(&worker));
}

static void queue_cancel_and_free_failures(void)
{
  struct raspi4b_thermal_worker_config_s config = make_config();
  struct raspi4b_thermal_worker_s worker;
  reset_model();
  initialize(&worker, &config);
  queue_fail = true;
  assert(raspi4b_thermal_worker_start(&worker) == -EIO &&
         worker.stats.state == RASPI4B_THERMAL_WORKER_IDLE &&
         model_work == NULL);
  queue_fail = false;
  assert(!raspi4b_thermal_worker_start(&worker));
  queue_fail = true;
  set_temperature(650);
  assert(deliver_work());
  assert(report.calls == 1 && worker.stats.state ==
           RASPI4B_THERMAL_WORKER_FAILED && worker.stats.last_error == -EIO &&
         model_work == NULL);
  assert(raspi4b_thermal_worker_start(&worker) == -EUCLEAN);
  assert(raspi4b_thermal_worker_stop(&worker) == -EUCLEAN);
  assert(raspi4b_thermal_worker_recover(&worker) == -EINVAL);
  assert(!raspi4b_thermal_worker_uninitialize(&worker));
  queue_fail = false;

  reset_model();
  initialize(&worker, &config);
  assert(!raspi4b_thermal_worker_start(&worker));
  cancel_fail = true;
  assert(raspi4b_thermal_worker_stop(&worker) == -EIO);
  assert(worker.stats.state == RASPI4B_THERMAL_WORKER_FAILED &&
         model_work != NULL);
  assert(raspi4b_thermal_worker_uninitialize(&worker) == -EBUSY);
  assert(deliver_work());
  assert(report.calls == 0 && worker.stats.state ==
           RASPI4B_THERMAL_WORKER_CLOSED && !worker.stop_requested &&
         model_work == NULL);
  cancel_fail = false;
  assert(!raspi4b_thermal_worker_uninitialize(&worker));

  reset_model();
  initialize(&worker, &config);
  free_fail = true;
  assert(raspi4b_thermal_worker_uninitialize(&worker) == -EIO);
  assert(worker.identity == &worker && worker.queue == &model_queue &&
         worker.stats.state == RASPI4B_THERMAL_WORKER_FAILED &&
         worker.stats.last_error == -EIO);
  free_fail = false;
  assert(!raspi4b_thermal_worker_uninitialize(&worker));
  assert(worker.identity == NULL && !model_queue.live);
}

int main(void)
{
  initialization_validation();
  continuous_sampling_and_stop();
  callback_stop_and_fault_recovery();
  queue_cancel_and_free_failures();
  puts("Raspberry Pi 4B thermal worker tests passed.");
  return 0;
}
