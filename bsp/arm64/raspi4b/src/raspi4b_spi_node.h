/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_node.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/spi/spi_master.h"

#include "raspi4b_spi_board.h"

/* Stable OS device IDs for an enabled native chip select on a normal Pi 4B
 * SPI bus. Only buses 0/3/4/5/6 and CS0/CS1 are accepted by the node. */
#define RASPI4B_SPI_NODE_DEVICE_ID(bus, cs) \
  SPIDEV_ID(SPIDEVTYPE_USER, (((unsigned int)(bus) & 0x1fu) << 1) | \
                                ((unsigned int)(cs) & 1u))

struct raspi4b_spi_node_s
{
  struct spi_master_s master; /* Must remain first for the ops callback. */
  struct raspi4b_spi_node_s *identity;
  struct raspi4b_spi_board_s board;
  unsigned int bus;
  int last_error;
  bool ready;
  bool registered;
  bool fault;
};

/* Compose one FDT-enabled normal SPI bus with /dev/spiN. The caller supplies
 * an explicit continuous VPU range; device IDs are fixed by the macro above
 * for each enabled native CS. No transfer, reset, probe or scan occurs.
 * Registration failure closes the board; retained cleanup is recoverable. */
int raspi4b_spi_node_initialize(
  struct raspi4b_spi_node_s *node, unsigned int bus,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz);

/* Remove /dev/spiN before closing the board. An open handle retains both;
 * board cleanup failure retains the board for explicit recovery close. */
int raspi4b_spi_node_close(struct raspi4b_spi_node_s *node);
int raspi4b_spi_node_recover_close(struct raspi4b_spi_node_s *node);

int raspi4b_spi_node_status(
  const struct raspi4b_spi_node_s *node,
  struct raspi4b_spi_board_status_s *status, bool *registered);
