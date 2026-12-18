/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "raspi4b_xhci_dma.h"

int raspi4b_xhci_dma_address(
  const struct raspi4b_pcie_resources_s *resources,
  const void *cpu, size_t size, uint64_t *bus)
{
  uint64_t address = (uint64_t)(uintptr_t)cpu;
  uint64_t offset;
  uint64_t delta;

  if (resources == NULL || cpu == NULL || bus == NULL || size == 0 ||
      resources->dma_address < resources->dma_cpu_address ||
      resources->dma_size == 0 ||
      resources->dma_size - 1u > UINT64_MAX - resources->dma_cpu_address ||
      resources->dma_size - 1u > UINT64_MAX - resources->dma_address ||
      size - 1u > UINTPTR_MAX - (uintptr_t)cpu)
    {
      return -EINVAL;
    }
  if (address < resources->dma_cpu_address)
    {
      return -ERANGE;
    }
  delta = address - resources->dma_cpu_address;
  if (delta >= resources->dma_size || size > resources->dma_size - delta)
    {
      return -ERANGE;
    }
  offset = resources->dma_address - resources->dma_cpu_address;
  *bus = address + offset;
  return 0;
}
