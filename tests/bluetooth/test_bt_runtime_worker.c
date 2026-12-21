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
  int gatt_enqueue_result, disconnect_result;
  bool gatt_completion_emit;
  uint32_t gatt_next_sequence, gatt_completion_sequence;
  int gatt_completion_status;
  uint8_t gatt_completion_result, gatt_completion_error;
  unsigned int gatt_enqueue_calls, disconnect_calls, user_completion_calls;
  uint8_t gatt_last_type;
  uint16_t gatt_handle, gatt_end_handle, gatt_offset, gatt_value_length;
  bool gatt_notifications, gatt_indications;
  uint8_t gatt_value[512];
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
  runtime->timeout_us = config->timeout_us;
  runtime->event_callback = config->event_callback;
  runtime->event_argument = config->event_argument;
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
  if (control.gatt_completion_emit && completion != NULL)
    {
      struct hci_gatt_worker_completion_s done;
      memset(&done, 0, sizeof(done));
      done.sequence = control.gatt_completion_sequence;
      done.status = control.gatt_completion_status;
      done.result = control.gatt_completion_result;
      done.error_code = control.gatt_completion_error;
      done.client = &runtime->secure.session.gatt;
      completion(completion_argument, &done);
    }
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

static int gatt_result(uint8_t type, uint32_t *sequence)
{
  control.gatt_enqueue_calls++;
  control.gatt_last_type = type;
  if (control.gatt_enqueue_result < 0) return control.gatt_enqueue_result;
  if (control.gatt_next_sequence == 0) control.gatt_next_sequence = 1;
  *sequence = control.gatt_next_sequence++;
  if (control.gatt_next_sequence == 0) control.gatt_next_sequence = 1;
  return 0;
}

int hci_le_gatt_session_enqueue_exchange_mtu(
  struct hci_le_gatt_session_s *session, uint32_t *sequence)
{
  assert(session != NULL);
  return gatt_result(RASPI4B_BT_WORKER_COMMAND_MTU, sequence);
}

static int gatt_range(uint8_t type, struct hci_le_gatt_session_s *session,
                      uint16_t start, uint16_t end, uint32_t *sequence)
{
  assert(session != NULL);
  control.gatt_handle = start;
  control.gatt_end_handle = end;
  return gatt_result(type, sequence);
}

int hci_le_gatt_session_enqueue_discover_services(
  struct hci_le_gatt_session_s *session, uint16_t start, uint16_t end,
  uint32_t *sequence)
{
  return gatt_range(RASPI4B_BT_WORKER_COMMAND_SERVICES, session, start, end,
                    sequence);
}

int hci_le_gatt_session_enqueue_discover_characteristics(
  struct hci_le_gatt_session_s *session, uint16_t start, uint16_t end,
  uint32_t *sequence)
{
  return gatt_range(RASPI4B_BT_WORKER_COMMAND_CHARACTERISTICS, session,
                    start, end, sequence);
}

int hci_le_gatt_session_enqueue_discover_descriptors(
  struct hci_le_gatt_session_s *session, uint16_t start, uint16_t end,
  uint32_t *sequence)
{
  return gatt_range(RASPI4B_BT_WORKER_COMMAND_DESCRIPTORS, session, start,
                    end, sequence);
}

int hci_le_gatt_session_enqueue_read_attribute(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  uint32_t *sequence)
{
  assert(session != NULL);
  control.gatt_handle = handle;
  return gatt_result(RASPI4B_BT_WORKER_COMMAND_READ, sequence);
}

int hci_le_gatt_session_enqueue_read_blob(
  struct hci_le_gatt_session_s *session, uint16_t handle, uint16_t offset,
  uint32_t *sequence)
{
  assert(session != NULL);
  control.gatt_handle = handle;
  control.gatt_offset = offset;
  return gatt_result(RASPI4B_BT_WORKER_COMMAND_READ_BLOB, sequence);
}

int hci_le_gatt_session_enqueue_write_attribute(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  const uint8_t *value, size_t value_length, uint32_t *sequence)
{
  assert(session != NULL && value != NULL &&
         value_length <= sizeof(control.gatt_value));
  control.gatt_handle = handle;
  control.gatt_value_length = (uint16_t)value_length;
  memcpy(control.gatt_value, value, value_length);
  return gatt_result(RASPI4B_BT_WORKER_COMMAND_WRITE, sequence);
}

int hci_le_gatt_session_enqueue_subscribe(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  bool notifications, bool indications, uint32_t *sequence)
{
  assert(session != NULL);
  control.gatt_handle = handle;
  control.gatt_notifications = notifications;
  control.gatt_indications = indications;
  return gatt_result(RASPI4B_BT_WORKER_COMMAND_SUBSCRIBE, sequence);
}

int hci_le_gatt_session_enqueue_read_long(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  uint32_t *sequence)
{
  assert(session != NULL);
  control.gatt_handle = handle;
  return gatt_result(RASPI4B_BT_WORKER_COMMAND_READ_LONG, sequence);
}

int hci_le_gatt_session_enqueue_write_long(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  const uint8_t *value, size_t value_length, uint32_t *sequence)
{
  assert(session != NULL && value != NULL &&
         value_length <= sizeof(control.gatt_value));
  control.gatt_handle = handle;
  control.gatt_value_length = (uint16_t)value_length;
  memcpy(control.gatt_value, value, value_length);
  return gatt_result(RASPI4B_BT_WORKER_COMMAND_WRITE_LONG, sequence);
}

int hci_le_gatt_session_disconnect(
  struct hci_le_gatt_session_s *session, uint8_t reason,
  unsigned int timeout_us, hci_transport_event_fn callback, void *argument)
{
  assert(session != NULL && reason != 0 && timeout_us == 1000);
  (void)callback;
  (void)argument;
  control.disconnect_calls++;
  return control.disconnect_result;
}

static int completion_callback(
  void *argument, const struct hci_gatt_worker_completion_s *completion)
{
  (void)completion;
  assert(argument == &control);
  control.user_completion_calls++;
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
         control.step_calls == 1 && control.completion_callback != NULL &&
         control.completion_argument == &worker &&
         control.user_completion_calls == 0);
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
  control.pairing_method = HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY;
  control.passkey = 654321u;
  assert(model_tick());
  assert(!raspi4b_bt_worker_status(&worker, &stats) &&
         stats.pairing_method == HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY &&
         stats.passkey == 0);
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
  uint32_t rejected_job = 0;
  assert(raspi4b_bt_worker_enqueue_exchange_mtu(&worker, &rejected_job) ==
         -EBUSY && rejected_job == 0);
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

static void finish_gatt_job(struct raspi4b_bt_worker_s *worker, uint32_t job,
                            uint8_t operation, int status)
{
  if (status == 0)
    {
      control.gatt_completion_emit = true;
      control.gatt_completion_sequence = control.gatt_next_sequence != 0 ?
        control.gatt_next_sequence : 1;
      control.gatt_completion_result = 0x55;
      control.gatt_completion_error = 0x22;
    }
  assert(model_tick());
  control.gatt_completion_emit = false;
  struct hci_gatt_worker_completion_s completion;
  memset(&completion, 0, sizeof(completion));
  assert(!raspi4b_bt_worker_completion(worker, job, &completion));
  assert(completion.status == status && completion.operation == operation);
  if (status == 0)
    {
      assert(completion.sequence == control.gatt_completion_sequence &&
             completion.result == 0x55 && completion.error_code == 0x22 &&
             completion.client == &worker->runtime.secure.session.gatt);
    }
  assert(raspi4b_bt_worker_completion(worker, job, &completion) == -ENOENT);
}

static void gatt_command_queue(void)
{
  reset();
  struct raspi4b_bt_worker_s worker;
  memset(&worker, 0, sizeof(worker));
  active_worker = &worker;
  struct raspi4b_bt_worker_config_s config = make_config();
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  control.step_phase = HCI_LE_SECURE_GATT_GATT;
  control.step_result = HCI_LE_SECURE_GATT_PROGRESS;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_ACTIVE;
  control.gatt_next_sequence = 40;
  assert(!raspi4b_bt_worker_start(&worker) && model_tick());
  assert(control.gatt_enqueue_calls == 0 &&
         worker.stats.commands_pending == 0);

  uint32_t job;
  struct hci_gatt_worker_completion_s completion;
  assert(!raspi4b_bt_worker_enqueue_exchange_mtu(&worker, &job));
  assert(control.gatt_enqueue_calls == 0 &&
         worker.stats.commands_pending == 1 &&
         worker.stats.commands_enqueued == 1);
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_EXCHANGE_MTU, 0);
  assert(control.user_completion_calls == 1 &&
         worker.stats.commands_pending == 0 &&
         worker.stats.commands_completed == 1);

  assert(!raspi4b_bt_worker_enqueue_discover_services(&worker, 1, 0x100,
                                                       &job));
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_DISCOVER_SERVICES, 0);
  assert(control.gatt_handle == 1 && control.gatt_end_handle == 0x100);
  assert(!raspi4b_bt_worker_enqueue_discover_characteristics(
           &worker, 2, 0x101, &job));
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_DISCOVER_CHARACTERISTICS, 0);
  assert(control.gatt_handle == 2 && control.gatt_end_handle == 0x101);
  assert(!raspi4b_bt_worker_enqueue_discover_descriptors(
           &worker, 3, 0x102, &job));
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_DISCOVER_DESCRIPTORS, 0);
  assert(control.gatt_handle == 3 && control.gatt_end_handle == 0x102);

  assert(!raspi4b_bt_worker_enqueue_read_attribute(&worker, 0x123, &job));
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_READ_ATTRIBUTE, 0);
  assert(control.gatt_handle == 0x123);
  assert(!raspi4b_bt_worker_enqueue_read_blob(&worker, 0x124, 42, &job));
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_READ_BLOB, 0);
  assert(control.gatt_handle == 0x124 && control.gatt_offset == 42);

  const uint8_t value[] = {1, 2, 3, 4};
  assert(!raspi4b_bt_worker_enqueue_write_attribute(
           &worker, 0x125, value, sizeof(value), &job));
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_WRITE_ATTRIBUTE, 0);
  assert(control.gatt_handle == 0x125 &&
         control.gatt_value_length == sizeof(value) &&
         !memcmp(control.gatt_value, value, sizeof(value)));
  assert(!raspi4b_bt_worker_enqueue_subscribe(&worker, 0x126, true, false,
                                               &job));
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_SUBSCRIBE, 0);
  assert(control.gatt_handle == 0x126 && control.gatt_notifications &&
         !control.gatt_indications);
  assert(!raspi4b_bt_worker_enqueue_read_long(&worker, 0x127, &job));
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_READ_LONG, 0);
  assert(!raspi4b_bt_worker_enqueue_write_long(
           &worker, 0x128, value, sizeof(value), &job));
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_WRITE_LONG, 0);
  assert(control.gatt_handle == 0x128 &&
         control.gatt_value_length == sizeof(value));

  uint32_t first_job, second_job;
  worker.command_cursor = RASPI4B_BT_WORKER_COMMAND_DEPTH - 1;
  assert(!raspi4b_bt_worker_enqueue_read_attribute(&worker, 0x129,
                                                    &first_job));
  assert(!raspi4b_bt_worker_enqueue_write_attribute(
           &worker, 0x12a, value, sizeof(value), &second_job));
  control.gatt_completion_emit = true;
  control.gatt_completion_sequence = control.gatt_next_sequence;
  control.gatt_completion_result = 0x55;
  control.gatt_completion_error = 0x22;
  assert(model_tick());
  control.gatt_completion_emit = false;
  assert(control.gatt_last_type == RASPI4B_BT_WORKER_COMMAND_READ);
  assert(!raspi4b_bt_worker_completion(&worker, first_job, &completion));
  assert(raspi4b_bt_worker_completion(&worker, second_job, &completion) ==
         -EAGAIN);
  finish_gatt_job(&worker, second_job, HCI_GATT_WORKER_WRITE_ATTRIBUTE, 0);
  assert(control.gatt_handle == 0x12a);

  assert(!raspi4b_bt_worker_disconnect(&worker, 0x13, &job));
  assert(control.disconnect_calls == 0);
  assert(model_tick());
  assert(!raspi4b_bt_worker_completion(&worker, job, &completion));
  assert(control.disconnect_calls == 1 && completion.status == 0 &&
         completion.operation == 0);

  worker.next_job = 0xffffffffu;
  assert(!raspi4b_bt_worker_enqueue_exchange_mtu(&worker, &first_job));
  assert(first_job == 0xffffffffu);
  assert(!raspi4b_bt_worker_enqueue_exchange_mtu(&worker, &second_job));
  assert(second_job == 1);
  finish_gatt_job(&worker, first_job, HCI_GATT_WORKER_EXCHANGE_MTU, 0);
  finish_gatt_job(&worker, second_job, HCI_GATT_WORKER_EXCHANGE_MTU, 0);

  control.gatt_enqueue_result = -EBUSY;
  assert(!raspi4b_bt_worker_enqueue_exchange_mtu(&worker, &job));
  finish_gatt_job(&worker, job, HCI_GATT_WORKER_EXCHANGE_MTU, -EBUSY);
  control.gatt_enqueue_result = 0;
  uint8_t oversized[HCI_GATT_MAX_VALUE + 1];
  memset(oversized, 0, sizeof(oversized));
  assert(raspi4b_bt_worker_enqueue_write_attribute(
           &worker, 1, oversized, sizeof(oversized), &job) == -EINVAL &&
         worker.stats.commands_rejected == 1);
  assert(raspi4b_bt_worker_enqueue_write_attribute(
           &worker, 1, NULL, 1, &job) == -EINVAL &&
         worker.stats.commands_rejected == 2);

  uint32_t jobs[RASPI4B_BT_WORKER_COMMAND_DEPTH];
  for (unsigned int i = 0; i < RASPI4B_BT_WORKER_COMMAND_DEPTH; i++)
    {
      assert(!raspi4b_bt_worker_enqueue_exchange_mtu(&worker, &jobs[i]));
    }
  assert(raspi4b_bt_worker_enqueue_exchange_mtu(&worker, &job) == -ENOSPC &&
         worker.stats.commands_pending == RASPI4B_BT_WORKER_COMMAND_DEPTH);
  assert(!raspi4b_bt_worker_discard(&worker, jobs[1]));
  assert(worker.stats.commands_pending == 7);
  assert(raspi4b_bt_worker_discard(&worker, jobs[1]) == -ENOENT);
  assert(model_tick());
  assert(raspi4b_bt_worker_discard(&worker, jobs[0]) == -EBUSY);
  assert(raspi4b_bt_worker_completion(&worker, jobs[0], &completion) ==
         -EAGAIN);
  assert(raspi4b_bt_worker_completion(&worker, 0, &completion) == -EINVAL);
  assert(raspi4b_bt_worker_completion(&worker, 0xffffffffu, &completion) ==
         -ENOENT);
  assert(!raspi4b_bt_worker_stop(&worker));
  assert(raspi4b_bt_worker_uninitialize(&worker) == -EBUSY);
  for (unsigned int i = 0; i < RASPI4B_BT_WORKER_COMMAND_DEPTH; i++)
    {
      if (i == 1) continue;
      assert(!raspi4b_bt_worker_completion(&worker, jobs[i], &completion));
      assert(completion.status == -ECONNRESET);
    }
  assert(!raspi4b_bt_worker_uninitialize(&worker));
}

static void gatt_disconnect_fails_pending(void)
{
  reset();
  struct raspi4b_bt_worker_s worker;
  memset(&worker, 0, sizeof(worker));
  active_worker = &worker;
  struct raspi4b_bt_worker_config_s config = make_config();
  assert(!raspi4b_bt_worker_initialize(&worker, &config));
  control.step_phase = HCI_LE_SECURE_GATT_GATT;
  control.step_result = HCI_LE_SECURE_GATT_PROGRESS;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_ACTIVE;
  assert(!raspi4b_bt_worker_start(&worker) && model_tick());
  uint32_t job;
  assert(!raspi4b_bt_worker_enqueue_exchange_mtu(&worker, &job));
  control.step_phase = HCI_LE_SECURE_GATT_IDLE;
  control.step_runtime_state = RASPI4B_BT_RUNTIME_READY;
  assert(model_tick() && worker.stats.state == RASPI4B_BT_WORKER_READY);
  struct hci_gatt_worker_completion_s completion;
  assert(!raspi4b_bt_worker_completion(&worker, job, &completion) &&
         completion.status == -ECONNRESET &&
         completion.operation == HCI_GATT_WORKER_EXCHANGE_MTU);
  assert(!raspi4b_bt_worker_stop(&worker));
  assert(!raspi4b_bt_worker_uninitialize(&worker));
}

int main(void)
{
  validation_and_initialize();
  cooperative_lifecycle();
  stop_modes_and_recovery();
  callback_stop_and_failures();
  task_context_stop();
  gatt_command_queue();
  gatt_disconnect_fails_pending();
  puts("Bluetooth runtime worker tests passed.");
  return 0;
}
