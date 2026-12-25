/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dma.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

struct raspi4b_dma_resources_s
{
  uintptr_t controller_base;
  size_t controller_size;
  uint32_t channel_mask;
  uintptr_t second_base;
  size_t second_size;
  uint32_t second_mask;
  unsigned int irq[15];
  bool second_valid;
};

struct raspi4b_dma_test_result_s
{
  unsigned int channel;
  bool lite;
  unsigned int copies;
  uint32_t bytes;
  uint32_t source_dma;
  uint32_t destination_dma;
  uint32_t last_cs;
  uint32_t last_addr;
  uint32_t last_debug;
  uint32_t mismatch_index;
  unsigned int mismatch_actual;
  unsigned int mismatch_expected;
  uint32_t control_dma;
  uint32_t cb_info;
  uint32_t cb_source;
  uint32_t cb_destination;
  uint32_t cb_length;
  unsigned int chain_blocks;
  unsigned int chain_bytes;
  uint32_t chain_next;
  uint32_t controller_enable;
  uint32_t controller_int_status;
  unsigned int irq;
  unsigned int irq_count;
  unsigned int irq_waits;
  uint32_t controller_int_after;
  uint32_t controller_enable_after;
  bool controller_enable_restored;
  bool irq_detached;
  unsigned int stage;
};

int raspi4b_dma_discover(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_dma_resources_s *resources);
int raspi4b_dma_translate_ram(const void *fdt, unsigned int fdt_size,
                              uintptr_t physical, size_t length,
                              uint32_t *dma_address);
int raspi4b_dma_selftest(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_dma_test_result_s *result);
#ifdef CONFIG_RASPI4B_DMA_IRQ_SELFTEST
int raspi4b_dma_irq_selftest(const void *fdt, unsigned int fdt_size,
                             struct raspi4b_dma_test_result_s *result);
#endif
#ifdef CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST
int raspi4b_dma_irq_shared_selftest(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_dma_test_result_s *result);
#endif
