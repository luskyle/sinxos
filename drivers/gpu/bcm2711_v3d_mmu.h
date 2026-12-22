/****************************************************************************
 * drivers/gpu/bcm2711_v3d_mmu.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define BCM2711_V3D_MMU_PAGE_SIZE      4096u
#define BCM2711_V3D_MMU_TABLE_ENTRIES  1048576u
#define BCM2711_V3D_MMU_TABLE_SIZE     (4u * 1024u * 1024u)

struct bcm2711_v3d_mmu_ops_s
{
  int (*read32)(void *context, uintptr_t address, uint32_t *value);
  int (*write32)(void *context, uintptr_t address, uint32_t value);
  int (*table_read)(void *context, uint32_t index, uint32_t *value);
  int (*table_write)(void *context, uint32_t index, uint32_t value);
  int (*table_sync)(void *context);
  void (*delay_us)(void *context, unsigned int microseconds);
};

/* V3D 4.2 uses one contiguous 4 MiB, 32-bit page table for a 4 GiB V3D
 * address space. Mapping is page-granular; superpages are not implemented.
 * The caller owns the contiguous table and scratch page, provides their
 * device physical addresses, and supplies cache synchronization for table
 * updates. This session owns only the hub MMU registers and restores their
 * original values on close/recovery. The caller must quiesce GPU accesses
 * before restore. */
struct bcm2711_v3d_mmu_s
{
  struct bcm2711_v3d_mmu_s *identity;
  const struct bcm2711_v3d_mmu_ops_s *ops;
  void *context;
  uintptr_t hub_base;
  uint64_t table_phys;
  uint64_t scratch_phys;
  uint32_t original_ctl;
  uint32_t original_table;
  uint32_t original_illegal;
  uint32_t original_mmuc;
  uint8_t va_width;
  uint8_t pa_width;
  uint8_t version;
  bool ready;
  bool active;
  bool fault;
  int last_error;
};

int bcm2711_v3d_mmu_initialize(struct bcm2711_v3d_mmu_s *session,
                               const struct bcm2711_v3d_mmu_ops_s *ops,
                               void *context, uintptr_t hub_base,
                               uint64_t table_phys, uint64_t scratch_phys);
int bcm2711_v3d_mmu_start(struct bcm2711_v3d_mmu_s *session);
int bcm2711_v3d_mmu_restore(struct bcm2711_v3d_mmu_s *session);
int bcm2711_v3d_mmu_close(struct bcm2711_v3d_mmu_s *session);
int bcm2711_v3d_mmu_recover_close(struct bcm2711_v3d_mmu_s *session);
int bcm2711_v3d_mmu_flush(struct bcm2711_v3d_mmu_s *session);

/* Map/unmap 4 KiB pages. page is the V3D page index where page 0 is reserved
 * and rejected. Mapping requires every destination PTE to be zero; unmap
 * requires every entry to be valid. Table changes are cache-synchronized and
 * flushed only while the MMU session is active. */
int bcm2711_v3d_mmu_map(struct bcm2711_v3d_mmu_s *session, uint32_t page,
                        uint64_t physical, uint32_t pages, bool writable);
int bcm2711_v3d_mmu_unmap(struct bcm2711_v3d_mmu_s *session,
                          uint32_t page, uint32_t pages);

/* Validate that [virtual_address, virtual_address + bytes) is fully mapped
 * in the owned table. writable requires every PTE to carry WRITEABLE;
 * superpage entries are rejected because this layer never creates them. */
int bcm2711_v3d_mmu_lookup(const struct bcm2711_v3d_mmu_s *session,
                           uint32_t virtual_address, uint32_t bytes,
                           bool writable);
