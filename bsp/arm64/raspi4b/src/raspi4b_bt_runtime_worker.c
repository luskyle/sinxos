/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_runtime_worker.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_bt_runtime_worker.h"

static bool initialized(const struct raspi4b_bt_worker_s *worker)
{
  return worker != NULL && worker->identity == worker &&
         worker->queue != NULL;
}

static int normalize(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static void secure_zero(void *buffer, size_t length)
{
  volatile uint8_t *bytes = buffer;
  while (length-- != 0)
    {
      *bytes++ = 0;
    }
}

static uint8_t command_operation(uint8_t type)
{
  return type >= RASPI4B_BT_WORKER_COMMAND_MTU &&
         type <= RASPI4B_BT_WORKER_COMMAND_WRITE_LONG ? type : 0;
}

static void command_complete_locked(
  struct raspi4b_bt_worker_s *worker,
  struct raspi4b_bt_worker_command_s *command, int status, uint8_t result,
  uint8_t error_code, const struct hci_gatt_client_s *client,
  uint32_t sequence)
{
  if (command->state == RASPI4B_BT_WORKER_COMMAND_DONE ||
      command->state == RASPI4B_BT_WORKER_COMMAND_FREE)
    {
      return;
    }
  command->state = RASPI4B_BT_WORKER_COMMAND_DONE;
  command->sequence = sequence;
  memset(&command->completion, 0, sizeof(command->completion));
  command->completion.sequence = sequence;
  command->completion.status = normalize(status);
  command->completion.operation = command_operation(command->type);
  command->completion.result = result;
  command->completion.error_code = error_code;
  command->completion.client = client;
  if (worker->stats.commands_pending != 0)
    {
      worker->stats.commands_pending--;
    }
  worker->stats.commands_completed++;
}

static void fail_commands_locked(struct raspi4b_bt_worker_s *worker,
                                 int error)
{
  const struct hci_gatt_client_s *client = worker->runtime.identity != NULL ?
    &worker->runtime.secure.session.gatt : NULL;
  for (unsigned int i = 0; i < RASPI4B_BT_WORKER_COMMAND_DEPTH; i++)
    {
      struct raspi4b_bt_worker_command_s *command = &worker->commands[i];
      if (command->state == RASPI4B_BT_WORKER_COMMAND_QUEUED ||
          command->state == RASPI4B_BT_WORKER_COMMAND_INFLIGHT)
        {
          command_complete_locked(worker, command, error, 0, 0, client,
                                  command->sequence);
        }
    }
}

static struct raspi4b_bt_worker_command_s *find_job_locked(
  struct raspi4b_bt_worker_s *worker, uint32_t job)
{
  for (unsigned int i = 0; i < RASPI4B_BT_WORKER_COMMAND_DEPTH; i++)
    {
      struct raspi4b_bt_worker_command_s *command = &worker->commands[i];
      if (command->state != RASPI4B_BT_WORKER_COMMAND_FREE &&
          command->job == job)
        {
          return command;
        }
    }
  return NULL;
}

static void apply_command(struct raspi4b_bt_worker_s *worker)
{
  irqstate_t flags = enter_critical_section();
  struct raspi4b_bt_worker_command_s *command = NULL;
  for (unsigned int i = 0; i < RASPI4B_BT_WORKER_COMMAND_DEPTH; i++)
    {
      struct raspi4b_bt_worker_command_s *candidate = &worker->commands[i];
      if (candidate->state == RASPI4B_BT_WORKER_COMMAND_QUEUED &&
          (command == NULL || candidate->order < command->order))
        {
          command = candidate;
        }
    }
  if (command == NULL)
    {
      leave_critical_section(flags);
      return;
    }
  command->state = RASPI4B_BT_WORKER_COMMAND_INFLIGHT;
  leave_critical_section(flags);

  struct hci_le_gatt_session_s *session = &worker->runtime.secure.session;
  uint32_t sequence = 0;
  int ret;
  switch (command->type)
    {
      case RASPI4B_BT_WORKER_COMMAND_MTU:
        ret = hci_le_gatt_session_enqueue_exchange_mtu(session, &sequence);
        break;
      case RASPI4B_BT_WORKER_COMMAND_SERVICES:
        ret = hci_le_gatt_session_enqueue_discover_services(
          session, command->handle, command->end_handle, &sequence);
        break;
      case RASPI4B_BT_WORKER_COMMAND_CHARACTERISTICS:
        ret = hci_le_gatt_session_enqueue_discover_characteristics(
          session, command->handle, command->end_handle, &sequence);
        break;
      case RASPI4B_BT_WORKER_COMMAND_DESCRIPTORS:
        ret = hci_le_gatt_session_enqueue_discover_descriptors(
          session, command->handle, command->end_handle, &sequence);
        break;
      case RASPI4B_BT_WORKER_COMMAND_READ:
        ret = hci_le_gatt_session_enqueue_read_attribute(
          session, command->handle, &sequence);
        break;
      case RASPI4B_BT_WORKER_COMMAND_READ_BLOB:
        ret = hci_le_gatt_session_enqueue_read_blob(
          session, command->handle, command->offset, &sequence);
        break;
      case RASPI4B_BT_WORKER_COMMAND_WRITE:
        ret = hci_le_gatt_session_enqueue_write_attribute(
          session, command->handle, command->value, command->value_length,
          &sequence);
        break;
      case RASPI4B_BT_WORKER_COMMAND_SUBSCRIBE:
        ret = hci_le_gatt_session_enqueue_subscribe(
          session, command->handle, command->notifications,
          command->indications, &sequence);
        break;
      case RASPI4B_BT_WORKER_COMMAND_READ_LONG:
        ret = hci_le_gatt_session_enqueue_read_long(
          session, command->handle, &sequence);
        break;
      case RASPI4B_BT_WORKER_COMMAND_WRITE_LONG:
        ret = hci_le_gatt_session_enqueue_write_long(
          session, command->handle, command->value, command->value_length,
          &sequence);
        break;
      case RASPI4B_BT_WORKER_COMMAND_DISCONNECT:
        ret = hci_le_gatt_session_disconnect(
          session, command->reason, worker->runtime.timeout_us,
          worker->runtime.event_callback, worker->runtime.event_argument);
        break;
      default:
        ret = -EINVAL;
        break;
    }
  flags = enter_critical_section();
  if (ret < 0 || command->type == RASPI4B_BT_WORKER_COMMAND_DISCONNECT)
    {
      const struct hci_gatt_client_s *client = worker->runtime.identity != NULL ?
        &worker->runtime.secure.session.gatt : NULL;
      command_complete_locked(worker, command, ret, 0, 0, client,
                              ret == 0 ? sequence : 0);
    }
  else
    {
      command->sequence = sequence;
    }
  leave_critical_section(flags);
}

static int gatt_completion(
  void *argument, const struct hci_gatt_worker_completion_s *completion)
{
  struct raspi4b_bt_worker_s *worker = argument;
  irqstate_t flags = enter_critical_section();
  for (unsigned int i = 0; i < RASPI4B_BT_WORKER_COMMAND_DEPTH; i++)
    {
      struct raspi4b_bt_worker_command_s *command = &worker->commands[i];
      if (command->state == RASPI4B_BT_WORKER_COMMAND_INFLIGHT &&
          command->sequence == completion->sequence)
        {
          command_complete_locked(
            worker, command, completion->status, completion->result,
            completion->error_code, completion->client,
            completion->sequence);
          break;
        }
    }
  leave_critical_section(flags);
  if (worker->config.completion_callback == NULL)
    {
      return 0;
    }
  return worker->config.completion_callback(
    worker->config.completion_argument, completion);
}

static void snapshot_runtime(struct raspi4b_bt_worker_s *worker)
{
  if (worker->runtime.identity == NULL)
    {
      return;
    }
  worker->stats.runtime_state = worker->runtime.state;
  worker->stats.secure_phase = worker->runtime.secure.phase;
  worker->stats.pairing_method = worker->runtime.secure.pairing_method;
  worker->stats.keys_captured = worker->runtime.secure.keys_captured;
  worker->stats.passkey = worker->runtime.secure.pairing_method ==
    HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY ||
    worker->runtime.secure.pairing_method ==
    HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY ?
    worker->runtime.secure.smp.initiator.passkey : 0;
  unsigned int bonds = 0;
  for (unsigned int i = 0; i < HCI_LE_BOND_SLOTS; i++)
    {
      if (worker->runtime.bonds.slots[i].valid) bonds++;
    }
  worker->stats.bonds = bonds;
}

static int finish_stop(struct raspi4b_bt_worker_s *worker)
{
  int ret = 0;
  if (worker->runtime.identity != NULL)
    {
      if (worker->runtime.state == RASPI4B_BT_RUNTIME_READY)
        {
          ret = raspi4b_bt_runtime_close(&worker->runtime);
        }
      else if (worker->runtime.state == RASPI4B_BT_RUNTIME_FAILED)
        {
          ret = -EUCLEAN;
        }
      else
        {
          ret = raspi4b_bt_runtime_abort(&worker->runtime);
        }
    }
  irqstate_t flags = enter_critical_section();
  worker->running = false;
  worker->stop_requested = false;
  worker->start_pending = false;
  worker->numeric_pending = false;
  fail_commands_locked(worker, ret == 0 ? -ECONNRESET : ret);
  if (ret == 0)
    {
      worker->stats.state = RASPI4B_BT_WORKER_CLOSED;
      worker->stats.runtime_state = RASPI4B_BT_RUNTIME_UNINITIALIZED;
      worker->stats.secure_phase = HCI_LE_SECURE_GATT_IDLE;
      worker->stats.keys_captured = false;
      worker->stats.passkey = 0;
    }
  else
    {
      if (worker->stats.cleanup_error == 0)
        {
          worker->stats.cleanup_error = ret;
        }
      worker->stats.state = RASPI4B_BT_WORKER_FAILED;
    }
  leave_critical_section(flags);
  return ret;
}

static void worker_function(void *argument)
{
  struct raspi4b_bt_worker_s *worker = argument;
  irqstate_t flags = enter_critical_section();
  worker->running = true;
  worker->stats.runs++;
  bool stop = worker->stop_requested;
  if (stop)
    {
      worker->stats.state = RASPI4B_BT_WORKER_STOPPING;
    }
  bool numeric_pending = worker->numeric_pending;
  bool numeric_accepted = worker->numeric_accepted;
  if (!stop)
    {
      worker->numeric_pending = false;
    }
  bool start_pending = worker->start_pending;
  worker->start_pending = false;
  leave_critical_section(flags);
  if (stop)
    {
      (void)finish_stop(worker);
      return;
    }

  int ret = 0;
  if (worker->runtime.identity == NULL)
    {
      ret = raspi4b_bt_runtime_initialize(&worker->runtime,
                                          &worker->config.runtime);
    }
  if (ret == 0 && start_pending)
    {
      ret = raspi4b_bt_runtime_start(&worker->runtime,
                                      &worker->config.request);
    }
  if (ret == 0 && numeric_pending)
    {
      ret = raspi4b_bt_runtime_numeric_confirm(&worker->runtime,
                                                numeric_accepted);
      flags = enter_critical_section();
      if (ret == 0)
        {
          worker->stats.numeric_decisions++;
        }
      leave_critical_section(flags);
    }
  if (ret == 0)
    {
      apply_command(worker);
    }
  if (ret == 0)
    {
      ret = raspi4b_bt_runtime_step(
        &worker->runtime, worker->config.step_timeout_us,
        gatt_completion, worker);
    }

  flags = enter_critical_section();
  worker->stats.steps++;
  worker->stats.last_action = ret;
  snapshot_runtime(worker);
  stop = worker->stop_requested;
  if (stop)
    {
      worker->stats.state = RASPI4B_BT_WORKER_STOPPING;
    }
  else if (ret < 0 ||
           worker->runtime.state == RASPI4B_BT_RUNTIME_FAILED)
    {
      worker->stats.operation_error = ret < 0 ? normalize(ret) : -EIO;
      worker->stats.state = RASPI4B_BT_WORKER_FAILED;
      fail_commands_locked(worker, ret < 0 ? ret : -EIO);
      worker->running = false;
      leave_critical_section(flags);
      return;
    }
  else if (worker->runtime.secure.phase == HCI_LE_SECURE_GATT_IDLE)
    {
      worker->stats.state = RASPI4B_BT_WORKER_READY;
      fail_commands_locked(worker, -ECONNRESET);
      worker->running = false;
      leave_critical_section(flags);
      return;
    }
  else
    {
      if (ret == HCI_LE_SECURE_GATT_CONFIRM_NUMERIC)
        {
          worker->stats.state = RASPI4B_BT_WORKER_WAITING_CONFIRM;
          worker->stats.numeric_prompts++;
        }
      else
        {
          worker->stats.state = RASPI4B_BT_WORKER_RUNNING;
        }
      int scheduled = work_queue_wq(
        worker->queue, &worker->work, worker_function, worker,
        worker->config.delay_ticks);
      if (scheduled < 0)
        {
          worker->stats.operation_error = normalize(scheduled);
          worker->stats.state = RASPI4B_BT_WORKER_FAILED;
          fail_commands_locked(worker, normalize(scheduled));
        }
      worker->running = false;
    }
  leave_critical_section(flags);
  if (stop)
    {
      (void)finish_stop(worker);
    }
}

int raspi4b_bt_worker_initialize(
  struct raspi4b_bt_worker_s *worker,
  const struct raspi4b_bt_worker_config_s *config)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (worker == NULL || config == NULL ||
      config->step_timeout_us == 0 || config->step_timeout_us > 1000000u ||
      config->delay_ticks == 0 || config->delay_ticks > 100u)
    {
      return -EINVAL;
    }
  if (worker->identity != NULL)
    {
      return -EBUSY;
    }
  memset(worker, 0, sizeof(*worker));
  struct kwork_wqueue_s *queue = work_queue_create(
    "ble", RASPI4B_BT_WORKER_DEFAULT_PRIORITY, NULL,
    RASPI4B_BT_WORKER_DEFAULT_STACK, 1);
  if (queue == NULL)
    {
      return -ENOMEM;
    }
  worker->queue = queue;
  worker->config = *config;
  worker->next_job = 1;
  worker->next_order = 1;
  worker->stats.state = RASPI4B_BT_WORKER_IDLE;
  worker->identity = worker;
  return 0;
}

int raspi4b_bt_worker_start(struct raspi4b_bt_worker_s *worker)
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
  if (state != RASPI4B_BT_WORKER_IDLE &&
      state != RASPI4B_BT_WORKER_READY &&
      state != RASPI4B_BT_WORKER_CLOSED)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  int ret = work_queue_wq(worker->queue, &worker->work, worker_function,
                          worker, 0);
  if (ret < 0)
    {
      leave_critical_section(flags);
      return normalize(ret);
    }
  worker->start_pending = true;
  worker->stop_requested = false;
  worker->numeric_pending = false;
  worker->stats.state = RASPI4B_BT_WORKER_RUNNING;
  worker->stats.operation_error = 0;
  worker->stats.cleanup_error = 0;
  worker->stats.last_action = HCI_LE_SECURE_GATT_WAIT;
  leave_critical_section(flags);
  return 0;
}

int raspi4b_bt_worker_stop(struct raspi4b_bt_worker_s *worker)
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
  if (state == RASPI4B_BT_WORKER_IDLE ||
      state == RASPI4B_BT_WORKER_CLOSED ||
      state == RASPI4B_BT_WORKER_STOPPING)
    {
      leave_critical_section(flags);
      return 0;
    }
  if (state == RASPI4B_BT_WORKER_FAILED)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  worker->stop_requested = true;
  if (worker->running)
    {
      worker->stats.state = RASPI4B_BT_WORKER_STOPPING;
      leave_critical_section(flags);
      return 0;
    }
  bool pending = !work_available(&worker->work);
  if (pending)
    {
      worker->stats.state = RASPI4B_BT_WORKER_STOPPING;
    }
  leave_critical_section(flags);
  if (pending)
    {
      int ret = normalize(work_cancel_sync_wq(worker->queue, &worker->work));
      if (ret < 0 && ret != -ENOENT)
        {
          flags = enter_critical_section();
          worker->stats.cleanup_error = ret;
          worker->stats.state = RASPI4B_BT_WORKER_FAILED;
          leave_critical_section(flags);
          return ret;
        }
    }
  return finish_stop(worker);
}

int raspi4b_bt_worker_status(
  const struct raspi4b_bt_worker_s *worker,
  struct raspi4b_bt_worker_stats_s *stats)
{
  if (!initialized(worker))
    {
      return -ENODEV;
    }
  if (stats == NULL)
    {
      return -EINVAL;
    }
  irqstate_t flags = enter_critical_section();
  *stats = worker->stats;
  leave_critical_section(flags);
  return 0;
}

int raspi4b_bt_worker_numeric_confirm(
  struct raspi4b_bt_worker_s *worker, bool accepted)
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
  int ret = 0;
  if (worker->stats.state != RASPI4B_BT_WORKER_WAITING_CONFIRM)
    {
      ret = -EINVAL;
    }
  else if (worker->numeric_pending)
    {
      ret = -EBUSY;
    }
  else
    {
      worker->numeric_pending = true;
      worker->numeric_accepted = accepted;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_bt_worker_recover_close(struct raspi4b_bt_worker_s *worker)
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
  if (worker->stats.state != RASPI4B_BT_WORKER_FAILED ||
      worker->running || !work_available(&worker->work))
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  worker->stats.state = RASPI4B_BT_WORKER_STOPPING;
  leave_critical_section(flags);
  int ret = 0;
  if (worker->runtime.identity != NULL)
    {
      ret = worker->runtime.state == RASPI4B_BT_RUNTIME_FAILED ?
        raspi4b_bt_runtime_recover_close(&worker->runtime) :
        raspi4b_bt_runtime_abort(&worker->runtime);
    }
  flags = enter_critical_section();
  fail_commands_locked(worker, ret == 0 ? -ECONNRESET : ret);
  if (ret == 0)
    {
      worker->stats.state = RASPI4B_BT_WORKER_CLOSED;
      worker->stats.runtime_state = RASPI4B_BT_RUNTIME_UNINITIALIZED;
      worker->stats.secure_phase = HCI_LE_SECURE_GATT_IDLE;
      worker->stats.keys_captured = false;
      worker->stats.passkey = 0;
      worker->stats.operation_error = 0;
      worker->stats.cleanup_error = 0;
    }
  else
    {
      worker->stats.cleanup_error = ret;
      worker->stats.state = RASPI4B_BT_WORKER_FAILED;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_bt_worker_uninitialize(struct raspi4b_bt_worker_s *worker)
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
  bool idle = worker->stats.state == RASPI4B_BT_WORKER_IDLE ||
              worker->stats.state == RASPI4B_BT_WORKER_CLOSED;
  bool commands_free = true;
  for (unsigned int i = 0; i < RASPI4B_BT_WORKER_COMMAND_DEPTH; i++)
    {
      if (worker->commands[i].state != RASPI4B_BT_WORKER_COMMAND_FREE)
        {
          commands_free = false;
        }
    }
  if (!idle || worker->running || !work_available(&worker->work) ||
      !commands_free)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  struct kwork_wqueue_s *queue = worker->queue;
  leave_critical_section(flags);
  int ret = normalize(work_queue_free(queue));
  if (ret < 0)
    {
      flags = enter_critical_section();
      worker->stats.cleanup_error = ret;
      worker->stats.state = RASPI4B_BT_WORKER_FAILED;
      leave_critical_section(flags);
      return ret;
    }
  memset(worker, 0, sizeof(*worker));
  return 0;
}

static int enqueue_command(
  struct raspi4b_bt_worker_s *worker, uint8_t type, uint16_t handle,
  uint16_t end_handle, uint16_t offset, const uint8_t *value,
  size_t value_length, bool notifications, bool indications, uint8_t reason,
  uint32_t *job)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!initialized(worker))
    {
      return -ENODEV;
    }
  if (value_length > HCI_GATT_MAX_VALUE ||
      (value_length != 0 && value == NULL))
    {
      irqstate_t flags = enter_critical_section();
      worker->stats.commands_rejected++;
      leave_critical_section(flags);
      return -EINVAL;
    }
  irqstate_t flags = enter_critical_section();
  if (worker->stats.state != RASPI4B_BT_WORKER_RUNNING)
    {
      worker->stats.commands_rejected++;
      leave_critical_section(flags);
      return -EBUSY;
    }
  struct raspi4b_bt_worker_command_s *command = NULL;
  for (unsigned int n = 0; n < RASPI4B_BT_WORKER_COMMAND_DEPTH; n++)
    {
      unsigned int index =
        (worker->command_cursor + n) % RASPI4B_BT_WORKER_COMMAND_DEPTH;
      if (worker->commands[index].state == RASPI4B_BT_WORKER_COMMAND_FREE)
        {
          command = &worker->commands[index];
          worker->command_cursor = (uint8_t)((index + 1u) %
                                             RASPI4B_BT_WORKER_COMMAND_DEPTH);
          break;
        }
    }
  if (command == NULL)
    {
      worker->stats.commands_rejected++;
      leave_critical_section(flags);
      return -ENOSPC;
    }
  secure_zero(command, sizeof(*command));
  uint32_t job_id = worker->next_job++;
  if (job_id == 0)
    {
      job_id = worker->next_job++;
    }
  command->type = type;
  command->handle = handle;
  command->end_handle = end_handle;
  command->offset = offset;
  command->value_length = (uint16_t)value_length;
  command->notifications = notifications;
  command->indications = indications;
  command->reason = reason;
  command->job = job_id;
  command->order = worker->next_order++;
  if (value_length != 0)
    {
      memcpy(command->value, value, value_length);
    }
  command->state = RASPI4B_BT_WORKER_COMMAND_QUEUED;
  worker->stats.commands_pending++;
  worker->stats.commands_enqueued++;
  leave_critical_section(flags);
  if (job != NULL)
    {
      *job = job_id;
    }
  return 0;
}

int raspi4b_bt_worker_enqueue_exchange_mtu(
  struct raspi4b_bt_worker_s *worker, uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_MTU, 0, 0, 0,
                         NULL, 0, false, false, 0, job);
}

int raspi4b_bt_worker_enqueue_discover_services(
  struct raspi4b_bt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_SERVICES,
                         start_handle, end_handle, 0, NULL, 0, false, false,
                         0, job);
}

int raspi4b_bt_worker_enqueue_discover_characteristics(
  struct raspi4b_bt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_CHARACTERISTICS,
                         start_handle, end_handle, 0, NULL, 0, false, false,
                         0, job);
}

int raspi4b_bt_worker_enqueue_discover_descriptors(
  struct raspi4b_bt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_DESCRIPTORS,
                         start_handle, end_handle, 0, NULL, 0, false, false,
                         0, job);
}

int raspi4b_bt_worker_enqueue_read_attribute(
  struct raspi4b_bt_worker_s *worker, uint16_t handle, uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_READ, handle,
                         0, 0, NULL, 0, false, false, 0, job);
}

int raspi4b_bt_worker_enqueue_read_blob(
  struct raspi4b_bt_worker_s *worker, uint16_t handle, uint16_t offset,
  uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_READ_BLOB,
                         handle, 0, offset, NULL, 0, false, false, 0, job);
}

int raspi4b_bt_worker_enqueue_write_attribute(
  struct raspi4b_bt_worker_s *worker, uint16_t handle,
  const uint8_t *value, size_t value_length, uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_WRITE, handle,
                         0, 0, value, value_length, false, false, 0, job);
}

int raspi4b_bt_worker_enqueue_subscribe(
  struct raspi4b_bt_worker_s *worker, uint16_t descriptor_handle,
  bool notifications, bool indications, uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_SUBSCRIBE,
                         descriptor_handle, 0, 0, NULL, 0, notifications,
                         indications, 0, job);
}

int raspi4b_bt_worker_enqueue_read_long(
  struct raspi4b_bt_worker_s *worker, uint16_t handle, uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_READ_LONG,
                         handle, 0, 0, NULL, 0, false, false, 0, job);
}

int raspi4b_bt_worker_enqueue_write_long(
  struct raspi4b_bt_worker_s *worker, uint16_t handle,
  const uint8_t *value, size_t value_length, uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_WRITE_LONG,
                         handle, 0, 0, value, value_length, false, false, 0,
                         job);
}

int raspi4b_bt_worker_disconnect(
  struct raspi4b_bt_worker_s *worker, uint8_t reason, uint32_t *job)
{
  return enqueue_command(worker, RASPI4B_BT_WORKER_COMMAND_DISCONNECT, 0,
                         0, 0, NULL, 0, false, false, reason, job);
}

int raspi4b_bt_worker_completion(
  struct raspi4b_bt_worker_s *worker, uint32_t job,
  struct hci_gatt_worker_completion_s *completion)
{
  if (!initialized(worker))
    {
      return -ENODEV;
    }
  if (completion == NULL || job == 0)
    {
      return -EINVAL;
    }
  irqstate_t flags = enter_critical_section();
  struct raspi4b_bt_worker_command_s *command = find_job_locked(worker, job);
  if (command == NULL)
    {
      leave_critical_section(flags);
      return -ENOENT;
    }
  if (command->state != RASPI4B_BT_WORKER_COMMAND_DONE)
    {
      leave_critical_section(flags);
      return -EAGAIN;
    }
  *completion = command->completion;
  secure_zero(command, sizeof(*command));
  leave_critical_section(flags);
  return 0;
}

int raspi4b_bt_worker_discard(
  struct raspi4b_bt_worker_s *worker, uint32_t job)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!initialized(worker))
    {
      return -ENODEV;
    }
  if (job == 0)
    {
      return -EINVAL;
    }
  irqstate_t flags = enter_critical_section();
  struct raspi4b_bt_worker_command_s *command = find_job_locked(worker, job);
  int ret = 0;
  if (command == NULL)
    {
      ret = -ENOENT;
    }
  else if (command->state != RASPI4B_BT_WORKER_COMMAND_QUEUED)
    {
      ret = -EBUSY;
    }
  else
    {
      if (worker->stats.commands_pending != 0)
        {
          worker->stats.commands_pending--;
        }
      secure_zero(command, sizeof(*command));
    }
  leave_critical_section(flags);
  return ret;
}
