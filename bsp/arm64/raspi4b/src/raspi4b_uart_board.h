/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_board.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_uart_clock.h"

struct raspi4b_uart_board_config_s
{
  const void *fdt;
  unsigned int fdt_size;
  unsigned int uart; /* 2..5. */
  struct bcm2711_cprman_s *cprman;
  uint32_t maximum_uart_hz;
  uint32_t apb_minimum_hz;
  uint32_t apb_maximum_hz;
  struct raspi4b_uart_clock_s *shared_clock; /* NULL: own embedded adapter. */
};

struct raspi4b_uart_board_status_s
{
  unsigned int uart;
  uint32_t maximum_uart_hz;
  uint32_t uart_clock_hz;
  uint32_t apb_observed_hz;
  uint32_t baud_hz;
  uint32_t actual_baud_hz;
  int last_error;
  bool ready;
  bool active;
  bool acquired;
  bool fault;
};

struct raspi4b_uart_board_s
{
  struct raspi4b_uart_board_s *identity;
  struct raspi4b_uart_bus_s bus;
  struct raspi4b_uart_clock_s clock;
  struct raspi4b_uart_clock_s *clock_state;
  struct raspi4b_uart_resources_s resources;
  unsigned int uart;
  int last_error;
  bool ready;
  bool fault;
};

/* Compose one enabled/conflict-free UART2..5 DTB node with the current
 * writable board pinctrl, an explicit already-initialized CPRMAN provider,
 * direct 0x200 MMIO callbacks, the ARM generic timer and the CPRMAN
 * clock19-fixed/clock20-range adapter. Initialization snapshots the stopped
 * PL011 and original pins, then applies ALT4/pull under a whole-pin lease.
 * No IRQ, DMA, transfer, OS node or boot call is created.
 */
int raspi4b_uart_board_initialize(
  struct raspi4b_uart_board_s *board,
  const struct raspi4b_uart_board_config_s *config);

int raspi4b_uart_board_configure(struct raspi4b_uart_board_s *board,
                                 uint32_t baud_hz, bool flow_control);
int raspi4b_uart_board_configure_format(
  struct raspi4b_uart_board_s *board, uint32_t baud_hz, bool flow_control,
  const struct pl011_uart_format_s *format);
int raspi4b_uart_board_write(struct raspi4b_uart_board_s *board,
                             const uint8_t *bytes, size_t count,
                             unsigned int timeout_us);
int raspi4b_uart_board_tx_ready(struct raspi4b_uart_board_s *board);
int raspi4b_uart_board_write_byte(struct raspi4b_uart_board_s *board,
                                  uint8_t byte);
int raspi4b_uart_board_read(struct raspi4b_uart_board_s *board,
                            uint8_t *bytes, size_t count,
                            unsigned int timeout_us);
int raspi4b_uart_board_flush(struct raspi4b_uart_board_s *board,
                             unsigned int timeout_us);
int raspi4b_uart_board_set_break(struct raspi4b_uart_board_s *board,
                                 bool enable);
int raspi4b_uart_board_modem_status(
  struct raspi4b_uart_board_s *board, struct pl011_uart_modem_s *modem);
int raspi4b_uart_board_set_rts(struct raspi4b_uart_board_s *board,
                               bool asserted);
int raspi4b_uart_board_stop(struct raspi4b_uart_board_s *board);
int raspi4b_uart_board_restore(struct raspi4b_uart_board_s *board);
int raspi4b_uart_board_recover(struct raspi4b_uart_board_s *board);
int raspi4b_uart_board_close(struct raspi4b_uart_board_s *board);
int raspi4b_uart_board_recover_close(struct raspi4b_uart_board_s *board);

/* Software snapshot only; performs no hardware access. */
int raspi4b_uart_board_status(
  const struct raspi4b_uart_board_s *board,
  struct raspi4b_uart_board_status_s *status);

#ifdef CONFIG_RASPI4B_UART_BOARD
/* Use the current runtime FDT and already initialized global CPRMAN and
 * pinctrl providers. Caller explicitly supplies the UART clock ceiling and
 * continuous APB range contract; no value is inferred from firmware limits.
 */
int raspi4b_uart_board_initialize_board(
  struct raspi4b_uart_board_s *board, unsigned int uart,
  uint32_t maximum_uart_hz, uint32_t apb_minimum_hz,
  uint32_t apb_maximum_hz);
#endif
