/****************************************************************************
 * drivers/pci/pcie_capabilities.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define PCIE_CAPABILITY_NONE 0xffu
#define PCIE_CAPABILITY_MAX 48u

struct pcie_capability_list_s
{
  unsigned int count;
  unsigned int capabilities_offset;
  bool msi;
  bool msix;
  bool pci_express;
  bool power_management;
  bool slot_id;
  uint16_t vendor;
  uint16_t device;
  uint16_t command;
  uint16_t status;
  uint8_t interrupt_line;
  uint8_t interrupt_pin;
  uint8_t types[PCIE_CAPABILITY_MAX];
  uint8_t offsets[PCIE_CAPABILITY_MAX];
};

struct pcie_msi_info_s
{
  unsigned int offset;
  uint16_t control;
  uint64_t address;
  uint16_t data;
  uint32_t mask_bits;
  uint32_t pending_bits;
  uint8_t multiple_message_enable;
  uint8_t multiple_message_capable;
  bool enabled;
  bool address64;
  bool per_vector_mask;
};

struct pcie_msix_info_s
{
  unsigned int offset;
  uint16_t control;
  uint16_t table_size;
  uint32_t table_bir_value;
  uint32_t pba_bir_value;
  bool enabled;
  bool masked;
};

typedef int (*pcie_cfg16_s)(void *context, unsigned int offset,
                            uint16_t *value);

/* Read-only PCI/PCIe capability-list discovery. The callback must provide
 * the first 256 bytes of configuration space. It reads and snapshots command
 * but never modifies command, BAR, MSI/MSI-X enable or interrupt state.
 * Malformed, cyclic, unaligned and overlong chains are rejected.
 */
int pcie_capability_enumerate(pcie_cfg16_s read16, void *context,
                              struct pcie_capability_list_s *result);

/* Inspect an already enumerated MSI capability without changing it. The
 * caller supplies the capability type/offset from the list. */
int pcie_capability_read_msi(pcie_cfg16_s read16, void *context,
                             const struct pcie_capability_list_s *list,
                             struct pcie_msi_info_s *info);

/* Inspect an already enumerated MSI-X capability without changing it. */
int pcie_capability_read_msix(pcie_cfg16_s read16, void *context,
                              const struct pcie_capability_list_s *list,
                              struct pcie_msix_info_s *info);
