/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_board.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_i2c_vpu_clock.h"

#define RASPI4B_I2C_BOARD_POLL_LIMIT 100000u
#define RASPI4B_I2C_BOARD_TIMEOUT_US 100000u
#define RASPI4B_I2C_BOARD_MUTEX_TIMEOUT_MS 100u

struct raspi4b_i2c_board_config_s
{
  const void *fdt;
  unsigned int fdt_size;
  unsigned int bus;
  struct bcm2711_cprman_s *cprman;
  uint32_t parent_minimum_hz;
  uint32_t parent_maximum_hz;
  unsigned int poll_limit;
  unsigned int timeout_us;
  unsigned int mutex_timeout_ms;
  bool muxed; /* Select /soc/i2c0mux instead of the direct BSC0 pin state. */
  unsigned int mux_channel; /* 0=i2c0, 1=i2c_csi_dsi; valid only if muxed. */
};

struct raspi4b_i2c_board_status_s
{
  uint32_t parent_minimum_hz;
  uint32_t parent_maximum_hz;
  uint32_t observed_hz;
  unsigned int bus;
  int last_error;
  bool open;
  bool ready;
  bool acquired;
  bool muxed;
  bool fault;
};

struct raspi4b_i2c_board_s
{
  struct raspi4b_i2c_board_s *identity;
  struct raspi4b_i2c_bus_s bus;
  struct raspi4b_i2c_vpu_clock_s clock;
  struct raspi4b_i2c_resources_s resources;
  unsigned int bus_number;
  int last_error;
  bool ready;
  bool fault;
};

/* Compose one validated Pi 4B BSC bus with the global writable board pinctrl,
 * exact original pins, direct MMIO/timer/IRQ-transition callbacks and a
 * read-only CPRMAN VPU clock20 range check.  The caller-supplied minimum and
 * maximum must be a proven continuous parent-clock contract for the entire
 * session and failure recovery; the adapter only verifies observations at
 * acquire/release and never writes VPU/PLL state.  Initialization snapshots
 * the stopped BSC and pin states and does not transfer or register a node.
 * Unlike a no-argument boot probe, the contract must be supplied explicitly.
 * A retained bus after failed cleanup keeps the board object for recovery.
 */
int raspi4b_i2c_board_initialize(
  struct raspi4b_i2c_board_s *board,
  const struct raspi4b_i2c_board_config_s *config);

/* Close only a healthy session.  Bus/pin/platform cleanup failures retain the
 * board object and require explicit recover_close after cause repair.
 */
int raspi4b_i2c_board_close(struct raspi4b_i2c_board_s *board);
int raspi4b_i2c_board_recover_close(struct raspi4b_i2c_board_s *board);

/* Software snapshot only; performs no hardware access. */
int raspi4b_i2c_board_status(
  const struct raspi4b_i2c_board_s *board,
  struct raspi4b_i2c_board_status_s *status);

#ifdef CONFIG_RASPI4B_I2C_BOARD
/* Use the current runtime FDT and already initialized global CPRMAN provider
 * with conservative bounded polling/timeout defaults.  The caller still owns
 * the continuous VPU range guarantee and device-specific wiring approval.
 */
int raspi4b_i2c_board_initialize_board(
  struct raspi4b_i2c_board_s *board, unsigned int bus,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz);
/* Explicit i2c0mux channel; bus is physical BSC0 and channel selects the
 * validated i2c0 (0) or i2c_csi_dsi (1) pinctrl state. */
int raspi4b_i2c_board_initialize_mux(
  struct raspi4b_i2c_board_s *board, unsigned int channel,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz);
#endif
