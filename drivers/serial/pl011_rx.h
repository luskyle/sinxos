/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define PL011_RX_CAPACITY 256u
#include "pl011_uart.h"

struct pl011_rx_counters_s
{
  unsigned int rx;
  unsigned int frame;
  unsigned int overrun;
  unsigned int parity;
  unsigned int brk;
  unsigned int buf_overrun;
};

struct pl011_rx_s
{
  uintptr_t base;
  int (*notify)(void *arg);
  void *arg;
  unsigned char buffer[PL011_RX_CAPACITY];
  unsigned int head;
  unsigned int tail;
  unsigned int interrupts;
  unsigned int received;
  unsigned int errors;
  unsigned int overflow;
  unsigned int frame_errors;
  unsigned int overrun_errors;
  unsigned int parity_errors;
  unsigned int break_errors;
  unsigned int budget_exits;
  uint32_t error_mask;
  int error;
};

/* Caller exclusively owns an already clocked/configured PL011. These calls
 * do not change baud, pins, FIFO configuration or transmitter state.
 * The BSP validates/maps MMIO, routes the IRQ and serializes pop/ready with
 * the ISR. notify is an IRQ-safe, nonblocking empty-to-ready notification.
 */

int pl011_rx_prepare(struct pl011_rx_s *rx, uintptr_t base,
                      int (*notify)(void *), void *arg);
int pl011_rx_enable(struct pl011_rx_s *rx);
int pl011_rx_disable(struct pl011_rx_s *rx);
/* Toggle only the shared-line TX FIFO interrupt bit, preserving RX/RT bits.
 * The caller owns the dispatcher and must disarm before close/recovery. */
int pl011_rx_tx_mask(struct pl011_rx_s *rx, bool enable);
/* Toggle only CTS modem-status interrupt while preserving RX/TX/RT bits. */
int pl011_rx_cts_mask(struct pl011_rx_s *rx, bool enable);
int pl011_rx_interrupt(struct pl011_rx_s *rx);
int pl011_rx_ready(const struct pl011_rx_s *rx);
/* Copy cumulative receive and error counters atomically with respect to the
 * IRQ handler. Counters survive flush but reset on the next prepare. */
int pl011_rx_counters(const struct pl011_rx_s *rx,
                      struct pl011_rx_counters_s *counters);

/* Discard bytes already in the software ring and receiver FIFO and clear a
 * latched receive error. The caller owns the configured PL011 and guarantees
 * exclusive access to the receiver. Hardware drain is bounded to one FIFO
 * budget; failure leaves the software ring intact for recovery. */
int pl011_rx_flush(struct pl011_rx_s *rx);

/* One byte, -EAGAIN when empty, or a latched error without consuming good
 * bytes. After pop, the caller must arrange another wake if ready() is true.
 */

int pl011_rx_pop(struct pl011_rx_s *rx, unsigned char *byte);

/* Inspect the pending line-error classification without consuming it. The
 * mask is cleared when pl011_rx_pop() consumes the latched error or after
 * pl011_rx_flush() successfully empties the receiver. */
int pl011_rx_error_pending(const struct pl011_rx_s *rx, uint32_t *mask);

/* Report success as 0 only while no software byte, error latch, or classified
 * line error remains; otherwise return -EBUSY. This is a software-state query
 * and performs no MMIO. */
int pl011_rx_error_drained(const struct pl011_rx_s *rx);

/* Consume one latched error only when every classified bit is contained in
 * allowed_mask. Other error bits or an unknown latch remain untouched. */
int pl011_rx_error_take(struct pl011_rx_s *rx, uint32_t allowed_mask);
