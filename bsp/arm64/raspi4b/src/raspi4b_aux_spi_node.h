/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_spi_node.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/spi/spi_master.h"

#include "raspi4b_aux_spi_board.h"

#define RASPI4B_AUX_SPI_NODE_BUS 1u
#define RASPI4B_AUX_SPI_NODE_MAX_TRANSFERS 16u
#define RASPI4B_AUX_SPI_NODE_MAX_BYTES 65535u
#define RASPI4B_AUX_SPI_NODE_TIMEOUT_US 100000u

/* Disjoint from normal SPI IDs; AUX SPI1 CS0..31 use the distinct 0x100 tag. */
#define RASPI4B_AUX_SPI_NODE_DEVICE_ID(bus, cs) \
  SPIDEV_ID(SPIDEVTYPE_USER, 0x100u | (((unsigned int)(bus) & 0xffu) << 5) | \
                                ((unsigned int)(cs) & 0x1fu))

struct raspi4b_aux_spi_node_s
{
  struct spi_master_s master; /* Must remain first for the ops callback. */
  struct raspi4b_aux_spi_node_s *identity;
  struct raspi4b_aux_spi_board_s board;
  unsigned int bus;
  int last_error;
  bool ready;
  bool registered;
  bool fault;
};

/* Initialize explicit AUX SPI1 ownership and publish /dev/spi1. Latch masks,
 * continuous VPU bounds and select_timing are caller-owned safety contracts;
 * they are never inferred. The sequence adapter snapshots all TX before MMIO,
 * groups descriptors at deselect, preserves partial RX prefixes and never
 * retries or replays a failed group. No probe, scan or DTB change occurs. */
int raspi4b_aux_spi_node_initialize(
  struct raspi4b_aux_spi_node_s *node, unsigned int bus,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz,
  uint32_t cs_latch_known_mask, uint32_t cs_latch_value_mask,
  int (*select_timing)(void *context, unsigned int chip_select,
                       bool asserted),
  void *timing_context);

int raspi4b_aux_spi_node_close(struct raspi4b_aux_spi_node_s *node);
int raspi4b_aux_spi_node_recover_close(struct raspi4b_aux_spi_node_s *node);

int raspi4b_aux_spi_node_status(
  const struct raspi4b_aux_spi_node_s *node,
  struct raspi4b_aux_spi_board_status_s *status, bool *registered);
