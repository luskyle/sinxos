/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_vpu_clock.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"
#include "raspi4b_spi_bus.h"

/* Explicit caller-supplied continuous VPU parent range for normal SPI.  The
 * adapter validates boundary observations but cannot prove that firmware or
 * another owner preserves the range between them.  Single observations and
 * firmware-advertised limits are not a clock lease.
 */
struct raspi4b_spi_vpu_clock_s
{
  struct raspi4b_spi_vpu_clock_s *identity;
  struct bcm2711_cprman_s *cprman;
  uint32_t minimum_hz;
  uint32_t maximum_hz;
  uint32_t observed_hz;
  bool acquired;
  bool fault;
  struct raspi4b_spi_platform_s platform;
};

/* Install read-only VPU clock20 acquire/release callbacks.  Initialization
 * performs no MMIO and grants no controller, pin, power or consumer ownership.
 * Acquire rejects a non-VPU resource, faulted CPRMAN, ungated/invalid source
 * or a rate outside the explicit range, then returns maximum_hz as the fixed
 * value (minimum==maximum) or continuous upper bound (minimum<maximum).
 * Release re-observes the clock and retains acquired/fault on drift.
 */
int raspi4b_spi_vpu_clock_initialize(
  struct raspi4b_spi_vpu_clock_s *adapter,
  struct bcm2711_cprman_s *cprman,
  uint32_t minimum_hz, uint32_t maximum_hz);
