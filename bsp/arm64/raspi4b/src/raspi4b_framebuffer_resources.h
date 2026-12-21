/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_FRAMEBUFFER_DMA_BASE 0xc0000000u
#define RASPI4B_FRAMEBUFFER_MAX_RESERVATIONS 16u

struct raspi4b_framebuffer_reserved_region_s
{
  uintptr_t physical;
  size_t size;
};

struct raspi4b_framebuffer_platform_config_s
{
  const void *fdt; /* Immutable during resource discovery; not retained. */
  unsigned int fdt_size;
  uintptr_t mailbox_buffer;
  uintptr_t heap_start;
  uintptr_t ram_start;
  uintptr_t ram_end;
};

struct raspi4b_framebuffer_platform_resources_s
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  uintptr_t heap_start;
  uintptr_t ram_start;
  uintptr_t ram_end;
  struct raspi4b_framebuffer_reserved_region_s reservations[
    RASPI4B_FRAMEBUFFER_MAX_RESERVATIONS];
  unsigned int reservation_count;
};

/* Pure DTB validation for an explicit firmware framebuffer path. The active
 * /soc/fb must bind to the uniquely validated Raspberry Pi mailbox and expose
 * no direct register/DMA/IOMMU path. Fixed available /reserved-memory entries
 * explicitly compatible with "framebuffer", wholly inside the identity-mapped
 * RAM range and strictly above heap_start are retained only when neither
 * reusable nor no-map is present. The kernel
 * heap limiter caps the heap at the first such fixed reservation. Dynamic,
 * reusable, no-map or pre-heap regions are never admitted as framebuffer
 * storage. No MMIO, allocation, mapping or cache operation is performed.
 */
int raspi4b_framebuffer_resources(
  const struct raspi4b_framebuffer_platform_config_s *config,
  struct raspi4b_framebuffer_platform_resources_s *resources);

/* Validate only the mailbox/firmware path, without requiring reserved memory.
 * Used by the pre-heap allocator before it requests a framebuffer and derives
 * a safe heap cutoff from the returned range. No MMIO is issued.
 */
int raspi4b_framebuffer_path_resources(const void *fdt, unsigned int fdt_size,
                                      uintptr_t mailbox_buffer,
                                      uintptr_t *mailbox_base,
                                      uint32_t *mailbox_bus_address);
