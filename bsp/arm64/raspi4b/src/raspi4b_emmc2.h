/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_emmc2.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

struct raspi4b_emmc2_info_s
{
  uint32_t present_state;
  uint32_t capabilities;
  unsigned int irq;
  unsigned int irq_flags;
};

int raspi4b_emmc2_probe(struct raspi4b_emmc2_info_s *info);
int raspi4b_emmc2_dma_translate(const void *fdt, unsigned int fdt_size,
                                uintptr_t physical, size_t length,
                                uint32_t *dma_address);
