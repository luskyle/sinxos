/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

struct mii_phy_config_s;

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
  unsigned int rx_dma_status;
  unsigned int tx_dma_status;
};

struct raspi4b_genet_link_s
{
  unsigned int speed_mbps;
  unsigned int full_duplex;
};

struct raspi4b_genet_net_result_s
{
  unsigned int sent;
  unsigned int matched;
  unsigned int bytes;
  unsigned int cycles;
  unsigned int tx_packets;
  unsigned int rx_packets;
  unsigned int irq_rx;
  unsigned int irq_tx;
  unsigned int dropped;
  unsigned int requeues;
  unsigned int stopped;
  unsigned int stage;
  int fault;
  unsigned int ip_received;
  unsigned int ip_dropped;
  unsigned int ip_checksums;
  unsigned int udp_received;
  unsigned int udp_dropped;
  unsigned int udp_checksums;
  unsigned int hw_packets;
  unsigned int hw_fcs;
  unsigned int hw_fragments;
  unsigned int hw_good;
  unsigned int hw_irq;
  unsigned int speed;
  unsigned int restored_speed;
};

int raspi4b_genet_net_selftest(
  const void *fdt, unsigned int fdt_size,
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_net_result_s *result);

struct raspi4b_genet_phy_init_result_s
{
  unsigned int original_control;
  unsigned int original_advertise;
  unsigned int original_gig_control;
  unsigned int speed_mbps;
  unsigned int full_duplex;
};

struct raspi4b_genet_loopback_result_s
{
  unsigned int tx_length;
  unsigned int rx_length;
  unsigned int speed_mbps;
  unsigned int full_duplex;
};

struct raspi4b_genet_physical_result_s
{
  unsigned int tx_length;
  unsigned int rx_length;
  unsigned int rx_frames;
  unsigned int speed_mbps;
  unsigned int full_duplex;
  unsigned int matched;
  unsigned int tx_frames;
  unsigned int tx_wraps;
  unsigned int rx_wraps;
  unsigned int dma_stopped;
  unsigned int irq_rx;
  unsigned int irq_tx;
  unsigned int irq_errors;
  unsigned int dma_debug[8];
  unsigned int stage;
  unsigned char peer_mac[6];
};

int raspi4b_genet_discover(const void *fdt, unsigned int fdt_size,
                           struct raspi4b_genet_resources_s *resources);

/* Prefer mac-address; use local-mac-address only when the former is absent.
 * Reject invalid addresses and leave the output unchanged on error.
 */

int raspi4b_genet_mac_address(const void *fdt, unsigned int fdt_size,
                              unsigned char address[6]);

int raspi4b_genet_phy_read(const struct raspi4b_genet_resources_s *resources,
                           unsigned int reg, unsigned int *value);
int raspi4b_genet_phy_id(const struct raspi4b_genet_resources_s *resources,
                         unsigned long *id);
int raspi4b_genet_phy_write(const struct raspi4b_genet_resources_s *resources,
                            unsigned int reg, unsigned int value);
int raspi4b_genet_restart_autoneg(
  const struct raspi4b_genet_resources_s *resources);

/* Best-effort Clause 22 copper autonegotiation snapshot, not an atomic link
 * state. Forced modes, unsupported selectors and incomplete links are errors.
 * The output is changed only on success.
 */

int raspi4b_genet_negotiated_link(
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_link_s *link);

int raspi4b_genet_phy_initialize(
  const struct raspi4b_genet_resources_s *resources,
  struct mii_phy_config_s *snapshot);
int raspi4b_genet_limit_speed(
  const struct raspi4b_genet_resources_s *resources, unsigned int max_speed,
  struct mii_phy_config_s *snapshot);
int raspi4b_genet_phy_restore(
  const struct raspi4b_genet_resources_s *resources,
  const struct mii_phy_config_s *snapshot);
int raspi4b_genet_wait_link(
  const struct raspi4b_genet_resources_s *resources,
  unsigned int timeout_ms, struct raspi4b_genet_link_s *link);

int raspi4b_genet_loopback_selftest(
  const void *fdt, unsigned int fdt_size,
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_loopback_result_s *result);
int raspi4b_genet_physical_selftest(
  const void *fdt, unsigned int fdt_size,
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_physical_result_s *result);

/* Diagnostic snapshot only: control and status values are not atomic and
 * do not prove DMA has drained or that buffers can be reused.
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
