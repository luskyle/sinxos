/****************************************************************************
 * drivers/serial/pl011_uart.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define PL011_RX_ERROR_FRAME   (1u << 0)
#define PL011_RX_ERROR_PARITY  (1u << 1)
#define PL011_RX_ERROR_BREAK   (1u << 2)
#define PL011_RX_ERROR_OVERRUN (1u << 3)

struct pl011_uart_ops_s
{
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  void *context;
};

struct pl011_uart_format_s
{
  uint8_t data_bits; /* 5..8. */
  bool parity;
  bool odd;
  bool two_stop;
  bool stick;
};

struct pl011_uart_modem_s
{
  bool cts;
  bool rts;
  bool rts_known; /* False while hardware RTS flow control owns the pin. */
};

struct pl011_uart_s
{
  struct pl011_uart_s *identity;
  struct pl011_uart_ops_s ops;
  uint32_t uart_clock_hz;
  uint32_t baud_hz;
  uint32_t actual_baud_hz;
  uint32_t ibrd_reg;
  uint32_t fbrd_reg;
  uint32_t original_ibrd;
  uint32_t original_fbrd;
  uint32_t original_lcr_h;
  uint32_t original_cr;
  uint32_t original_ifls;
  uint32_t original_imsc;
  uint32_t original_dmacr;
  uint32_t current_ibrd;
  uint32_t current_fbrd;
  uint32_t current_lcr_h;
  uint32_t current_cr;
  uint32_t current_ifls;
  uint32_t current_imsc;
  uint32_t current_dmacr;
  bool ready;
  bool active;
  bool fault;
  bool flow_control;
};

/* Solve IBRD/FBRD for integer-only 8N1 (UARTCLK/(16*(IBRD+FBRD/64))).
 * Returns ERANGE unless IBRD is 1..65535; actual is reported as integer baud.
 */
int pl011_uart_divisor(uint32_t uart_clock_hz, uint32_t baud_hz,
                       uint32_t *ibrd, uint32_t *fbrd,
                       uint32_t *actual_baud_hz);

/* Read-only initialization snapshot of one exclusively owned PL011.  The
 * controller must be disabled (UARTEN/TXE/RXE clear), its receive status
 * clear, FIFOs empty and not busy, IMSC/DMACR zero, reserved bits zero, and
 * the caller must own UARTCLK, MMIO, pins and interrupts.  No register write
 * occurs and the call is rejected in interrupt context. */
int pl011_uart_initialize(struct pl011_uart_s *uart,
                          const struct pl011_uart_ops_s *ops,
                          uint32_t uart_clock_hz);

/* Program a verified stopped state with FIFO enabled, UARTEN/TXE/RXE,
 * optional RTSEn/CTSEn, 5..8 data bits, optional even/odd/stick parity and
 * one/two stop bits. configure is the fixed 8N1 wrapper. The caller supplies
 * a proven fixed UARTCLK; baud error must be within 2%. Any write/readback
 * failure attempts the original stopped state, latches FAULT and never
 * replays data. */
int pl011_uart_configure(struct pl011_uart_s *uart, uint32_t baud_hz,
                         bool flow_control);
int pl011_uart_configure_format(
  struct pl011_uart_s *uart, uint32_t baud_hz, bool flow_control,
  const struct pl011_uart_format_s *format);

/* Poll for TX FIFO space (and CTS when flow_control is enabled), write all
 * bytes, then wait TXFE and !BUSY under one absolute timeout.  RX waits for
 * data and rejects PL011 overrun/break/parity/framing flags, clearing the
 * complete caller buffer on failure.  timeout_us is 1..1000000; the deadline
 * is checked even when a FIFO becomes ready and a bounded poll budget also
 * limits a frozen/reversed time source.  Any failure stops RX/TX, clears
 * both FIFOs and latches FAULT.  No DMA or IRQ is used. */
int pl011_uart_write(struct pl011_uart_s *uart, const uint8_t *bytes,
                     size_t count, unsigned int timeout_us);
/* Nonblocking TX entry for a blocking upper layer. tx_ready returns 1 when
 * FIFO space and optional CTS permit one byte, 0 when backpressured, or a
 * negative fault. write_byte consumes that one-byte permission without
 * waiting for TXFE/BUSY; -EAGAIN means the owner must retry readiness. */
int pl011_uart_tx_ready(struct pl011_uart_s *uart);
int pl011_uart_write_byte(struct pl011_uart_s *uart, uint8_t byte);
int pl011_uart_read(struct pl011_uart_s *uart, uint8_t *bytes,
                    size_t count, unsigned int timeout_us);
int pl011_uart_flush(struct pl011_uart_s *uart, unsigned int timeout_us);
/* Enter/leave line break by setting LCR.BRK while retaining the configured
 * frame format. The operation checks register drift and readback; failures
 * retain FAULT after clearing BRK and FIFOs. stop/restore/recover also clear
 * BRK. Writes and flush return retry/busy while a caller-held break is active. */
int pl011_uart_set_break(struct pl011_uart_s *uart, bool enable);

/* Read CTS and manual RTS state after verifying the complete programmed
 * register snapshot. RTS is unknown when automatic RTSEn owns the output.
 * Modem read faults stop/clear the controller and latch FAULT. */
int pl011_uart_modem_status(struct pl011_uart_s *uart,
                            struct pl011_uart_modem_s *modem);
/* Drive the manual RTS bit only when automatic RTS flow control is off.
 * No DTR/DSR/DCD/RI pins are claimed by this PL011 board contract. */
int pl011_uart_set_rts(struct pl011_uart_s *uart, bool asserted);

/* Stop RX/TX, wait for !BUSY and discard both FIFO contents while retaining
 * the configured divisor and LCR.  restore writes the complete original
 * snapshot, including empty FIFOs, only after checking for external drift. */
int pl011_uart_stop(struct pl011_uart_s *uart);
int pl011_uart_restore(struct pl011_uart_s *uart);

/* Owner-only after repairing the cause.  Disable RX/TX, discard FIFO data,
 * establish a verified stopped state, restore the original snapshot, clear
 * FAULT, and never resume TX/RX. */
int pl011_uart_recover(struct pl011_uart_s *uart);
int pl011_uart_uninitialize(struct pl011_uart_s *uart);
