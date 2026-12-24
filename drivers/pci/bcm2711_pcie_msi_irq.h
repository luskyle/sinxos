/****************************************************************************
 * drivers/pci/bcm2711_pcie_msi_irq.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/arch/irq.h"
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "pcie_brcmstb.h"

typedef int (*bcm2711_pcie_msi_handler_t)(void *context, unsigned int vector);

struct bcm2711_pcie_msi_gic_ops_s
{
  int (*attach)(void *context, unsigned int irq, xcpt_t handler,
                void *argument);
  int (*detach)(void *context, unsigned int irq, xcpt_t handler,
                void *argument);
  int (*enable)(void *context, unsigned int irq);
  int (*disable)(void *context, unsigned int irq);
};

struct bcm2711_pcie_msi_slot_s
{
  bcm2711_pcie_msi_handler_t handler;
  void *context;
  bool used;
  bool armed;
};

/* One GIC parent irq and all 32 BCM2711 controller MSI lines. attach occurs
 * only in start, after all vectors are masked. The ISR dispatches only
 * allocated slots; an unknown pending bit or a failed own-bit clear disables
 * the GIC parent, masks every vector and retains the session as FAULT.
 */
struct bcm2711_pcie_msi_irq_s
{
  struct bcm2711_pcie_msi_irq_s *identity;
  struct pcie_brcmstb_s *pcie;
  const struct bcm2711_pcie_msi_gic_ops_s *gic;
  void *gic_context;
  unsigned int irq;
  struct bcm2711_pcie_msi_slot_s slots[32];
  uint64_t dispatches;
  uint64_t handled;
  uint64_t errors;
  int last_error;
  bool ready;
  bool attached;
  bool active;
  bool fault;
};

int bcm2711_pcie_msi_irq_initialize(
  struct bcm2711_pcie_msi_irq_s *irq, struct pcie_brcmstb_s *pcie,
  unsigned int gic_irq, const struct bcm2711_pcie_msi_gic_ops_s *gic,
  void *gic_context);

/* Allocate a vector and handler while inactive. This only updates software;
 * it performs no MMIO/GIC operation. */
int bcm2711_pcie_msi_irq_allocate(struct bcm2711_pcie_msi_irq_s *irq,
                                  unsigned int vector,
                                  bcm2711_pcie_msi_handler_t handler,
                                  void *context);
int bcm2711_pcie_msi_irq_free(struct bcm2711_pcie_msi_irq_s *irq,
                              unsigned int vector);

/* Mask all vectors and verify no pending bits, attach and enable GIC only
 * after that proof. On any failure vectors remain masked; an uncertain
 * GIC detach/disable retains the registered handler until recover revalidates
 * it. */
int bcm2711_pcie_msi_irq_start(struct bcm2711_pcie_msi_irq_s *irq);
int bcm2711_pcie_msi_irq_arm(struct bcm2711_pcie_msi_irq_s *irq,
                             unsigned int vector);
int bcm2711_pcie_msi_irq_stop(struct bcm2711_pcie_msi_irq_s *irq);
int bcm2711_pcie_msi_irq_close(struct bcm2711_pcie_msi_irq_s *irq);
int bcm2711_pcie_msi_irq_recover(struct bcm2711_pcie_msi_irq_s *irq);
