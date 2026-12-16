/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pcie.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

struct raspi4b_pcie_resources_s
{
  unsigned long long address;
  unsigned long long size;
  unsigned long long pci_address;
  unsigned long long cpu_address;
  unsigned long long window_size;
  unsigned long long dma_address;
  unsigned long long dma_cpu_address;
  unsigned long long dma_size;
  unsigned int irq[2];
  unsigned int irq_flags[2];
};

int raspi4b_pcie_resources(const void *fdt, unsigned int fdt_size,
                            struct raspi4b_pcie_resources_s *resources);
