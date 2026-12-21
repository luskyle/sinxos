/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define PL011_RX_CAPACITY 256u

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
  unsigned int budget_exits;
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

/* Discard bytes already in the software ring and receiver FIFO and clear a
 * latched receive error. The caller owns the configured PL011 and guarantees
 * exclusive access to the receiver. Hardware drain is bounded to one FIFO
 * budget; failure leaves the software ring intact for recovery. */
int pl011_rx_flush(struct pl011_rx_s *rx);

/* One byte, -EAGAIN when empty, or a latched error without consuming good
 * bytes. After pop, the caller must arrange another wake if ready() is true.
 */

int pl011_rx_pop(struct pl011_rx_s *rx, unsigned char *byte);
