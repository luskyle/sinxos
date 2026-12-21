/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_manager_boot.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_uart_manager.h"

#define RASPI4B_UART_MANAGER_BOOT_MAX_UART_HZ 48000000u
#define RASPI4B_UART_MANAGER_BOOT_APB_MIN_HZ 250000000u
#define RASPI4B_UART_MANAGER_BOOT_APB_MAX_HZ 500000000u

/* Establish the single board-owned UART2..5 manager during late init. Every
 * FDT-enabled UART is stopped, checked quiet and exposed as its raw exclusive
 * /dev/ttyS node; no transfer, reconfiguration, boot command or blocking
 * wakeup is created. A retained partial failure is recovered before returning
 * the original error; cleanup failure returns -EUCLEAN for explicit recovery. */
int raspi4b_uart_manager_boot_start(void);

/* Release a healthy boot manager or retry cleanup of a retained failure. The
 * underlying manager applies its complete open/configured/fault preflight. */
int raspi4b_uart_manager_boot_close(void);
int raspi4b_uart_manager_boot_recover_close(void);

int raspi4b_uart_manager_boot_status(
  struct raspi4b_uart_manager_status_s *status);
