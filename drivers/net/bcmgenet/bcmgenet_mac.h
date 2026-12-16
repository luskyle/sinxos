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
