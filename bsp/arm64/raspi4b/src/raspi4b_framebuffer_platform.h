/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_platform.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_framebuffer_bus.h"
#include "raspi4b_framebuffer_early.h"
#include "raspi4b_framebuffer_resources.h"

struct raspi4b_framebuffer_provider_s
{
  struct raspi4b_framebuffer_provider_s *identity;
  struct raspi4b_framebuffer_platform_resources_s resources;
  uintptr_t mapped_physical;
  size_t mapped_bytes;
  uint32_t mapped_bus_address;
  struct bcm2835_framebuffer_info_s allocated_info;
  bool allocated_ready;
  bool allocated_claimed;
  bool owned;
  bool mapped;
};

/* Pure validation followed by one explicit owner lease. No MMIO or mailbox
 * request occurs until a bus using this platform is opened. Only one platform
 * object may own the firmware framebuffer path; a failed contender's release
 * is a no-op and cannot release the existing owner.
 */
int raspi4b_framebuffer_provider_initialize(
  struct raspi4b_framebuffer_provider_s *platform,
  const struct raspi4b_framebuffer_platform_config_s *config);
/* Board entry point: use the active runtime DTB, the real mailbox buffer,
 * _ebss/initstack-derived g_idle_topstack and the compiled Pi 4B RAM mapping.
 * This avoids accepting caller-selected heap/RAM bounds on physical hardware.
 */
int raspi4b_framebuffer_provider_initialize_board(
  struct raspi4b_framebuffer_provider_s *platform);
int raspi4b_framebuffer_provider_initialize_early(
  struct raspi4b_framebuffer_provider_s *platform,
  const struct raspi4b_framebuffer_early_record_s *record);
int raspi4b_framebuffer_provider_prepare_bus(
  struct raspi4b_framebuffer_provider_s *platform,
  const struct bcm2835_framebuffer_config_s *framebuffer,
  struct raspi4b_framebuffer_bus_config_s *config);
/* Early builds must adopt the allocation made before the heap existed. This
 * fills an adopt_existing bus config and returns the exact firmware metadata.
 * It never issues configure/allocate; calling normal prepare_bus on an early
 * provider is rejected so VideoCore cannot reallocate into the live heap.
 */
int raspi4b_framebuffer_provider_prepare_existing_bus(
  struct raspi4b_framebuffer_provider_s *platform,
  const struct bcm2835_framebuffer_config_s *framebuffer,
  struct raspi4b_framebuffer_bus_config_s *config,
  struct bcm2835_framebuffer_info_s *info);
int raspi4b_framebuffer_provider_uninitialize(
  struct raspi4b_framebuffer_provider_s *platform);

/* The compiled Pi 4B identity mapping proves CPU pointer = physical and the
 * fixed DTB reservation excludes the complete returned range from the heap.
 * map translates DMA alias 0xc0000000 + physical, checks the full returned
 * range is inside one admitted fixed reservation, and supplies up_clean_dcache
 * as the write-back operation. No dynamic MMU or allocation is performed.
 * unmap relinquishes only the lease over that firmware-owned mapping because
 * the DTB reservation remains excluded from the kernel heap.
 */
