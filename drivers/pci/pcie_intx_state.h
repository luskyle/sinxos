/****************************************************************************
 * drivers/pci/pcie_intx_state.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "pcie_capabilities.h"

#define PCIE_COMMAND_INTX_DISABLE (1u << 10)

struct pcie_intx_state_s
{
  struct pcie_intx_state_s *identity;
  pcie_cfg16_s read16;
  int (*write16)(void *context, unsigned int offset, uint16_t value);
  void *context;
  uint16_t original_command;
  uint16_t active_command;
  bool active;
};

/* Snapshot and validate a device with an INTx pin (INTA..INTD) and the
 * command value retained by the same capability discovery. Initialization
 * never writes. */
int pcie_intx_state_initialize(struct pcie_intx_state_s *state,
                               pcie_cfg16_s read16,
                               int (*write16)(void *context,
                                              unsigned int offset,
                                              uint16_t value),
                               void *context,
                               const struct pcie_capability_list_s *caps);

/* Verify that the device command still matches the initialization snapshot
 * and that it is safe to prepare a GIC route. No hardware write occurs. */
int pcie_intx_state_prepare(struct pcie_intx_state_s *state);

/* Clear only COMMAND.INTx Disable, verify the exact new command and remember
 * it for restore. Other command bits and all message capability registers
 * remain unchanged. Once the write is attempted, state stays active even on
 * a write or readback error so restore can reconcile and retry. */
int pcie_intx_state_enable(struct pcie_intx_state_s *state);

/* Write the exact captured command value and require an exact readback. If
 * hardware already contains the captured original value, restore completes
 * without a write. Drift to a third command is rejected; the state stays
 * active after any failed restore so the caller can retry it. */
int pcie_intx_state_restore(struct pcie_intx_state_s *state);
