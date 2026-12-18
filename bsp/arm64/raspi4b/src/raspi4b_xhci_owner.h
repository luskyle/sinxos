/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_xhci_owner.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/storage/scsi_block.h"

/* One resident task-context owner for the private BSP controller and all its
 * Hub/class/recovery/stop calls. Same callbacks for future block clients.
 * Nonrecursive, bounded acquisition; no destroy/reset after uncertainty.
 * Caller must not hold this owner when entering a public BSP diagnostic.
 */
const struct scsi_block_owner_s *raspi4b_xhci_owner(void);
bool raspi4b_xhci_owner_held(void);
int raspi4b_xhci_owner_error(void);
