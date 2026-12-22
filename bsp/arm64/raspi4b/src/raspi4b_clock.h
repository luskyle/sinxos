/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_clock.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"
#include "drivers/clock/firmware_clock.h"

struct raspi4b_clock_test_result_s
{
  uint32_t oscillator_hz;
  uint32_t cprman_uart_hz;
  uint32_t firmware_uart_hz;
  uint32_t cprman_emmc2_hz;
  uint32_t firmware_emmc2_hz;
  unsigned int uart_source;
  unsigned int emmc2_source;
  bool uart_enabled;
  bool firmware_uart_enabled;
};

struct bcm2711_cprman_s;

struct raspi4b_bsc_clock_observation_s
{
  struct firmware_clock_limits_s limits;
  uint32_t observed_before_hz;
  uint32_t observed_after_hz;
};

int raspi4b_clock_discover(const void *fdt, unsigned int fdt_size,
                           uintptr_t mailbox_base,
                           uint32_t mailbox_bus_address);
int raspi4b_clock_initialize(void);
int raspi4b_clock_selftest(struct raspi4b_clock_test_result_s *result);
int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman);
/* Observe VPU/core and its advertised firmware range. No MMIO clock writes
 * or pin/bus admission. A successful result grants no lease and does not
 * promise that the observed range remains valid for a future transfer.
 */
int raspi4b_clock_bsc_observe(struct raspi4b_bsc_clock_observation_s *result);
/* Explicit firmware clock observations/writes through the validated board
 * mailbox. set_rate requires the caller to own and serialize the clock ID and
 * to retain its own recovery policy; it is not a lease or boot-time action. */
int raspi4b_clock_firmware_measured(unsigned int clock_id,
                                    uint32_t *rate_hz);
int raspi4b_clock_firmware_set_rate(unsigned int clock_id,
                                    uint32_t requested_hz, uint32_t *actual_hz);
/* Copy the validated mailbox coordinates for a lower driver that needs to
 * own a firmware clock session. No hardware access or clock claim occurs. */
int raspi4b_clock_firmware_provider(struct firmware_clock_s *provider);
