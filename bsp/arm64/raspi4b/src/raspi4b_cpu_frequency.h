/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_cpu_frequency.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/firmware_clock.h"
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

enum raspi4b_cpu_frequency_level_e
{
  RASPI4B_CPU_FREQUENCY_ORIGINAL = 0,
  RASPI4B_CPU_FREQUENCY_NORMAL = 1,
  RASPI4B_CPU_FREQUENCY_WARNING = 2,
  RASPI4B_CPU_FREQUENCY_CRITICAL = 3
};

struct raspi4b_cpu_frequency_config_s
{
  uint32_t normal_hz;
  uint32_t warning_hz;
  uint32_t critical_hz;
};

struct raspi4b_cpu_frequency_status_s
{
  uint32_t normal_hz;
  uint32_t warning_hz;
  uint32_t critical_hz;
  uint32_t original_hz;
  uint32_t current_hz;
  uint32_t requests;
  int last_error;
  uint8_t level;
  bool started;
  bool fault;
};

struct raspi4b_cpu_frequency_s
{
  struct raspi4b_cpu_frequency_s *identity;
  struct firmware_clock_session_s session;
  struct raspi4b_cpu_frequency_config_s config;
  uint32_t requests;
  int last_error;
  uint8_t level;
  bool started;
  bool fault;
  bool busy;
};

/* Explicit CPU frequency actuator over firmware clock ARM. initialize performs
 * no hardware access. start claims the clock, validates that the original
 * rate lies inside critical..normal and does not change frequency. Emergency
 * levels are upper bounds: a firmware clamp above the requested warning or
 * critical target faults the controller instead of claiming throttling.
 * stop/recover always restore the exact original configured rate.
 */
int raspi4b_cpu_frequency_initialize(
  struct raspi4b_cpu_frequency_s *controller,
  const struct raspi4b_cpu_frequency_config_s *config);
int raspi4b_cpu_frequency_start(struct raspi4b_cpu_frequency_s *controller);
int raspi4b_cpu_frequency_set_level(
  struct raspi4b_cpu_frequency_s *controller, uint8_t level,
  uint32_t *actual_hz);
int raspi4b_cpu_frequency_stop(struct raspi4b_cpu_frequency_s *controller);
int raspi4b_cpu_frequency_recover_close(
  struct raspi4b_cpu_frequency_s *controller);
int raspi4b_cpu_frequency_status(
  const struct raspi4b_cpu_frequency_s *controller,
  struct raspi4b_cpu_frequency_status_s *status);
int raspi4b_cpu_frequency_uninitialize(
  struct raspi4b_cpu_frequency_s *controller);
