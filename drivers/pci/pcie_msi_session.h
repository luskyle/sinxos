/****************************************************************************
 * drivers/pci/pcie_msi_session.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"

#include "bcm2711_pcie_msi_irq.h"
#include "pcie_brcmstb.h"

/* One explicit endpoint MSI session. Initialization validates the endpoint
 * capability and reserves a vector without changing hardware. Start masks
 * the controller, attaches/enables the GIC parent, arms one vector, and only
 * then enables the endpoint. Stop disables the endpoint before tearing down
 * the GIC/controller path. No retries or requests are replayed.
 */
struct pcie_msi_session_s
{
  struct pcie_msi_session_s *identity;
  struct pcie_brcmstb_msi_s binding;
  struct bcm2711_pcie_msi_irq_s irq;
  bcm2711_pcie_msi_handler_t handler;
  void *handler_context;
  unsigned int vector;
  uint32_t address;
  uint16_t data;
  int last_error;
  bool ready;
  bool active;
  bool fault;
};

int pcie_msi_session_initialize(
  struct pcie_msi_session_s *session,
  struct pcie_brcmstb_s *pcie,
  const struct bcm2711_pcie_msi_gic_ops_s *gic, void *gic_context,
  unsigned int gic_irq, unsigned int bus, unsigned int devfn,
  unsigned int capability_offset, unsigned int vector,
  bcm2711_pcie_msi_handler_t handler, void *handler_context);

int pcie_msi_session_start(struct pcie_msi_session_s *session);
int pcie_msi_session_stop(struct pcie_msi_session_s *session);
int pcie_msi_session_recover(struct pcie_msi_session_s *session);
int pcie_msi_session_close(struct pcie_msi_session_s *session);
