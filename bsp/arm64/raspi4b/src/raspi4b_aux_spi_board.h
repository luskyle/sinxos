/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_spi_board.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/clock/bcm2835_aux_gate.h"
#include "raspi4b_aux_spi_bus.h"

#define RASPI4B_AUX_SPI_BOARD_POLL_LIMIT 100000u

struct raspi4b_aux_spi_board_config_s
{
  const void *fdt;
  unsigned int fdt_size;
  unsigned int bus; /* Pi 4B resource parser admits AUX SPI1 (1). */
  struct bcm2711_cprman_s *cprman;
  uint32_t parent_minimum_hz;
  uint32_t parent_maximum_hz;
  unsigned int poll_limit;
  /* Explicit owner assertions for hidden CS output latches.  A read cannot
   * recover them from an input level; known_mask must equal the resource CS
   * mask and value_mask must not contain bits outside it.
   */
  uint32_t cs_latch_known_mask;
  uint32_t cs_latch_value_mask;
  /* Required peripheral-specific setup/hold/inactive timing callback.  The
   * board invokes it after the pinctrl-verified active-low CS level changes;
   * it must not infer timing constants from a device-tree frequency hint.
   */
  int (*select_timing)(void *context, unsigned int chip_select,
                       bool asserted);
  void *timing_context;
};

struct raspi4b_aux_spi_board_status_s
{
  uint32_t parent_minimum_hz;
  uint32_t parent_maximum_hz;
  uint32_t observed_hz;
  unsigned int bus;
  int last_error;
  bool open;
  bool ready;
  bool acquired;
  bool gate_enabled;
  bool parent_is_ceiling;
  bool fault;
};

struct raspi4b_aux_spi_board_s
{
  struct raspi4b_aux_spi_board_s *identity;
  struct raspi4b_aux_spi_bus_s bus;
  struct bcm2835_aux_gate_controller_s gate_controller;
  struct bcm2835_aux_gate_s gate;
  struct raspi4b_aux_spi_resources_s resources;
  struct bcm2711_cprman_s *cprman;
  uint32_t parent_minimum_hz;
  uint32_t parent_maximum_hz;
  uint32_t observed_hz;
  uint32_t cs_latch_known_mask;
  uint32_t cs_latch_value_mask;
  int (*select_timing)(void *context, unsigned int chip_select,
                       bool asserted);
  void *timing_context;
  unsigned int bus_number;
  unsigned int poll_limit;
  int last_error;
  bool ready;
  bool vpu_acquired;
  bool vpu_fault;
  bool fault;
};

/* Compose validated AUX SPI1 resources with the real shared AUX gate bit1,
 * read-only CPRMAN VPU range checks, global writable board pinctrl, exact
 * signal/CS original states and direct AUX/SPI MMIO/timer callbacks.  The
 * caller must supply continuous VPU bounds, the original hidden CS latch
 * assertions and the peripheral timing callback; no timing or latch value is
 * invented here.  Equal VPU bounds use fixed mode, wider bounds use explicit
 * ceiling mode.  Initialization does not transfer, probe, register or enable
 * disabled DTB nodes; failed cleanup retains the board for recover_close.
 */
int raspi4b_aux_spi_board_initialize(
  struct raspi4b_aux_spi_board_s *board,
  const struct raspi4b_aux_spi_board_config_s *config);
int raspi4b_aux_spi_board_close(struct raspi4b_aux_spi_board_s *board);
int raspi4b_aux_spi_board_recover_close(
  struct raspi4b_aux_spi_board_s *board);
int raspi4b_aux_spi_board_status(
  const struct raspi4b_aux_spi_board_s *board,
  struct raspi4b_aux_spi_board_status_s *status);

#ifdef CONFIG_RASPI4B_AUX_SPI_BOARD
/* Use the current FDT, initialized global CPRMAN and conservative polling.
 * The explicit hidden-latch masks, VPU range and timing callback still remain
 * caller-owned preconditions; this helper never boots or probes a device.
 */
int raspi4b_aux_spi_board_initialize_board(
  struct raspi4b_aux_spi_board_s *board,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz,
  uint32_t cs_latch_known_mask, uint32_t cs_latch_value_mask,
  int (*select_timing)(void *context, unsigned int chip_select,
                       bool asserted),
  void *timing_context);
#endif
