/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_rx.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/serial/pl011_rx.h"
#include "raspi4b_uart_board.h"
#include "raspi4b_uart_irq.h"

struct raspi4b_uart_rx_config_s
{
  struct raspi4b_uart_board_s *board; /* Configured and active PL011 owner. */
  struct raspi4b_uart_irq_s *irq;    /* Shared exclusive GIC153 owner. */
  int (*notify)(void *argument);     /* IRQ-safe empty-to-ready notification. */
  void *argument;
  int (*tx_notify)(void *argument);  /* IRQ-safe FIFO-space wakeup. */
  void *tx_argument;
  int (*modem_notify)(void *argument); /* IRQ-safe CTS-change wakeup. */
  void *modem_argument;
};

struct raspi4b_uart_rx_counters_s
{
  unsigned int cts;
  unsigned int rx;
  unsigned int frame;
  unsigned int overrun;
  unsigned int parity;
  unsigned int brk;
  unsigned int buf_overrun;
};

struct raspi4b_uart_rx_s
{
  struct raspi4b_uart_rx_s *identity;
  struct raspi4b_uart_board_s *board;
  struct raspi4b_uart_irq_s *irq;
  struct pl011_rx_s receiver;
  int (*tx_notify)(void *argument);
  void *tx_argument;
  int (*modem_notify)(void *argument);
  void *modem_argument;
  struct pl011_rx_counters_s completed;
  unsigned int cts_changes;
  bool modem_cts;
  bool started;
  bool tx_waiting;
  bool tx_cts_waiting;
  bool modem_waiting;
  bool fault;
  int last_error;
};

/* Bind one configured board UART to the shared GIC153 dispatcher. No register
 * is accessed until start. The caller must stop/recover RX before invoking
 * board configure/stop/restore/close because RX owns the live RX/RT interrupt
 * mask bits while started. */
int raspi4b_uart_rx_initialize(struct raspi4b_uart_rx_s *rx,
                               const struct raspi4b_uart_rx_config_s *config);

/* Prepare the bounded 255-byte receive ring, attach this UART's shared-IRQ
 * pending/handle/quiesce callbacks, program IMSC RX/RT bits and enable the
 * dispatcher. A partially failed enable is rolled back; uncertain source
 * quiescence retains the shared owner fault and this receiver state. */
int raspi4b_uart_rx_start(struct raspi4b_uart_rx_s *rx);

/* Mask/acknowledge this source and detach its dispatcher slot. Other UARTs
 * remain registered and the shared GIC line is restored only when it was
 * enabled and other slots remain. */
int raspi4b_uart_rx_stop(struct raspi4b_uart_rx_s *rx);

/* Poll the already-drained interrupt ring for count bytes under one absolute
 * timeout and non-ready polling budget. An error/timeout zeros the complete
 * caller buffer. timeout_us is 1..1000000. A notification callback can wake
 * a future blocking consumer, but this function never sleeps on a semaphore.
 */
int raspi4b_uart_rx_read(struct raspi4b_uart_rx_s *rx, uint8_t *bytes,
                         size_t count, unsigned int timeout_us);

/* Discard queued software bytes and drain the bounded PL011 receiver FIFO
 * while the receiver remains started and healthy. A stuck FIFO or shared IRQ
 * fault retains this receiver in FAULT for owner recovery. */
int raspi4b_uart_rx_flush(struct raspi4b_uart_rx_s *rx);

/* Arm TXIM when the PL011 FIFO is full, or CTSMIM when flow control is
 * enabled and CTS is low. Returns 1 when armed, 0 for a non-event backpressure
 * state, or a negative fault.
 * The registered tx_notify is called from the shared GIC153 handler
 * after TXIM is disabled, so a writer rechecks FIFO/CTS and re-arms. */
int raspi4b_uart_rx_tx_arm(struct raspi4b_uart_rx_s *rx);
int raspi4b_uart_rx_tx_disarm(struct raspi4b_uart_rx_s *rx);

/* Query the route-filtered modem status and fold the current CTS sample into
 * the change count. Two-pin routes remain -ENOTSUP. */
int raspi4b_uart_rx_modem_status(struct raspi4b_uart_rx_s *rx,
                                 struct pl011_uart_modem_s *modem);

/* Snapshot CTS and arm its shared interrupt for a later transition. Returns 1
 * when armed, 0 when a transition occurred during the arm window and the
 * caller must re-read status, or a negative fault. A TX waiter may own the
 * same CTSMIM bit; in that case the source stays enabled and both waiters
 * receive their own notification when it fires. */
int raspi4b_uart_rx_modem_arm(struct raspi4b_uart_rx_s *rx,
                              struct pl011_uart_modem_s *modem);
int raspi4b_uart_rx_modem_disarm(struct raspi4b_uart_rx_s *rx);

/* Copy cumulative counters from completed receiver sessions plus the live
 * receiver. Flush and reconfiguration do not erase the counters; owner close
 * and recover_close reset them with the receiver object. */
int raspi4b_uart_rx_counters(struct raspi4b_uart_rx_s *rx,
                             struct raspi4b_uart_rx_counters_s *counters);

/* Read the pending PL011 line-error classification without consuming it or
 * changing the software receive ring. */
int raspi4b_uart_rx_errors(struct raspi4b_uart_rx_s *rx, uint32_t *mask);
int raspi4b_uart_rx_take_errors(struct raspi4b_uart_rx_s *rx,
                                uint32_t allowed_mask);

/* Healthy close requires no started receiver. */
int raspi4b_uart_rx_uninitialize(struct raspi4b_uart_rx_s *rx);

/* Owner-only after the shared dispatcher has been closed/recovered (or this
 * UART's slot was otherwise removed). Mask/acknowledge again, verify the slot
 * is gone, erase queued bytes and clear the receiver. An active/faulted
 * dispatcher slot is retained with -EUCLEAN until its owner recovers first.
 */
int raspi4b_uart_rx_recover_close(struct raspi4b_uart_rx_s *rx);
