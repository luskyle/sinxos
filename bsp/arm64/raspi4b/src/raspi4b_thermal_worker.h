/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_worker.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/wqueue.h"
#include "drivers/thermal/bcm2711_thermal_monitor.h"

#define RASPI4B_THERMAL_WORKER_PRIORITY 90
#define RASPI4B_THERMAL_WORKER_STACK 4096

enum raspi4b_thermal_worker_state_e
{
  RASPI4B_THERMAL_WORKER_IDLE = 0,
  RASPI4B_THERMAL_WORKER_RUNNING,
  RASPI4B_THERMAL_WORKER_STOPPING,
  RASPI4B_THERMAL_WORKER_FAILED,
  RASPI4B_THERMAL_WORKER_CLOSED
};

typedef void (*raspi4b_thermal_report_fn)(
  void *argument, const struct bcm2711_thermal_monitor_status_s *status,
  uint8_t action);

struct raspi4b_thermal_worker_config_s
{
  struct bcm2711_thermal_s sensor;
  int32_t warning_millidegrees;
  int32_t warning_clear_millidegrees;
  int32_t critical_millidegrees;
  int32_t critical_clear_millidegrees;
  unsigned long sample_ticks;
  uint8_t maximum_failures;
  raspi4b_thermal_report_fn report;
  void *report_argument;
};

struct raspi4b_thermal_worker_stats_s
{
  uint8_t state;
  int last_action;
  int last_error;
  uint64_t polls;
  struct bcm2711_thermal_monitor_status_s monitor;
};

struct raspi4b_thermal_worker_s
{
  struct raspi4b_thermal_worker_s *identity;
  struct kwork_wqueue_s *queue;
  struct work_s work;
  struct bcm2711_thermal_monitor_s monitor;
  unsigned long sample_ticks;
  raspi4b_thermal_report_fn report;
  void *report_argument;
  struct raspi4b_thermal_worker_stats_s stats;
  bool running;
  bool stop_requested;
};

/* Create one dedicated queue and bind a validated sensor monitor. The sample
 * period is sample_ticks * USEC_PER_TICK and must fit a positive int64
 * microsecond period. No sample or hardware access occurs until start. */
int raspi4b_thermal_worker_initialize(
  struct raspi4b_thermal_worker_s *worker,
  const struct raspi4b_thermal_worker_config_s *config);

/* Schedule an immediate first sample. Allowed from IDLE or CLOSED unless the
 * monitor is in FAULT. A pending or running worker returns -EBUSY. */
int raspi4b_thermal_worker_start(struct raspi4b_thermal_worker_s *worker);

/* Cancel a pending sample or request cooperative stop from the report
 * callback. Cancellation failure latches FAILED and preserves cleanup error. */
int raspi4b_thermal_worker_stop(struct raspi4b_thermal_worker_s *worker);

/* Copy worker state and the monitor status atomically. */
int raspi4b_thermal_worker_status(
  const struct raspi4b_thermal_worker_s *worker,
  struct raspi4b_thermal_worker_stats_s *stats);

/* Explicitly recover a worker stopped by monitor FAULT. Leaves it CLOSED so
 * start performs one immediate sample. No hardware is accessed here. */
int raspi4b_thermal_worker_recover(struct raspi4b_thermal_worker_s *worker);

/* Free the queue only when no work is pending or running. */
int raspi4b_thermal_worker_uninitialize(
  struct raspi4b_thermal_worker_s *worker);
