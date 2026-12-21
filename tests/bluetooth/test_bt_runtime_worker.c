/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "bsp/arm64/raspi4b/src/raspi4b_bt_runtime_worker.h"

_Thread_local bool test_irq;
_Thread_local unsigned int critical_depth;

struct kwork_wqueue_s { bool live; };

static struct kwork_wqueue_s model_queue;
static struct work_s *model_work;
static struct kwork_wqueue_s *model_queue_owner;
static void (*model_worker)(void *);
static void *model_argument;
static unsigned long model_delay;
static bool model_running;
static bool create_fail, queue_fail, cancel_fail, free_fail;
static unsigned int create_calls, queue_calls, cancel_calls, free_calls;
static void (*cancel_hook)(void);

struct kwork_wqueue_s *work_queue_create(const char *name, int priority,
                                        void *stack, int size, int threads)
{
  assert(!critical_depth && !strcmp(name, "ble") &&
         priority == RASPI4B_BT_WORKER_DEFAULT_PRIORITY &&
         stack == NULL && size == RASPI4B_BT_WORKER_DEFAULT_STACK &&
         threads == 1 && !model_queue.live);
  create_calls++;
  if (create_fail) return NULL;
  model_queue.live = true;
  return &model_queue;
}

int work_queue_free(struct kwork_wqueue_s *queue)
{
  assert(queue == &model_queue && queue->live && !model_work &&
         !model_running);
  free_calls++;
  if (free_fail) return -EIO;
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
  if (queue_fail) return -EIO;
  work->worker = worker;
  work->arg = argument;
  model_work = work;
  model_queue_owner = queue;
  model_worker = worker;
  model_argument = argument;
  model_delay = delay;
  return 0;
}

int work_cancel_sync_wq(struct kwork_wqueue_s *queue, struct work_s *work)
{
  assert(queue == &model_queue && queue->live && !model_running);
  cancel_calls++;
  if (cancel_hook != NULL) cancel_hook();
  if (cancel_fail) return -EIO;
  if (model_work)
    {
      assert(model_work == work && model_queue_owner == queue);
      work->worker = NULL;
      work->arg = NULL;
      model_work = NULL;
    }
  return 0;
}

static bool model_tick(void)
{
  assert(!critical_depth && !model_running);
  if (model_work == NULL) return false;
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

struct control_s
{
  bool init_fail, start_fail, numeric_fail, close_fail, abort_fail, recover_fail;
  int step_result;
  uint8_t step_phase, step_runtime_state, pairing_method;
  bool keys_captured;
  uint32_t passkey;
  bool bonds;
  void (*step_hook)(void);
  unsigned int init_calls, start_calls, step_calls, numeric_calls;
  unsigned int close_calls, abort_calls, recover_calls;
  bool numeric_accepted;
  hci_gatt_worker_completion_fn completion_callback;
  void *completion_argument;
};

static struct control_s control;
static struct raspi4b_bt_worker_s *active_worker;

int raspi4b_bt_runtime_initialize(
  struct raspi4b_bt_runtime_s *runtime,
  const struct raspi4b_bt_runtime_config_s *config)
{
  assert(runtime != NULL && config != NULL && runtime->identity == NULL);
  control.init_calls++;
  if (control.init_fail) return -EIO;
  memset(runtime, 0, sizeof(*runtime));
  runtime->identity = runtime;
  runtime->state = RASPI4B_BT_RUNTIME_READY;
  runtime->secure.phase = HCI_LE_SECURE_GATT_IDLE;
  return 0;
}

int raspi4b_bt_runtime_start(
  struct raspi4b_bt_runtime_s *runtime,
  const struct hci_le_gatt_session_request_s *request)
{
  assert(runtime != NULL && request != NULL && runtime->identity == runtime);
  control.start_calls++;
  if (control.start_fail) return -EIO;
  runtime->state = RASPI4B_BT_RUNTIME_ACTIVE;
  runtime->secure.phase = HCI_LE_SECURE_GATT_CONNECTING;
  return 0;
}

int raspi4b_bt_runtime_step(
  struct raspi4b_bt_runtime_s *runtime, unsigned int timeout_us,
  hci_gatt_worker_completion_fn completion, void *completion_argument)
{
  assert(runtime != NULL && runtime->identity == runtime);
  (void)timeout_us;
  control.step_calls++;
  control.completion_callback = completion;
  control.completion_argument = completion_argument;
  if (control.step_hook != NULL) control.step_hook();
  runtime->state = control.step_runtime_state;
  runtime->secure.phase = control.step_phase;
  runtime->secure.pairing_method = control.pairing_method;
  runtime->secure.keys_captured = control.keys_captured;
  runtime->secure.smp.initiator.passkey = control.passkey;
  runtime->bonds.slots[0].valid = control.bonds;
  return control.step_result;
}

int raspi4b_bt_runtime_numeric_confirm(
  struct raspi4b_bt_runtime_s *runtime, bool accepted)
{
  assert(runtime != NULL && runtime->identity == runtime);
  control.numeric_calls++;
  control.numeric_accepted = accepted;
  return control.numeric_fail ? -EIO : 0;
}

int raspi4b_bt_runtime_close(struct raspi4b_bt_runtime_s *runtime)
{
  assert(runtime != NULL && runtime->identity == runtime);
  control.close_calls++;
  if (control.close_fail) return -EIO;
  memset(runtime, 0, sizeof(*runtime));
  return 0;
}

int raspi4b_bt_runtime_abort(struct raspi4b_bt_runtime_s *runtime)
{
  assert(runtime != NULL && runtime->identity == runtime);
  control.abort_calls++;
  if (control.abort_fail)
    {
      runtime->state = RASPI4B_BT_RUNTIME_FAILED;
      return -EUCLEAN;
    }
  memset(runtime, 0, sizeof(*runtime));
  return 0;
}

int raspi4b_bt_runtime_recover_close(struct raspi4b_bt_runtime_s *runtime)
{
  assert(runtime != NULL && runtime->identity == runtime);
  control.recover_calls++;
  if (control.recover_fail) return -EUCLEAN;
  memset(runtime, 0, sizeof(*runtime));
  return 0;
}

static int completion_callback(
  void *argument, const struct hci_gatt_worker_completion_s *completion)
{
  (void)completion;
  assert(argument == &control);
  return 0;
}

static void reset(void)
{
  memset(&model_queue, 0, sizeof(model_queue));
  model_work = NULL;
  model_queue_owner = NULL;
  model_worker = NULL;
  model_argument = NULL;
  model_delay = 0;
  model_running = false;
  create_fail = queue_fail = cancel_fail = free_fail = false;
  create_calls = queue_calls = cancel_calls = free_calls = 0;
  cancel_hook = NULL;
  memset(&control, 0, sizeof(control));
  test_irq = false;
  critical_depth = 0;
  active_worker = NULL;
}

static struct raspi4b_bt_worker_config_s make_config(void)
{
  struct raspi4b_bt_worker_config_s config;
  memset(&config, 0, sizeof(config));
  memset(config.runtime.event_mask, 0xa5,
         sizeof(config.runtime.event_mask));
  config.runtime.le_event_mask[0] = 0x23;
  config.runtime.le_host_mode = 1;
  config.runtime.timeout_us = 1000;
  config.runtime.session.local_address.type = 0;
  config.runtime.session.io_capability = SMP_IO_NO_INPUT_OUTPUT;
  config.runtime.session.auth_req = SMP_AUTH_SC;
  config.step_timeout_us = 500;
  config.delay_ticks = 2;
  config.completion_callback = completion_callback;
  config.completion_argument = &control;
  return config;
}

static void validation_and_initialize(void)
{
  reset();
  struct raspi4b_bt_worker_s worker;
  memset(&worker, 0, sizeof(worker));
  struct raspi4b_bt_worker_config_s config = make_config();
  assert(raspi4b_bt_worker_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_bt_worker_initialize(&worker, NULL) == -EINVAL);
  config.step_timeout_us = 0;
  assert(raspi4b_bt_worker_initialize(&worker, &config) == -EINVAL);
  config = make_config();
  config.delay_ticks = 0;
  assert(raspi4b_bt_worker_initialize(&worker, &config) == -EINVAL);
  config = make_config();
  config.delay_ticks = 101;
  assert(raspi4b_bt_worker_initialize(&worker, &config) == -EINVAL);
  config = make_config();
  test_irq = true;
  assert(raspi4b_bt_worker_initialize(&worker, &config) == -EPERM);
  test_irq = false;
  create_fail = true;
  assert(raspi4b_bt_worker_initialize(&worker, &config) == -ENOMEM);
  create_fail = false;
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  assert(worker.identity == &worker && worker.queue == &model_queue &&
         worker.stats.state == RASPI4B_BT_WORKER_IDLE &&
         create_calls == 2 && model_queue.live && model_work == NULL &&
         control.init_calls == 0 && control.start_calls == 0);
  struct raspi4b_bt_worker_stats_s stats;
  struct raspi4b_bt_worker_s *identity = worker.identity;
  worker.identity = NULL;
  assert(raspi4b_bt_worker_status(&worker, &stats) == -ENODEV);
  worker.identity = identity;
  assert(raspi4b_bt_worker_initialize(&worker, &config) == -EBUSY);
  assert(!raspi4b_bt_worker_status(&worker, &stats) &&
         stats.state == RASPI4B_BT_WORKER_IDLE);
  assert(raspi4b_bt_worker_status(NULL, &stats) == -ENODEV);
  assert(raspi4b_bt_worker_status(&worker, NULL) == -EINVAL);
  assert(!raspi4b_bt_worker_uninitialize(&worker));
  assert(worker.identity == NULL && free_calls == 1 && !model_queue.live);
  assert(raspi4b_bt_worker_uninitialize(&worker) == -ENODEV);
}

static void cooperative_lifecycle(void)
{
  reset();
  struct raspi4b_bt_worker_s worker;
  memset(&worker, 0, sizeof(worker));
  active_worker = &worker;
  struct raspi4b_bt_worker_config_s config = make_config();
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  control.step_phase = HCI_LE_SECURE_GATT_CONNECTING;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_ACTIVE;
  control.step_result = HCI_LE_SECURE_GATT_WAIT;
  assert(!raspi4b_bt_worker_start(&worker));
  assert(worker.stats.state == RASPI4B_BT_WORKER_RUNNING &&
         model_work != NULL && model_delay == 0 && queue_calls == 1);
  assert(raspi4b_bt_worker_start(&worker) == -EBUSY);
  assert(model_tick());
  assert(control.init_calls == 1 && control.start_calls == 1 &&
         control.step_calls == 1 && control.completion_callback ==
           completion_callback && control.completion_argument == &control);
  assert(worker.stats.state == RASPI4B_BT_WORKER_RUNNING &&
         worker.stats.runs == 1 && worker.stats.steps == 1 &&
         worker.stats.last_action == HCI_LE_SECURE_GATT_WAIT &&
         model_work != NULL && model_delay == 2 && queue_calls == 2);

  control.step_phase = HCI_LE_SECURE_GATT_PAIRING;
  control.step_result = HCI_LE_SECURE_GATT_CONFIRM_NUMERIC;
  control.pairing_method = HCI_SMP_INITIATOR_METHOD_NUMERIC_COMPARISON;
  control.passkey = 777777u;
  control.keys_captured = true;
  control.bonds = true;
  assert(model_tick());
  assert(worker.stats.state == RASPI4B_BT_WORKER_WAITING_CONFIRM &&
         worker.stats.numeric_prompts == 1 && model_work != NULL);
  struct raspi4b_bt_worker_stats_s stats;
  assert(!raspi4b_bt_worker_status(&worker, &stats) &&
         stats.secure_phase == HCI_LE_SECURE_GATT_PAIRING &&
         stats.pairing_method == HCI_SMP_INITIATOR_METHOD_NUMERIC_COMPARISON &&
         stats.keys_captured && stats.bonds == 1);
  assert(raspi4b_bt_worker_numeric_confirm(&worker, true) == 0);
  assert(raspi4b_bt_worker_numeric_confirm(&worker, false) == -EBUSY);
  control.step_phase = HCI_LE_SECURE_GATT_GATT;
  control.step_result = HCI_LE_SECURE_GATT_PROGRESS;
  control.pairing_method = HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY;
  control.passkey = 123456u;
  assert(model_tick());
  assert(control.numeric_calls == 1 && control.numeric_accepted &&
         worker.stats.numeric_decisions == 1 &&
         worker.stats.state == RASPI4B_BT_WORKER_RUNNING);
  assert(!raspi4b_bt_worker_status(&worker, &stats) &&
         stats.secure_phase == HCI_LE_SECURE_GATT_GATT &&
         stats.passkey == 123456u && stats.keys_captured &&
         stats.bonds == 1);
  assert(raspi4b_bt_worker_numeric_confirm(&worker, true) == -EINVAL);

  control.step_phase = HCI_LE_SECURE_GATT_IDLE;
  control.step_result = HCI_LE_SECURE_GATT_PROGRESS;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_READY;
  assert(model_tick());
  assert(worker.stats.state == RASPI4B_BT_WORKER_READY &&
         model_work == NULL && worker.runtime.identity == &worker.runtime);
  control.step_phase = HCI_LE_SECURE_GATT_CONNECTING;
  control.step_result = HCI_LE_SECURE_GATT_WAIT;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_ACTIVE;
  assert(!raspi4b_bt_worker_start(&worker) && model_work != NULL);
  assert(model_tick() && control.init_calls == 1 &&
         control.start_calls == 2 && worker.stats.state ==
           RASPI4B_BT_WORKER_RUNNING && model_work != NULL);

  control.step_phase = HCI_LE_SECURE_GATT_IDLE;
  control.step_result = HCI_LE_SECURE_GATT_PROGRESS;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_READY;
  assert(model_tick() && worker.stats.state == RASPI4B_BT_WORKER_READY);
  assert(raspi4b_bt_worker_recover_close(&worker) == -EBUSY);
  assert(raspi4b_bt_worker_uninitialize(&worker) == -EBUSY);
  assert(!raspi4b_bt_worker_stop(&worker));
  assert(worker.stats.state == RASPI4B_BT_WORKER_CLOSED &&
         control.close_calls == 1 && worker.runtime.identity == NULL &&
         model_work == NULL);
  assert(!raspi4b_bt_worker_uninitialize(&worker));
}

static void stop_state_callback(void)
{
  assert(active_worker != NULL &&
         active_worker->stats.state == RASPI4B_BT_WORKER_STOPPING);
}

static void stop_modes_and_recovery(void)
{
  reset();
  struct raspi4b_bt_worker_s worker;
  memset(&worker, 0, sizeof(worker));
  active_worker = &worker;
  struct raspi4b_bt_worker_config_s config = make_config();
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  assert(!raspi4b_bt_worker_stop(&worker));
  assert(worker.stats.state == RASPI4B_BT_WORKER_IDLE &&
         control.close_calls == 0 && control.abort_calls == 0);
  assert(!raspi4b_bt_worker_start(&worker) && model_work != NULL);
  control.step_phase = HCI_LE_SECURE_GATT_CONNECTING;
  control.step_result = HCI_LE_SECURE_GATT_WAIT;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_ACTIVE;
  assert(model_tick() && model_work != NULL);
  cancel_hook = stop_state_callback;
  cancel_fail = true;
  assert(raspi4b_bt_worker_stop(&worker) == -EIO);
  cancel_hook = NULL;
  assert(worker.stats.state == RASPI4B_BT_WORKER_FAILED &&
         worker.stats.cleanup_error == -EIO && model_work != NULL);
  cancel_fail = false;
  assert(raspi4b_bt_worker_recover_close(&worker) == -EBUSY);
  assert(work_cancel_sync_wq(&model_queue, &worker.work) == 0);
  assert(!raspi4b_bt_worker_recover_close(&worker));
  assert(worker.stats.state == RASPI4B_BT_WORKER_CLOSED &&
         control.abort_calls == 1 && worker.runtime.identity == NULL);
  assert(!raspi4b_bt_worker_uninitialize(&worker));

  reset(); memset(&worker, 0, sizeof(worker)); active_worker = &worker;
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  control.step_phase = HCI_LE_SECURE_GATT_CONNECTING;
  control.step_result = HCI_LE_SECURE_GATT_WAIT;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_ACTIVE;
  assert(!raspi4b_bt_worker_start(&worker));
  assert(model_tick() && model_work != NULL);
  worker.runtime.state = RASPI4B_BT_RUNTIME_FAILED;
  unsigned int abort_calls = control.abort_calls;
  assert(raspi4b_bt_worker_stop(&worker) == -EUCLEAN);
  assert(worker.stats.state == RASPI4B_BT_WORKER_FAILED &&
         control.abort_calls == abort_calls);
  assert(!raspi4b_bt_worker_recover_close(&worker));
  assert(!raspi4b_bt_worker_uninitialize(&worker));

  reset(); memset(&worker, 0, sizeof(worker)); active_worker = &worker;
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  control.step_phase = HCI_LE_SECURE_GATT_CONNECTING;
  control.step_result = HCI_LE_SECURE_GATT_WAIT;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_ACTIVE;
  assert(!raspi4b_bt_worker_start(&worker) && model_tick());
  control.step_hook = NULL;
  control.abort_fail = true;
  assert(raspi4b_bt_worker_stop(&worker) == -EUCLEAN);
  assert(worker.stats.state == RASPI4B_BT_WORKER_FAILED &&
         worker.stats.cleanup_error == -EUCLEAN &&
         control.abort_calls == 1 && model_work == NULL);
  assert(raspi4b_bt_worker_stop(&worker) == -EUCLEAN);
  control.recover_fail = true;
  assert(raspi4b_bt_worker_recover_close(&worker) == -EUCLEAN);
  control.abort_fail = false;
  control.recover_fail = false;
  assert(!raspi4b_bt_worker_recover_close(&worker));
  assert(worker.stats.state == RASPI4B_BT_WORKER_CLOSED);
  assert(!raspi4b_bt_worker_uninitialize(&worker));
}

static void callback_stop_and_failures(void)
{
  reset();
  struct raspi4b_bt_worker_s worker;
  memset(&worker, 0, sizeof(worker));
  active_worker = &worker;
  struct raspi4b_bt_worker_config_s config = make_config();
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  control.init_fail = true;
  assert(!raspi4b_bt_worker_start(&worker) && model_tick());
  assert(worker.stats.state == RASPI4B_BT_WORKER_FAILED &&
         worker.stats.operation_error == -EIO && model_work == NULL &&
         control.close_calls == 0);
  control.init_fail = false;
  assert(!raspi4b_bt_worker_recover_close(&worker));
  assert(worker.stats.state == RASPI4B_BT_WORKER_CLOSED);
  control.start_fail = true;
  assert(!raspi4b_bt_worker_start(&worker) && model_tick());
  assert(worker.stats.state == RASPI4B_BT_WORKER_FAILED &&
         worker.stats.operation_error == -EIO &&
         worker.runtime.identity == &worker.runtime &&
         worker.runtime.state == RASPI4B_BT_RUNTIME_READY &&
         control.start_calls == 1 && control.step_calls == 0);
  control.start_fail = false;
  assert(!raspi4b_bt_worker_recover_close(&worker));
  assert(worker.stats.state == RASPI4B_BT_WORKER_CLOSED &&
         control.abort_calls == 1);
  assert(!raspi4b_bt_worker_uninitialize(&worker));

  reset(); memset(&worker, 0, sizeof(worker)); active_worker = &worker;
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  control.step_phase = HCI_LE_SECURE_GATT_FAILED;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_FAILED;
  control.step_result = HCI_LE_SECURE_GATT_FAILED_ACTION;
  assert(!raspi4b_bt_worker_start(&worker) && model_tick());
  assert(worker.stats.state == RASPI4B_BT_WORKER_FAILED &&
         worker.runtime.state == RASPI4B_BT_RUNTIME_FAILED &&
         model_work == NULL);
  assert(!raspi4b_bt_worker_recover_close(&worker));
  assert(control.recover_calls == 1 &&
         worker.stats.state == RASPI4B_BT_WORKER_CLOSED);
  assert(!raspi4b_bt_worker_uninitialize(&worker));

  reset(); memset(&worker, 0, sizeof(worker)); active_worker = &worker;
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  queue_fail = true;
  assert(raspi4b_bt_worker_start(&worker) == -EIO &&
         worker.stats.state == RASPI4B_BT_WORKER_IDLE && model_work == NULL);
  queue_fail = false;
  assert(!raspi4b_bt_worker_start(&worker));
  control.step_hook = NULL;
  control.step_phase = HCI_LE_SECURE_GATT_CONNECTING;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_ACTIVE;
  control.step_result = HCI_LE_SECURE_GATT_WAIT;
  assert(model_tick());
  queue_fail = true;
  assert(model_tick());
  assert(worker.stats.state == RASPI4B_BT_WORKER_FAILED &&
         worker.stats.operation_error == -EIO && model_work == NULL);
  queue_fail = false;
  assert(!raspi4b_bt_worker_recover_close(&worker));
  assert(control.abort_calls == 1 &&
         worker.stats.state == RASPI4B_BT_WORKER_CLOSED);
  free_fail = true;
  assert(raspi4b_bt_worker_uninitialize(&worker) == -EIO &&
         worker.stats.state == RASPI4B_BT_WORKER_FAILED);
  free_fail = false;
  assert(!raspi4b_bt_worker_recover_close(&worker));
  assert(!raspi4b_bt_worker_uninitialize(&worker));
}

static void worker_callback_stop(void)
{
  assert(active_worker != NULL && model_running);
  assert(!raspi4b_bt_worker_stop(active_worker));
  assert(active_worker->stats.state == RASPI4B_BT_WORKER_STOPPING);
}

static void task_context_stop(void)
{
  reset();
  struct raspi4b_bt_worker_s worker;
  memset(&worker, 0, sizeof(worker));
  active_worker = &worker;
  struct raspi4b_bt_worker_config_s config = make_config();
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  control.step_phase = HCI_LE_SECURE_GATT_CONNECTING;
  control.step_result = HCI_LE_SECURE_GATT_WAIT;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_ACTIVE;
  assert(!raspi4b_bt_worker_start(&worker));
  control.step_hook = worker_callback_stop;
  assert(model_tick());
  assert(worker.stats.state == RASPI4B_BT_WORKER_CLOSED &&
         control.abort_calls == 1 && model_work == NULL &&
         worker.runtime.identity == NULL);
  assert(!raspi4b_bt_worker_uninitialize(&worker));
}

int main(void)
{
  validation_and_initialize();
  cooperative_lifecycle();
  stop_modes_and_recovery();
  callback_stop_and_failures();
  task_context_stop();
  puts("Bluetooth runtime worker tests passed.");
  return 0;
}
