/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

struct raspi4b_genet_resources_s
{
  unsigned long long address;
  unsigned long long size;
  unsigned long long mdio_address;
  unsigned long long mdio_size;
  unsigned int irq[2];
  unsigned int irq_flags[2];
  unsigned int phy_address;
};

struct raspi4b_genet_state_s
{
  unsigned int revision;
  unsigned int mac_command;
  unsigned int rx_dma_control;
  unsigned int tx_dma_control;
};

struct raspi4b_genet_link_s
{
  unsigned int speed_mbps;
  unsigned int full_duplex;
};

int raspi4b_genet_discover(const void *fdt, unsigned int fdt_size,
                           struct raspi4b_genet_resources_s *resources);

int raspi4b_genet_phy_read(const struct raspi4b_genet_resources_s *resources,
                           unsigned int reg, unsigned int *value);

/* Best-effort Clause 22 copper autonegotiation snapshot, not an atomic link
 * state. Forced modes, unsupported selectors and incomplete links are errors.
 * The output is changed only on success.
 */

int raspi4b_genet_negotiated_link(
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_link_s *link);

/* Diagnostic snapshot only: disabled enable bits do not prove DMA has
 * drained or that buffers can be reused. No synchronization is provided.
 */

int raspi4b_genet_read_state(const struct raspi4b_genet_resources_s *resources,
                             struct raspi4b_genet_state_s *state);

/* Translate one physical range through the Pi 4B direct-root /scb numeric
 * dma-ranges, without IOMMU or overlapping physical/device windows.
 * This does not validate RAM ownership, cache coherency or DMA reachability.
 * The output is changed only on success.
 */

int raspi4b_genet_dma_translate(const void *fdt, unsigned int fdt_size,
                                unsigned long long physical,
                                unsigned long long length,
                                unsigned long long *dma_address);
