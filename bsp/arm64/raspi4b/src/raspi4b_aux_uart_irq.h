/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_uart_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/serial/bcm2835_aux_uart.h"
#include "raspi4b_aux_irq.h"

/* Bind one exclusively owned AUX mini UART to the shared AUX IRQ dispatcher
 * as the UART slot (bit 0). The UART core still owns its registers, clock
 * and pin routing; this adapter only supplies the dispatcher's
 * pending/handle/quiesce callbacks so the UART's existing RX interrupt path
 * (IIR check, 8-byte FIFO drain, error handling, notification) is driven by
 * the shared GIC line without duplicating register logic.
 */
struct raspi4b_aux_uart_irq_s
{
  struct raspi4b_aux_uart_irq_s *identity;
  struct bcm2835_aux_uart_s *uart;
  struct raspi4b_aux_irq_s *dispatcher;
  bool attached;
  bool ready;
  bool started;
  bool fault;
  unsigned int starts;
  unsigned int stops;
  int last_error;
};

/* Attach the UART as slot 0. The UART must already be configured with its
 * RX path prepared (bcm2835_aux_uart_rx_prepare) and must not currently have
 * RX interrupts enabled. No GIC or MMIO access happens here. */
int raspi4b_aux_uart_irq_attach(struct raspi4b_aux_uart_irq_s *session,
                                struct bcm2835_aux_uart_s *uart,
                                struct raspi4b_aux_irq_s *dispatcher);

/* Enable the shared AUX dispatcher and the UART RX interrupt together. The
 * UART RX path must already be prepared. A failure rolls back both masks in
 * reverse order; an uncertain dispatcher state is retained as FAULT.
 */
int raspi4b_aux_uart_irq_start(struct raspi4b_aux_uart_irq_s *session);

/* Remove the UART slot after quiescing it. Fails and retains state if the
 * dispatcher reports a pending source or a callback failure. */
int raspi4b_aux_uart_irq_stop(struct raspi4b_aux_uart_irq_s *session);

/* Remove the UART slot after quiescing it. Fails and retains state if the
 * dispatcher reports a pending source or a callback failure. */
int raspi4b_aux_uart_irq_detach(struct raspi4b_aux_uart_irq_s *session);

/* Owner-only recovery after repairing the cause. Quiesces the UART slot,
 * detaches it from the shared dispatcher and clears the session without
 * replaying an interrupt or re-enabling a failed line.
 */
int raspi4b_aux_uart_irq_recover_close(
  struct raspi4b_aux_uart_irq_s *session);

/* Optional byte-consumer view used by board owners that want to replace a
 * polling UART read with the prepared RX ring. It does not touch hardware and
 * returns the same timeout/error shape as the polling AUX UART read. */
int raspi4b_aux_uart_irq_read(struct raspi4b_aux_uart_irq_s *session,
                              uint8_t *bytes, size_t count,
                              unsigned int timeout_us,
                              uint64_t (*now_us)(void *context),
                              void *now_context);
