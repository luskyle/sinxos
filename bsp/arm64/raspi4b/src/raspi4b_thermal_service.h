/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_service.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_thermal_status_s
{
  bool guard_active;
  int32_t millidegrees;
  uint32_t raw;
  uint64_t samples;
  uint64_t warnings;
  uint64_t criticals;
  uint64_t faults;
  uint8_t level;
  uint8_t last_action;
  int last_error;
};

/* Start the resident guarded monitor with fixed conservative thresholds. */
int raspi4b_thermal_service_start(void);

/* Snapshot the guard when active; otherwise perform one read-only AVS sample.
 * The guard path performs no hardware access.  Output changes only on success. */
int raspi4b_thermal_service_status(struct raspi4b_thermal_status_s *status);
