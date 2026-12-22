/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_frequency.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_thermal_guard.h"

/* Guard action callback whose argument is raspi4b_cpu_frequency_s. Only
 * entered-level transitions change frequency; sampled/failed/steady actions
 * are ignored. Sensor FAULT maps to the critical frequency ceiling. */
int raspi4b_thermal_frequency_action(
  void *argument, const struct bcm2711_thermal_monitor_status_s *status,
  uint8_t action);
