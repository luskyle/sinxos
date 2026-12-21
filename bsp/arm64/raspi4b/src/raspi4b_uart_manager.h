/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_manager.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/serial/pl011_uart_dev.h"
#include "raspi4b_uart_clock.h"
#include "raspi4b_uart_irq.h"
#include "raspi4b_uart_rx.h"

#define RASPI4B_UART_MANAGER_COUNT 4u

struct raspi4b_uart_manager_config_s
{
  const void *fdt; /* Must remain immutable while the manager is active. */
  unsigned int fdt_size;
  struct bcm2711_cprman_s *cprman;
  uint32_t maximum_uart_hz;
  uint32_t apb_minimum_hz;
  uint32_t apb_maximum_hz;
  int (*notify)(void *argument); /* Shared per-queue empty-to-ready hook. */
  void *notify_argument;
};

struct raspi4b_uart_manager_slot_s
{
  struct raspi4b_uart_manager_s *manager;
  struct raspi4b_uart_board_s board;
  struct raspi4b_uart_rx_s rx;
  struct pl011_uart_dev_s stream;
  unsigned int uart;
  int (*notify)(void *argument);
  void *notify_argument;
};

struct raspi4b_uart_manager_s
{
  struct raspi4b_uart_manager_s *identity;
  struct raspi4b_uart_clock_s clock;
  struct raspi4b_uart_irq_s irq;
  struct raspi4b_uart_manager_slot_s slots[RASPI4B_UART_MANAGER_COUNT];
  const void *fdt;
  unsigned int fdt_size;
  struct bcm2711_cprman_s *cprman;
  uint32_t maximum_uart_hz;
  uint32_t apb_minimum_hz;
  uint32_t apb_maximum_hz;
  int (*notify)(void *argument);
  void *notify_argument;
  unsigned int available;
  unsigned int board_mask;
  unsigned int rx_mask;
  unsigned int stream_mask;
  int last_error;
  bool ready;
  bool fault;
};

struct raspi4b_uart_manager_status_s
{
  unsigned int available;
  unsigned int boards;
  unsigned int receivers;
  unsigned int streams;
  int last_error;
  bool ready;
  bool fault;
};

/* Compose every enabled UART in the runtime FDT with one shared clock19 lease,
 * one GIC153 owner, independent board/RX state and /dev/ttyS2..5 character
 * nodes. Initialization stops all PL011s and leaves every board unmasked:
 * each enabled UART is verified IMSC=0 and covered as quiet before any RX IRQ
 * is enabled. No hardware is configured for transfer and no boot entry is
 * created. Partial cleanup failures retain the manager for recover_close.
 */
int raspi4b_uart_manager_initialize(
  struct raspi4b_uart_manager_s *manager,
  const struct raspi4b_uart_manager_config_s *config);

/* Unregister all UART nodes first, then stop/detach RX, close GIC153 and close
 * every board/clock consumer. Any open/configured/faulted device rejects the
 * whole close before mutation. A later cleanup failure retains remaining state
 * for recover_close and never replays bytes.
 */
int raspi4b_uart_manager_close(struct raspi4b_uart_manager_s *manager);
int raspi4b_uart_manager_recover_close(
  struct raspi4b_uart_manager_s *manager);

/* Recover the shared lower stack without unlinking registered nodes. This is
 * safe when shared IRQ/board state failed while a stream file is still open:
 * every registered stream is marked FAULT, all RX/IRQ/boards/clock are safely
 * closed and reconstructed in original stopped state. Existing files must
 * then be closed to release their upper FAULT; no byte is replayed. */
int raspi4b_uart_manager_recover(
  struct raspi4b_uart_manager_s *manager);

int raspi4b_uart_manager_status(
  const struct raspi4b_uart_manager_s *manager,
  struct raspi4b_uart_manager_status_s *status);

#ifdef CONFIG_RASPI4B_UART_MANAGER
int raspi4b_uart_manager_initialize_board(
  struct raspi4b_uart_manager_s *manager, uint32_t maximum_uart_hz,
  uint32_t apb_minimum_hz, uint32_t apb_maximum_hz,
  int (*notify)(void *argument), void *notify_argument);
#endif
