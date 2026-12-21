/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_runtime_worker.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/wqueue.h"
#include "raspi4b_bt_runtime.h"

#define RASPI4B_BT_WORKER_DEFAULT_PRIORITY 90
#define RASPI4B_BT_WORKER_DEFAULT_STACK 16384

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
