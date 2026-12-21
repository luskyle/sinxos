/****************************************************************************
 * drivers/serial/bcm2835_aux_uart.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

struct bcm2835_aux_uart_ops_s
{
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  void *context;
};

struct bcm2835_aux_uart_s
{
  struct bcm2835_aux_uart_s *identity;
  struct bcm2835_aux_uart_ops_s ops;
  uint32_t aux_clock_hz;
  uint32_t baud_hz;
  uint32_t actual_baud_hz;
  uint32_t divisor_reg;
  uint32_t original_ier;
  uint32_t original_mcr;
  uint32_t original_lcr;
  uint32_t original_cntl;
  uint32_t original_baud;
  uint32_t current_ier;
  uint32_t current_mcr;
  uint32_t current_lcr;
  uint32_t current_cntl;
  uint32_t current_baud;
  bool ready;
  bool active;
  bool fault;
  bool flow_control;
};

/* Pure rounded mini-UART divisor: floor((aux_clock_hz + 4*baud)/(8*baud)).
 * The register receives divisor-1. Returns ERRANGE outside 1..65536 and the
 * resulting integer-divided actual baud for caller tolerance checks.
 */
int bcm2835_aux_uart_divisor(uint32_t aux_clock_hz, uint32_t baud_hz,
                             uint32_t *divisor_reg, uint32_t *actual_baud_hz);

/* initialize reads IER/MCR/LCR/CNTL/BAUD and preserves them. The caller owns
 * the AUX clock0, MMIO window and GPIO routing exclusively. configure is only
 * accepted while inactive, requires actual baud within two percent, programs
 * 8N1 and enables both TX/RX; optional automatic RTS/CTS enables flow control.
 */
int bcm2835_aux_uart_initialize(struct bcm2835_aux_uart_s *uart,
                                const struct bcm2835_aux_uart_ops_s *ops,
                                uint32_t aux_clock_hz);
int bcm2835_aux_uart_configure(struct bcm2835_aux_uart_s *uart,
                               uint32_t baud_hz, bool flow_control);
/* Bounded polled transfers. write waits for LSR not-full and CTS when flow
 * control is enabled, then drains to TEMT within the same absolute timeout;
 * receive error flags never block TX. CTS never blocks read: read waits for DR
 * and rejects OE/PE/FE/BI. timeout_us is 1..1000000 and the operation budget
 * is timeout_us*2+1024 reads. Faults disable TX/RX and latch FAULT; read
 * failure clears the complete caller buffer. No DMA or IRQ.
 */
int bcm2835_aux_uart_write(struct bcm2835_aux_uart_s *uart,
                           const uint8_t *bytes, size_t count,
                           unsigned int timeout_us);
int bcm2835_aux_uart_read(struct bcm2835_aux_uart_s *uart,
                          uint8_t *bytes, size_t count,
                          unsigned int timeout_us);
int bcm2835_aux_uart_stop(struct bcm2835_aux_uart_s *uart);
/* Owner-only after repairing the cause. Establish a verified stopped state:
 * RX/TX and interrupts off, original LCR/BAUD/MCR, then clear FAULT. This
 * reconciles uncertain register state after a failed multi-register rollback;
 * restore still returns original IER/CNTL. Never resumes a transfer.
 */
int bcm2835_aux_uart_recover(struct bcm2835_aux_uart_s *uart);
int bcm2835_aux_uart_restore(struct bcm2835_aux_uart_s *uart);
int bcm2835_aux_uart_uninitialize(struct bcm2835_aux_uart_s *uart);
