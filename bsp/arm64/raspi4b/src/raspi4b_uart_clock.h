/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_clock.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"
#include "raspi4b_uart_bus.h"

struct raspi4b_uart_clock_s
{
  struct raspi4b_uart_clock_s *identity;
  struct bcm2711_cprman_s *cprman;
  uint32_t maximum_uart_hz;
  uint32_t apb_minimum_hz;
  uint32_t apb_maximum_hz;
  uint32_t observed_apb_hz;
  uint32_t acquired_uart_hz;
  bool acquired;
  bool fault;
  struct raspi4b_uart_platform_s platform;
};

/* Install UART bus clock acquisition callbacks. acquire verifies APB clock20
 * within the caller's proven continuous range, acquires UARTCLK clock19 as a
 * fixed oscillator lease no faster than maximum_uart_hz, then rechecks APB.
 * release rechecks APB, restores clock19 and verifies the mapping again.
 * Failure retains acquired state/FAULT for explicit retry through release.
 * This grants no GPIO, controller, power receiver or continuous APB proof.
 */
int raspi4b_uart_clock_initialize(struct raspi4b_uart_clock_s *adapter,
                                  struct bcm2711_cprman_s *cprman,
                                  uint32_t maximum_uart_hz,
                                  uint32_t apb_minimum_hz,
                                  uint32_t apb_maximum_hz);
