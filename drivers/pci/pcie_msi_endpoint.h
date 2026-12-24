/****************************************************************************
 * drivers/pci/pcie_msi_endpoint.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct pcie_msi_endpoint_io_s
{
  int (*read32)(void *context, unsigned int offset, uint32_t *value);
  int (*write32)(void *context, unsigned int offset, uint32_t value);
  int (*write16)(void *context, unsigned int offset, uint16_t value);
  void (*barrier)(void *context);
  void *context;
};

struct pcie_msi_endpoint_s
{
  struct pcie_msi_endpoint_s *identity;
  struct pcie_msi_endpoint_io_s io;
  unsigned int offset;
  uint32_t original[3];
  uint32_t active[3];
  bool ready;
  bool owned;
  bool enabled;
  bool fault;
  int last_error;
};

/* Validate and snapshot an MSI capability without writing configuration
 * space. offset is the DWORD-aligned MSI capability offset. */
int pcie_msi_endpoint_initialize(struct pcie_msi_endpoint_s *endpoint,
                                 unsigned int offset,
                                 const struct pcie_msi_endpoint_io_s *io);

/* Revalidate the snapshot, disable MSI, program one vector while disabled,
 * verify all three DWORDs, then set Enable with Multiple Message Enable=0.
 * address must be DWORD-aligned and fit in 32 bits; data is 16 bits.
 *
 * A failed programming attempt is rolled back to the original address,
 * data, header and queue fields with Enable clear and verified. If that
 * safety rollback cannot be verified, the object remains faulted and all
 * resources are retained. An originally enabled capability is never
 * re-enabled by rollback or close.
 */
int pcie_msi_endpoint_start(struct pcie_msi_endpoint_s *endpoint,
                            uint32_t address, uint16_t data);

/* Disable and verify the endpoint. It retains the programmed address/data
 * and the object so close can restore the snapshot while disabled. */
int pcie_msi_endpoint_stop(struct pcie_msi_endpoint_s *endpoint);

/* Restore the original header, address, data and queue fields while leaving
 * Enable clear, verify the result, and release the object. Stop first. */
int pcie_msi_endpoint_close(struct pcie_msi_endpoint_s *endpoint);
