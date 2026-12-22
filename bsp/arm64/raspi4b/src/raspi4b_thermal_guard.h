/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_guard.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_thermal_worker.h"

typedef int (*raspi4b_thermal_guard_action_fn)(
  void *argument, const struct bcm2711_thermal_monitor_status_s *status,
  uint8_t action);

struct raspi4b_thermal_guard_config_s
{
  int32_t warning_millidegrees;
  int32_t warning_clear_millidegrees;
  int32_t critical_millidegrees;
  int32_t critical_clear_millidegrees;
  unsigned long sample_ticks;
  uint8_t maximum_failures;
  raspi4b_thermal_guard_action_fn action;
  void *action_argument;
};

struct raspi4b_thermal_guard_event_s
{
  uint64_t samples;
  uint64_t warnings;
  uint64_t criticals;
  uint64_t faults;
  int32_t millidegrees;
  uint8_t level;
  uint8_t last_action;
  uint64_t action_failures;
  int last_action_error;
};

struct raspi4b_thermal_guard_s
{
  struct raspi4b_thermal_guard_s *identity;
  struct raspi4b_thermal_worker_s worker;
  struct raspi4b_thermal_guard_event_s events;
  raspi4b_thermal_guard_action_fn action;
  void *action_argument;
};

/* Bind the already registered Pi 4B AVS sensor to the cooperative worker.
 * No sample or hardware access occurs until start.  The guard records bounded
 * transition counters and optional failure-aware action callback. The adapter
 * owns all hardware writes; guard faults do not claim cooling success. */
int raspi4b_thermal_guard_initialize(
  struct raspi4b_thermal_guard_s *guard,
  const struct raspi4b_thermal_guard_config_s *config);
int raspi4b_thermal_guard_start(struct raspi4b_thermal_guard_s *guard);
int raspi4b_thermal_guard_stop(struct raspi4b_thermal_guard_s *guard);
int raspi4b_thermal_guard_snapshot(
  const struct raspi4b_thermal_guard_s *guard,
  struct raspi4b_thermal_guard_event_s *events,
  struct raspi4b_thermal_worker_stats_s *stats);
int raspi4b_thermal_guard_recover(struct raspi4b_thermal_guard_s *guard);
int raspi4b_thermal_guard_uninitialize(struct raspi4b_thermal_guard_s *guard);
