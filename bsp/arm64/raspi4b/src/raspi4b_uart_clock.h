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
  unsigned int acquired_mask; /* Bits 0..3: UART2..5 consumers. */
  unsigned int reconcile_uart; /* Last card whose clock19 lease was released. */
  bool acquired;
  bool cprman_held;
  bool fault;
  struct raspi4b_uart_platform_s platform;
};

/* Install one UART bus clock adapter that can serve all UART2..5 consumers.
 * acquire verifies APB clock20 within the caller's proven continuous range;
 * the first consumer acquires UARTCLK clock19 as one fixed oscillator lease
 * no faster than maximum_uart_hz, and later consumers share it. release takes
 * the UART resources, removes only that consumer and restores clock19 after
 * the last consumer. Failure retains affected consumer/lease state and FAULT
 * for explicit retry through release. This grants no GPIO, controller, power
 * receiver or continuous APB proof.
 */
int raspi4b_uart_clock_initialize(struct raspi4b_uart_clock_s *adapter,
                                  struct bcm2711_cprman_s *cprman,
                                  uint32_t maximum_uart_hz,
                                  uint32_t apb_minimum_hz,
                                  uint32_t apb_maximum_hz);
