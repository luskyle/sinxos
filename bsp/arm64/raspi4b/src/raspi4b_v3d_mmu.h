/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_mmu.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_v3d_mmu.h"

struct raspi4b_v3d_mmu_s
{
  struct bcm2711_v3d_mmu_s mmu;
  volatile uint32_t *table;
};

struct raspi4b_v3d_mmu_test_result_s
{
  uint8_t va_width;
  uint8_t pa_width;
  uint8_t version;
  unsigned int mapped_pages;
  uint64_t irq_dispatches;
  uint32_t irq_core_seen;
  uint32_t irq_hub_seen;
  bool restored;
  int recovery_error;
};

int raspi4b_v3d_mmu_initialize(struct raspi4b_v3d_mmu_s *session,
                               volatile uint32_t *table,
                               uint64_t table_phys,
                               volatile uint32_t *scratch,
                               uint64_t scratch_phys);
int raspi4b_v3d_mmu_start(struct raspi4b_v3d_mmu_s *session);
int raspi4b_v3d_mmu_restore(struct raspi4b_v3d_mmu_s *session);
int raspi4b_v3d_mmu_close(struct raspi4b_v3d_mmu_s *session);
int raspi4b_v3d_mmu_recover_close(struct raspi4b_v3d_mmu_s *session);
int raspi4b_v3d_mmu_flush(struct raspi4b_v3d_mmu_s *session);
int raspi4b_v3d_mmu_map(struct raspi4b_v3d_mmu_s *session, uint32_t page,
                        uint64_t physical, uint32_t pages, bool writable);
int raspi4b_v3d_mmu_unmap(struct raspi4b_v3d_mmu_s *session,
                          uint32_t page, uint32_t pages);

/* Explicit real-hardware diagnostic using a 4 MiB static BSS page table and
 * scratch page. It runs with V3D IRQ106 owned, maps/unmaps two owned pages,
 * exercises MMU flush/TLB clear, requires no unexpected IRQ, and restores
 * MMU, IRQ and device state. Stock disabled DTB returns -ENODEV before
 * firmware, MMIO or buffer clearing. */
int raspi4b_v3d_mmu_selftest(struct raspi4b_v3d_mmu_test_result_s *result);
