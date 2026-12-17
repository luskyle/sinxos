/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_clock.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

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

int raspi4b_clock_discover(const void *fdt, unsigned int fdt_size,
                           uintptr_t mailbox_base,
                           uint32_t mailbox_bus_address);
int raspi4b_clock_initialize(void);
int raspi4b_clock_selftest(struct raspi4b_clock_test_result_s *result);
int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman);
