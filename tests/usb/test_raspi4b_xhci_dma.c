/****************************************************************************
 * tests/usb/test_raspi4b_xhci_dma.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include "bsp/arm64/raspi4b/src/raspi4b_xhci_dma.h"

int main(void)
{
  struct raspi4b_pcie_resources_s r =
    { .dma_cpu_address = 0x10000, .dma_address = 0x20000, .dma_size = 0x10000 };
  uint64_t bus = 0x1234;
  assert(raspi4b_xhci_dma_address(NULL, (void *)0x10000, 1, &bus) == -EINVAL);
  assert(raspi4b_xhci_dma_address(&r, NULL, 1, &bus) == -EINVAL);
  assert(raspi4b_xhci_dma_address(&r, (void *)0x10000, 1, NULL) == -EINVAL);
  assert(raspi4b_xhci_dma_address(&r, (void *)0x10000, 0, &bus) == -EINVAL);
  assert(bus == 0x1234);
  unsigned int cases = 4;
  for (uint64_t delta = 0; delta < r.dma_size; delta += 31u)
    {
      assert(raspi4b_xhci_dma_address(&r, (void *)(uintptr_t)(0x10000 + delta),
                                      r.dma_size - delta, &bus) == 0);
      assert(bus == 0x20000 + delta);
      uint64_t saved = bus;
      assert(raspi4b_xhci_dma_address(&r, (void *)(uintptr_t)(0x10000 + delta),
                                      r.dma_size - delta + 1, &bus) == -ERANGE);
      assert(bus == saved);
      cases += 2;
    }
  assert(raspi4b_xhci_dma_address(&r, (void *)0xffff, 1, &bus) == -ERANGE);
  assert(raspi4b_xhci_dma_address(&r, (void *)0x20000, 1, &bus) == -ERANGE);
  assert(raspi4b_xhci_dma_address(&r, (void *)UINTPTR_MAX, 2, &bus) == -EINVAL);
  r.dma_cpu_address = r.dma_address = UINT64_MAX - 15u;
  r.dma_size = 17;
  uint64_t saved = bus;
  assert(raspi4b_xhci_dma_address(&r, (void *)(uintptr_t)(UINT64_MAX - 15u), 1, &bus) == -EINVAL);
  r.dma_size = 16;
  assert(raspi4b_xhci_dma_address(&r, (void *)UINTPTR_MAX, 1, &bus) == 0 &&
         bus == UINT64_MAX);
  bus = saved;
  r.dma_cpu_address = 0x10000;
  r.dma_address = UINT64_MAX - 15u;
  r.dma_size = 17;
  assert(raspi4b_xhci_dma_address(&r, (void *)0x10000, 1, &bus) == -EINVAL);
  r.dma_address = 0xffff;
  assert(raspi4b_xhci_dma_address(&r, (void *)0x10000, 1, &bus) == -EINVAL);
  r.dma_address = r.dma_cpu_address;
  r.dma_size = 0;
  assert(raspi4b_xhci_dma_address(&r, (void *)0x10000, 1, &bus) == -EINVAL);
  assert(bus == saved);
  cases += 8;
  printf("Pi 4B xHCI DMA window passed: %u exact-boundary, zero, "
         "overflow and output-publication scenarios.\n", cases);
  return 0;
}
