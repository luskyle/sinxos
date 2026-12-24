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
  bool link_up;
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

int pcie_brcmstb_read_cfg32(const struct pcie_brcmstb_s *pcie,
                            unsigned int bus, unsigned int devfn,
                            unsigned int where, uint32_t *value);
int pcie_brcmstb_write_cfg32(const struct pcie_brcmstb_s *pcie,
                             unsigned int bus, unsigned int devfn,
                             unsigned int where, uint32_t value);

/* Read-only 16-bit view of one configuration-space address. This adapter
 * is suitable for the capability walker and never writes device state. */
int pcie_brcmstb_read_cfg16(const struct pcie_brcmstb_s *pcie,
                            unsigned int bus, unsigned int devfn,
                            unsigned int where, uint16_t *value);
