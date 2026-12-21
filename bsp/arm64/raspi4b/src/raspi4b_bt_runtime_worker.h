/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_runtime_worker.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/wqueue.h"
#include "raspi4b_bt_runtime.h"

#define RASPI4B_BT_WORKER_DEFAULT_PRIORITY 90
#define RASPI4B_BT_WORKER_DEFAULT_STACK 16384
#define RASPI4B_BT_WORKER_COMMAND_DEPTH 8u

enum raspi4b_bt_worker_command_state_e
{
  RASPI4B_BT_WORKER_COMMAND_FREE = 0,
  RASPI4B_BT_WORKER_COMMAND_QUEUED,
  RASPI4B_BT_WORKER_COMMAND_INFLIGHT,
  RASPI4B_BT_WORKER_COMMAND_DONE
};

enum raspi4b_bt_worker_command_type_e
{
  RASPI4B_BT_WORKER_COMMAND_MTU = 1,
  RASPI4B_BT_WORKER_COMMAND_SERVICES,
  RASPI4B_BT_WORKER_COMMAND_CHARACTERISTICS,
  RASPI4B_BT_WORKER_COMMAND_DESCRIPTORS,
  RASPI4B_BT_WORKER_COMMAND_READ,
  RASPI4B_BT_WORKER_COMMAND_READ_BLOB,
  RASPI4B_BT_WORKER_COMMAND_WRITE,
  RASPI4B_BT_WORKER_COMMAND_SUBSCRIBE,
  RASPI4B_BT_WORKER_COMMAND_READ_LONG,
  RASPI4B_BT_WORKER_COMMAND_WRITE_LONG,
  RASPI4B_BT_WORKER_COMMAND_DISCONNECT = 0x20
};

struct raspi4b_bt_worker_command_s
{
  uint8_t state;
  uint8_t type;
  uint8_t reason;
  bool notifications, indications;
  uint16_t handle, end_handle, offset, value_length;
  uint32_t job, sequence;
  uint64_t order;
  struct hci_gatt_worker_completion_s completion;
  uint8_t value[HCI_GATT_MAX_VALUE];
};

enum raspi4b_bt_worker_state_e
{
  RASPI4B_BT_WORKER_IDLE = 0,
  RASPI4B_BT_WORKER_RUNNING,
  RASPI4B_BT_WORKER_WAITING_CONFIRM,
  RASPI4B_BT_WORKER_READY,
  RASPI4B_BT_WORKER_STOPPING,
  RASPI4B_BT_WORKER_CLOSED,
  RASPI4B_BT_WORKER_FAILED
};

struct raspi4b_bt_worker_config_s
{
  struct raspi4b_bt_runtime_config_s runtime;
  struct hci_le_gatt_session_request_s request;
  unsigned int step_timeout_us;
  unsigned long delay_ticks;
  hci_gatt_worker_completion_fn completion_callback;
  void *completion_argument;
};

struct raspi4b_bt_worker_stats_s
{
  uint8_t state;
  uint8_t runtime_state;
  uint8_t secure_phase;
  uint8_t pairing_method;
  bool keys_captured;
  uint32_t passkey;
  unsigned int bonds;
  unsigned int runs;
  unsigned int steps;
  unsigned int numeric_prompts;
  unsigned int numeric_decisions;
  unsigned int commands_pending;
  unsigned int commands_enqueued;
  unsigned int commands_completed;
  unsigned int commands_rejected;
  int last_action;
  int operation_error;
  int cleanup_error;
};

struct raspi4b_bt_worker_s
{
  struct raspi4b_bt_worker_s *identity;
  struct kwork_wqueue_s *queue;
  struct work_s work;
  struct raspi4b_bt_runtime_s runtime;
  struct raspi4b_bt_worker_config_s config;
  struct raspi4b_bt_worker_stats_s stats;
  struct raspi4b_bt_worker_command_s commands[
    RASPI4B_BT_WORKER_COMMAND_DEPTH];
  uint32_t next_job;
  uint64_t next_order;
  uint8_t command_cursor;
  bool running;
  bool start_pending;
  bool stop_requested;
  bool numeric_pending;
  bool numeric_accepted;
};

/* Create one cooperative work queue. No hardware access, allocation of radio
 * ownership or automatic task scheduling occurs outside start. */
int raspi4b_bt_worker_initialize(
  struct raspi4b_bt_worker_s *worker,
  const struct raspi4b_bt_worker_config_s *config);

/* Schedule initialization on first use and start scanning. Allowed from IDLE,
 * READY (after a completed connection) or CLOSED (reinitialize hardware). */
int raspi4b_bt_worker_start(struct raspi4b_bt_worker_s *worker);

/* Request stop. Pending work is cancelled and hardware/runtime is closed
 * before return. If the worker is currently inside a step, state becomes
 * STOPPING and that step finalizes before returning to the OS scheduler. */
int raspi4b_bt_worker_stop(struct raspi4b_bt_worker_s *worker);

/* Snapshot state and secret display fields atomically. */
int raspi4b_bt_worker_status(
  const struct raspi4b_bt_worker_s *worker,
  struct raspi4b_bt_worker_stats_s *stats);

/* Apply one Numeric Comparison decision in worker context. */
int raspi4b_bt_worker_numeric_confirm(
  struct raspi4b_bt_worker_s *worker, bool accepted);

/* Explicit recovery from FAILED; never replays HCI/GATT operations. */
int raspi4b_bt_worker_recover_close(struct raspi4b_bt_worker_s *worker);

/* Free the work queue only from IDLE or CLOSED with no pending/running work. */
int raspi4b_bt_worker_uninitialize(struct raspi4b_bt_worker_s *worker);

/* Copy one operation into the bounded worker command queue without touching
 * GATT or HCI. job, when non-NULL, identifies completion/discard. A full queue
 * returns -ENOSPC; no command is started until the worker dequeues it before
 * its next bounded runtime step. */
int raspi4b_bt_worker_enqueue_exchange_mtu(
  struct raspi4b_bt_worker_s *worker, uint32_t *job);
int raspi4b_bt_worker_enqueue_discover_services(
  struct raspi4b_bt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *job);
int raspi4b_bt_worker_enqueue_discover_characteristics(
  struct raspi4b_bt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *job);
int raspi4b_bt_worker_enqueue_discover_descriptors(
  struct raspi4b_bt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *job);
int raspi4b_bt_worker_enqueue_read_attribute(
  struct raspi4b_bt_worker_s *worker, uint16_t handle, uint32_t *job);
int raspi4b_bt_worker_enqueue_read_blob(
  struct raspi4b_bt_worker_s *worker, uint16_t handle, uint16_t offset,
  uint32_t *job);
int raspi4b_bt_worker_enqueue_write_attribute(
  struct raspi4b_bt_worker_s *worker, uint16_t handle,
  const uint8_t *value, size_t value_length, uint32_t *job);
int raspi4b_bt_worker_enqueue_subscribe(
  struct raspi4b_bt_worker_s *worker, uint16_t descriptor_handle,
  bool notifications, bool indications, uint32_t *job);
int raspi4b_bt_worker_enqueue_read_long(
  struct raspi4b_bt_worker_s *worker, uint16_t handle, uint32_t *job);
int raspi4b_bt_worker_enqueue_write_long(
  struct raspi4b_bt_worker_s *worker, uint16_t handle,
  const uint8_t *value, size_t value_length, uint32_t *job);
int raspi4b_bt_worker_disconnect(
  struct raspi4b_bt_worker_s *worker, uint8_t reason, uint32_t *job);

/* Retrieve and release one completed worker command. Pending/in-flight returns
 * -EAGAIN; unknown/released returns -ENOENT. */
int raspi4b_bt_worker_completion(
  struct raspi4b_bt_worker_s *worker, uint32_t job,
  struct hci_gatt_worker_completion_s *completion);

/* Cancel a command that has not yet been submitted to the GATT worker. */
int raspi4b_bt_worker_discard(
  struct raspi4b_bt_worker_s *worker, uint32_t job);
