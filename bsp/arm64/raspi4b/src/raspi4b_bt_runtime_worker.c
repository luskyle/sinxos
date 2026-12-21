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
      ret = raspi4b_bt_runtime_step(
        &worker->runtime, worker->config.step_timeout_us,
        worker->config.completion_callback, worker->config.completion_argument);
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
      worker->running = false;
      leave_critical_section(flags);
      return;
    }
  else if (worker->runtime.secure.phase == HCI_LE_SECURE_GATT_IDLE)
    {
      worker->stats.state = RASPI4B_BT_WORKER_READY;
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
  if (!idle || worker->running || !work_available(&worker->work))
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
