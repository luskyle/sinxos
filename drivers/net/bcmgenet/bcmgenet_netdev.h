/****************************************************************************
 * drivers/net/bcmgenet/bcmgenet_netdev.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

struct net_driver_s;

struct bcmgenet_netdev_config_s
{
  uintptr_t base;
  unsigned int irq;
  unsigned char mac[6];
  uintptr_t rx_buffer;
  uint64_t rx_dma;
  uintptr_t tx_buffer;
  uint64_t tx_dma;
  int (*link)(void *arg, unsigned int *speed, unsigned int *full);
  void *arg;
};

struct bcmgenet_netdev_stats_s
{
  unsigned int tx_packets;
  unsigned int rx_packets;
  unsigned int dropped;
  unsigned int irq_rx;
  unsigned int irq_tx;
  unsigned int rx_requeues;
  int fault;
};

/* Single v5 external-GPHY/RGMII-RXID interface. The BSP supplies validated,
 * exclusively owned, permanently resident DMA buffers (256*2048 RX, 2048 TX)
 * and a link-state callback. Buffers must outlive the registered interface.
 */

int bcmgenet_netdev_register(const struct bcmgenet_netdev_config_s *config,
                              struct net_driver_s **device);
int bcmgenet_netdev_statistics(struct bcmgenet_netdev_stats_s *stats);
