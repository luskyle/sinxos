/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pcie_msi.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "drivers/pci/pcie_msi_session.h"

struct raspi4b_pcie_msi_board_s
{
  struct raspi4b_pcie_msi_board_s *identity;
  struct pcie_msi_session_s session;
  struct bcm2711_pcie_msi_gic_ops_s gic;
  unsigned int gic_irq;
  unsigned int gic_attached;
  unsigned int gic_enabled;
  bool ready;
  bool active;
  bool fault;
  int last_error;
};

/* Construct one explicit Pi 4B PCIe MSI session. The caller supplies an
 * already initialized BCM2711 PCIe object and must retain it and the DTB for
 * the lifetime of this object. Initialization only validates resources; it
 * performs no MMIO or IRQ operation and does not allocate the GIC route.
 */
int raspi4b_pcie_msi_board_initialize(
  struct raspi4b_pcie_msi_board_s *board,
  struct pcie_brcmstb_s *pcie,
  const void *fdt, unsigned int fdt_size,
  unsigned int bus, unsigned int devfn,
  unsigned int capability_offset, unsigned int vector,
  bcm2711_pcie_msi_handler_t handler, void *handler_context);
int raspi4b_pcie_msi_board_start(struct raspi4b_pcie_msi_board_s *board);
int raspi4b_pcie_msi_board_stop(struct raspi4b_pcie_msi_board_s *board);
int raspi4b_pcie_msi_board_recover(struct raspi4b_pcie_msi_board_s *board);
int raspi4b_pcie_msi_board_close(struct raspi4b_pcie_msi_board_s *board);
