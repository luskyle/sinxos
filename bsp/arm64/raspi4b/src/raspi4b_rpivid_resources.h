/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

#define RASPI4B_RPIVID_INTC_ADDRESS UINT32_C(0xfeb10000)
#define RASPI4B_RPIVID_HEVC_ADDRESS UINT32_C(0xfeb00000)
#define RASPI4B_RPIVID_INTC_SIZE    UINT32_C(0x00001000)
#define RASPI4B_RPIVID_HEVC_SIZE    UINT32_C(0x00010000)
#define RASPI4B_RPIVID_IRQ          130u
#define RASPI4B_RPIVID_CLOCK_ID     11u

struct raspi4b_rpivid_resources_s
{
  int node;
  uintptr_t intc_base;
  uintptr_t hevc_base;
  uint32_t intc_size;
  uint32_t hevc_size;
  unsigned int irq;
  unsigned int clock_id;
};

/* Read-only validation of the enabled
 * /soc/codec@7eb10000 rpivid decoder. The exact intc/hevc windows, GIC IRQ130
 * and firmware HEVC clock11 are required. No MMIO or firmware access. */
int raspi4b_rpivid_resources_discover(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_rpivid_resources_s *resources);
