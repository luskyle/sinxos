/****************************************************************************
 * drivers/net/bcmgenet/bcmgenet_mac.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"
#include "bcmgenet_address.h"

struct bcmgenet_mac_snapshot_s
{
  uint32_t first;
  uint32_t last;
};

/* The caller must exclusively own the controller and its mapped MMIO.
 * The controller must remain stopped throughout both operations. A failed
 * set leaves snapshot unchanged; -EUCLEAN means register restoration failed
 * and the current address is unknown.
 */

int bcmgenet_mac_set(uintptr_t base, const unsigned char address[6],
                      struct bcmgenet_mac_snapshot_s *snapshot);
int bcmgenet_mac_restore(uintptr_t base,
                          const struct bcmgenet_mac_snapshot_s *snapshot);

struct bcmgenet_mac_link_snapshot_s
{
  uint32_t command;
};

/* Configure only speed and duplex on a stopped, non-reset MAC. Other command
 * bits, including pause policy, remain unchanged. No RGMII or PHY setup is
 * performed. Gigabit half duplex is unsupported. Ownership and set/restore
 * error semantics are the same as for the address operations above.
 */

int bcmgenet_mac_link_set(uintptr_t base, unsigned int speed_mbps,
                           unsigned int full_duplex,
                           struct bcmgenet_mac_link_snapshot_s *snapshot);
int bcmgenet_mac_link_restore(
  uintptr_t base, const struct bcmgenet_mac_link_snapshot_s *snapshot);

struct bcmgenet_rgmii_snapshot_s
{
  uint32_t port;
  uint32_t oob;
};

/* GENET v5 external RGMII-RXID only, with the same ownership and stopped,
 * non-reset requirements as link_set. Does not initialize the PHY, assert
 * link-up or enable traffic. A failed set leaves snapshot unchanged;
 * -EUCLEAN means restoration failed. Restore requires a successful set's
 * snapshot, not arbitrary register values.
 */

int bcmgenet_rgmii_rxid_set(uintptr_t base,
                            struct bcmgenet_rgmii_snapshot_s *snapshot);
int bcmgenet_rgmii_restore(uintptr_t base,
                           const struct bcmgenet_rgmii_snapshot_s *snapshot);

struct bcmgenet_mac_loopback_snapshot_s
{
  uint32_t command;
};

/* Enable internal MAC loopback with TX/RX after the caller has configured
 * speed/duplex and while DMA is stopped. Original command must have TX/RX
 * and local loopback clear. The caller may start DMA after this succeeds
 * and must stop DMA before loopback_stop.
 */

int bcmgenet_mac_loopback_start(
  uintptr_t base, struct bcmgenet_mac_loopback_snapshot_s *snapshot);
int bcmgenet_mac_loopback_stop(
  uintptr_t base, const struct bcmgenet_mac_loopback_snapshot_s *snapshot);

struct bcmgenet_mac_traffic_snapshot_s
{
  uint32_t command;
};

/* Enable TX/RX on a stopped, non-reset MAC without local loopback. The
 * caller configures speed/duplex first and may start DMA after success.
 * Must stop DMA before traffic_stop restores the saved command.
 */

int bcmgenet_mac_traffic_start(
  uintptr_t base, struct bcmgenet_mac_traffic_snapshot_s *snapshot);
int bcmgenet_mac_traffic_stop(
  uintptr_t base, const struct bcmgenet_mac_traffic_snapshot_s *snapshot);
