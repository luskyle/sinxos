/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_vpu_clock.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"
#include "raspi4b_i2c_bus.h"

/* Explicit caller-supplied continuous VPU parent range.  The adapter checks
 * the observed clock at acquire/release but cannot prevent firmware or another
 * owner from changing it between those observations.  No value returned by a
 * single observation or firmware limits query establishes this contract.
 */
struct raspi4b_i2c_vpu_clock_s
{
  struct raspi4b_i2c_vpu_clock_s *identity;
  struct bcm2711_cprman_s *cprman;
  uint32_t minimum_hz;
  uint32_t maximum_hz;
  uint32_t observed_hz;
  bool acquired;
  bool fault;
  struct raspi4b_i2c_platform_s platform;
};

/* Install read-only CPRMAN VPU clock20 admission callbacks.  Initialization
 * performs no MMIO and grants no controller, pin, power or consumer ownership.
 * The caller owns the validated CPRMAN mapping and guarantees that the VPU
 * clock stays within minimum_hz..maximum_hz for every operation and recovery.
 * Acquire rejects a non-VPU resource, faulted CPRMAN, ungated/source-invalid
 * observation or a rate outside the contract, returning that exact range to
 * the I2C bus.  Release re-observes the clock and retains fault on drift;
 * it never changes PLLs or VPU clock registers.
 */
int raspi4b_i2c_vpu_clock_initialize(
  struct raspi4b_i2c_vpu_clock_s *adapter,
  struct bcm2711_cprman_s *cprman,
  uint32_t minimum_hz, uint32_t maximum_hz);
