/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_node.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_i2c_board.h"

struct raspi4b_i2c_node_s
{
  struct raspi4b_i2c_node_s *identity;
  struct raspi4b_i2c_board_s board;
  unsigned int bus;
  unsigned int mux_channel;
  int last_error;
  bool ready;
  bool registered;
  bool muxed;
  bool fault;
};

/* Compose one FDT-enabled BSC board with /dev/i2cN. The VPU parent range is
 * an explicit caller contract; no transfer, reset or scan is performed.
 * Registration failure closes the board, with retained cleanup reported as
 * -EUCLEAN and recoverable through recover_close. */
int raspi4b_i2c_node_initialize(
  struct raspi4b_i2c_node_s *node, unsigned int bus,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz);
/* Explicit /soc/i2c0mux route; channel0 selects i2c0 (GPIO0/1), channel1
 * selects i2c_csi_dsi (GPIO44/45). Physical bus remains BSC0 (/dev/i2c0).
 * The channel is configuration, not inferred from aliases or pin state. */
int raspi4b_i2c_node_initialize_mux(
  struct raspi4b_i2c_node_s *node, unsigned int channel,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz);

/* Remove /dev/i2cN before closing the board. An open handle retains both;
 * board cleanup failure retains the board for explicit recovery close. */
int raspi4b_i2c_node_close(struct raspi4b_i2c_node_s *node);
int raspi4b_i2c_node_recover_close(struct raspi4b_i2c_node_s *node);

int raspi4b_i2c_node_status(
  const struct raspi4b_i2c_node_s *node,
  struct raspi4b_i2c_board_status_s *status, bool *registered);
