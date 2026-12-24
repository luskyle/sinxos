/****************************************************************************
 * drivers/pci/pcie_intx_session.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/arch/irq.h"
#include "sinxos/stdbool.h"

#include "pcie_capabilities.h"
#include "pcie_intx_state.h"

/* Caller-supplied route for one explicit INTx source. No PCIe bridge,
 * controller or device-tree mapping is assumed by this layer. */
struct pcie_intx_gic_ops_s
{
  int (*attach)(void *context, unsigned int irq, xcpt_t handler,
                void *argument);
  int (*detach)(void *context, unsigned int irq, xcpt_t handler,
                void *argument);
  int (*enable)(void *context, unsigned int irq);
  int (*disable)(void *context, unsigned int irq);
};

/* One explicitly routed PCI INTx session. Initialization snapshots only.
 * Start attaches and enables the supplied GIC route before clearing the
 * device's COMMAND.INTx Disable bit. Stop reverses that order. No retries or
 * reconfiguration are hidden; failures retain enough state for recover. */
struct pcie_intx_session_s
{
  struct pcie_intx_session_s *identity;
  struct pcie_intx_state_s state;
  const struct pcie_intx_gic_ops_s *gic;
  void *gic_context;
  unsigned int irq;
  xcpt_t handler;
  void *handler_argument;
  int last_error;
  bool ready;
  bool attached;
  bool gic_enabled;
  bool active;
  bool fault;
};

int pcie_intx_session_initialize(
  struct pcie_intx_session_s *session, pcie_cfg16_s read16,
  int (*write16)(void *context, unsigned int offset, uint16_t value),
  void *context, const struct pcie_capability_list_s *capabilities,
  const struct pcie_intx_gic_ops_s *gic, void *gic_context,
  unsigned int irq, xcpt_t handler, void *handler_argument);

int pcie_intx_session_start(struct pcie_intx_session_s *session);
int pcie_intx_session_stop(struct pcie_intx_session_s *session);
int pcie_intx_session_recover(struct pcie_intx_session_s *session);
int pcie_intx_session_close(struct pcie_intx_session_s *session);
