/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_frequency.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_cpu_frequency.h"
#include "raspi4b_thermal_guard.h"

struct raspi4b_thermal_frequency_config_s
{
  struct raspi4b_cpu_frequency_config_s rates;
  int32_t warning_millidegrees;
  int32_t warning_clear_millidegrees;
  int32_t critical_millidegrees;
  int32_t critical_clear_millidegrees;
  unsigned long sample_ticks;
  uint8_t maximum_failures;
};

struct raspi4b_thermal_frequency_status_s
{
  struct raspi4b_cpu_frequency_status_s cpu;
  struct raspi4b_thermal_guard_event_s guard;
  struct raspi4b_thermal_worker_stats_s worker;
  int last_error;
  bool started;
  bool fault;
};

struct raspi4b_thermal_frequency_s
{
  struct raspi4b_thermal_frequency_s *identity;
  struct raspi4b_cpu_frequency_s cpu;
  struct raspi4b_thermal_guard_s guard;
  int last_error;
  bool started;
  bool fault;
  bool busy;
};

/* Compose the CPU frequency actuator and thermal guard. initialize performs
 * no sample or clock write. start acquires the original CPU rate before any
 * monitor sample can invoke the adapter; stop/recover stop the monitor before
 * restoring the CPU clock so no callback can race clock release. */
int raspi4b_thermal_frequency_initialize(
  struct raspi4b_thermal_frequency_s *policy,
  const struct raspi4b_thermal_frequency_config_s *config);
int raspi4b_thermal_frequency_start(
  struct raspi4b_thermal_frequency_s *policy);
int raspi4b_thermal_frequency_stop(
  struct raspi4b_thermal_frequency_s *policy);
int raspi4b_thermal_frequency_recover_close(
  struct raspi4b_thermal_frequency_s *policy);
int raspi4b_thermal_frequency_status(
  const struct raspi4b_thermal_frequency_s *policy,
  struct raspi4b_thermal_frequency_status_s *status);
int raspi4b_thermal_frequency_uninitialize(
  struct raspi4b_thermal_frequency_s *policy);

/* Guard action callback whose argument is raspi4b_cpu_frequency_s. Only
 * entered-level transitions change frequency; sampled/failed/steady actions
 * are ignored. Sensor FAULT maps to the critical frequency ceiling. */
int raspi4b_thermal_frequency_action(
  void *argument, const struct bcm2711_thermal_monitor_status_s *status,
  uint8_t action);

#ifdef CONFIG_RASPI4B_THERMAL_FREQUENCY_BOOT
int raspi4b_thermal_frequency_boot_start(void);
#endif
