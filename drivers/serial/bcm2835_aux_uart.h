/****************************************************************************
 * drivers/serial/bcm2835_aux_uart.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2835_AUX_UART_RX_CAPACITY 64u
#define BCM2835_AUX_UART_RX_FIFO 8u
#define BCM2835_AUX_UART_IRQ_BUDGET 8u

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
  unsigned char rx_buffer[BCM2835_AUX_UART_RX_CAPACITY];
  unsigned int rx_head;
  unsigned int rx_tail;
  unsigned int rx_interrupts;
  unsigned int rx_received;
  unsigned int rx_overruns;
  unsigned int rx_overflow;
  unsigned int rx_errors;
  int rx_error;
  int (*rx_notify)(void *argument);
  void *rx_notify_argument;
  bool rx_enabled;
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

/* Interrupt receive path. The caller owns the shared AUX level-high GIC IRQ
 * and the AUX top-level status register, and must call the interrupt path only
 * when the AUX mini-UART source bit is set. The core drains only its own RX
 * FIFO (8 bytes per budget pass), latches errors and overflow separately from
 * queued good bytes, and posts the empty-to-ready notification once per pass.
 * Enabling RX interrupts sets only IER.RX; TX interrupts remain disabled.
 */
int bcm2835_aux_uart_rx_prepare(struct bcm2835_aux_uart_s *uart,
                                int (*notify)(void *argument),
                                void *argument);
int bcm2835_aux_uart_rx_enable(struct bcm2835_aux_uart_s *uart);
int bcm2835_aux_uart_rx_disable(struct bcm2835_aux_uart_s *uart);
int bcm2835_aux_uart_rx_interrupt(struct bcm2835_aux_uart_s *uart);
int bcm2835_aux_uart_rx_ready(const struct bcm2835_aux_uart_s *uart);
int bcm2835_aux_uart_rx_pop(struct bcm2835_aux_uart_s *uart, unsigned char *byte);
int bcm2835_aux_uart_rx_error_pending(struct bcm2835_aux_uart_s *uart);

/* Read-only check of the peripheral's own interrupt status: returns 1 when
 * IIR reports a pending RX interrupt, 0 when quiet, or a negative errno.
 * It does not clear the source. Used as the shared AUX dispatcher's pending
 * callback; the caller owns the GIC and AUX top-level status register. */
int bcm2835_aux_uart_rx_pending(struct bcm2835_aux_uart_s *uart);

struct bcm2835_aux_uart_rx_counters_s
{
  unsigned int received;
  unsigned int overruns;
  unsigned int overflow;
  unsigned int errors;
  unsigned int interrupts;
};

int bcm2835_aux_uart_rx_counters(
  const struct bcm2835_aux_uart_s *uart,
  struct bcm2835_aux_uart_rx_counters_s *counters);
