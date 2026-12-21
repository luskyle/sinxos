/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_board.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_spi_vpu_clock.h"

#define RASPI4B_SPI_BOARD_POLL_LIMIT 100000u
#define RASPI4B_SPI_BOARD_TIMEOUT_US 100000u
#define RASPI4B_SPI_BOARD_MUTEX_TIMEOUT_MS 100u

struct raspi4b_spi_board_config_s
{
  const void *fdt;
  unsigned int fdt_size;
  unsigned int bus;
  struct bcm2711_cprman_s *cprman;
  uint32_t parent_minimum_hz;
  uint32_t parent_maximum_hz;
  uint32_t device_id[2]; /* Explicit IDs for enabled native CS0/CS1. */
  unsigned int poll_limit;
  unsigned int timeout_us;
  unsigned int mutex_timeout_ms;
};

struct raspi4b_spi_board_status_s
{
  uint32_t parent_minimum_hz;
  uint32_t parent_maximum_hz;
  uint32_t observed_hz;
  unsigned int bus;
  int last_error;
  bool open;
  bool ready;
  bool acquired;
  bool parent_is_ceiling;
  bool fault;
};

struct raspi4b_spi_board_s
{
  struct raspi4b_spi_board_s *identity;
  struct raspi4b_spi_bus_s bus;
  struct raspi4b_spi_vpu_clock_s clock;
  struct raspi4b_spi_resources_s resources;
  unsigned int bus_number;
  int last_error;
  bool ready;
  bool fault;
};

/* Compose one enabled normal SPI resource with the global writable board
 * pinctrl, exact original signal pins, direct MMIO/ARM generic timer callbacks
 * and read-only CPRMAN VPU clock20 range admission.  Caller supplies the
 * explicit continuous range and OS device IDs for the enabled native CS lines.
 * Equal bounds use the fixed-parent bus; a wider range uses its explicit
 * ceiling entry.  The adapter never writes VPU/PLL state or proves continuity.
 * Initialization performs no transaction, registration, DTB enable or probe;
 * retained cleanup failure keeps the board object for recover_close.
 */
int raspi4b_spi_board_initialize(
  struct raspi4b_spi_board_s *board,
  const struct raspi4b_spi_board_config_s *config);
int raspi4b_spi_board_close(struct raspi4b_spi_board_s *board);
int raspi4b_spi_board_recover_close(struct raspi4b_spi_board_s *board);
int raspi4b_spi_board_status(
  const struct raspi4b_spi_board_s *board,
  struct raspi4b_spi_board_status_s *status);

#ifdef CONFIG_RASPI4B_SPI_BOARD
/* Use the current runtime FDT and initialized global CPRMAN with conservative
 * poll/timeout defaults.  device_ids point to exactly two caller-owned IDs.
 * The continuous VPU range and wiring/electrical approval remain caller-owned.
 */
int raspi4b_spi_board_initialize_board(
  struct raspi4b_spi_board_s *board, unsigned int bus,
  const uint32_t device_ids[2], uint32_t parent_minimum_hz,
  uint32_t parent_maximum_hz);
#endif
