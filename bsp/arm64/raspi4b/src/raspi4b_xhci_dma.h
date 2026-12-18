/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_xhci_dma.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stddef.h"
#include "raspi4b_pcie.h"

/* Pure translation within one validated, non-wrapping DTB DMA window.
 * Does not map memory, grant ownership or submit it to the controller.
 * Output changes only on success.
 */
int raspi4b_xhci_dma_address(
  const struct raspi4b_pcie_resources_s *resources,
  const void *cpu, size_t size, uint64_t *bus);
