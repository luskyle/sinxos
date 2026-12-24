/****************************************************************************
 * drivers/pci/pcie_brcmstb.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "pcie_capabilities.h"
#include "pcie_msi_endpoint.h"

struct pcie_brcmstb_io_s
{
  uint32_t (*read32)(void *arg, uintptr_t address);
  void (*write32)(void *arg, uintptr_t address, uint32_t value);
  void (*delay_us)(void *arg, unsigned int microseconds);
  void *arg;
};

struct pcie_brcmstb_s
{
  uintptr_t base;
  size_t size;
  struct pcie_brcmstb_io_s io;

  uint64_t outbound_cpu;
  uint64_t outbound_pci;
  uint64_t outbound_size;
  uint64_t inbound_pci;
  uint64_t inbound_cpu;
  uint64_t inbound_size;

  uint32_t revision;
  uint32_t status;
  uint32_t misc_ctrl;
  uint32_t sw_init;
  uint32_t hard_debug;
  uint32_t msi_target_lo;
  uint32_t msi_target_hi;
  uint32_t msi_data;
  bool msi_ready;
  bool msi_receiver_enabled;
  bool link_up;
};

/* Caller-owned persistent binding for one MSI capability. The context is
 * embedded in this object, so every callback remains valid for its life. */
struct pcie_brcmstb_msi_s
{
  struct pcie_brcmstb_msi_s *identity;
  const struct pcie_brcmstb_s *pcie;
  unsigned int bus;
  unsigned int devfn;
  struct pcie_msi_endpoint_s endpoint;
};

int pcie_brcmstb_initialize(struct pcie_brcmstb_s *pcie,
                            uintptr_t base, size_t size,
                            const struct pcie_brcmstb_io_s *io,
                            uint64_t outbound_cpu, uint64_t outbound_pci,
                            uint64_t outbound_size,
                            uint64_t inbound_cpu, uint64_t inbound_pci,
                            uint64_t inbound_size);

bool pcie_brcmstb_link_up(const struct pcie_brcmstb_s *pcie);
int pcie_brcmstb_enable_ssc(const struct pcie_brcmstb_s *pcie);
int pcie_brcmstb_configure_bridge(const struct pcie_brcmstb_s *pcie,
                                  unsigned int secondary,
                                  unsigned int subordinate);
uint32_t pcie_brcmstb_read32(const struct pcie_brcmstb_s *pcie,
                             uintptr_t offset);
int pcie_brcmstb_write32(const struct pcie_brcmstb_s *pcie,
                         uintptr_t offset, uint32_t value);

/* Initialize the BCM2711 revision-3 internal MSI receiver. The target
 * address is selected from the aligned inbound window exactly as in the
 * controller contract. This configures only the receiver; allocation,
 * endpoint capability-programming and GIC dispatch remain separate. On
 * any readback mismatch or failure, all vectors stay masked and the
 * receiver is disabled. Success means receiver-enabled and all vectors
 * masked.
 */
int pcie_brcmstb_msi_initialize(struct pcie_brcmstb_s *pcie);
int pcie_brcmstb_msi_mask(struct pcie_brcmstb_s *pcie,
                          uint32_t vector_mask, uint32_t *observed);

int pcie_brcmstb_read_cfg32(const struct pcie_brcmstb_s *pcie,
                            unsigned int bus, unsigned int devfn,
                            unsigned int where, uint32_t *value);
int pcie_brcmstb_write_cfg32(const struct pcie_brcmstb_s *pcie,
                             unsigned int bus, unsigned int devfn,
                             unsigned int where, uint32_t value);
int pcie_brcmstb_write_cfg16(const struct pcie_brcmstb_s *pcie,
                             unsigned int bus, unsigned int devfn,
                             unsigned int where, uint16_t value);

/* Read-only 16-bit view of one configuration-space address. This adapter
 * is suitable for the capability walker and never writes device state. */
int pcie_brcmstb_read_cfg16(const struct pcie_brcmstb_s *pcie,
                            unsigned int bus, unsigned int devfn,
                            unsigned int where, uint16_t *value);

/* Bind one MSI capability to the initialized controller receiver and the
 * supplied exact configuration-space address. Construction only snapshots
 * and validates; the endpoint object owns all later writes. */
int pcie_brcmstb_msi_endpoint_initialize(
  struct pcie_brcmstb_msi_s *msi,
  const struct pcie_brcmstb_s *pcie,
  unsigned int bus, unsigned int devfn, unsigned int offset);
