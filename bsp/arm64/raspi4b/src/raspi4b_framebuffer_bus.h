/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_bus.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/video/bcm2835_framebuffer_surface.h"

struct raspi4b_framebuffer_platform_s
{
  /* Owner serializes all calls and holds exclusive display/firmware/mailbox
   * ownership from acquire through release. Acquire also proves the intended
   * physical display path, visibility constraints and that takeover is safe.
   * It may partially succeed; release follows every attempt and failed release
   * must retain guarantees.
   *
   * map must reserve the exact returned DMA range from the OS memory manager,
   * establish a CPU mapping corresponding to info.bus_address/size, and return
   * the cache flush operation matching that mapping. It must not treat the DMA
   * address as a CPU pointer or let the heap reuse the range. On failure it
   * must undo every partial reservation/mapping and may leave *memory NULL.
   * The bus records any non-NULL *memory even with an error return and unmaps
   * it defensively during cleanup, without exposing it through the surface.
   * unmap runs only after firmware_stop succeeds and must retain ownership on
   * failure. All callbacks are task-context, bounded and return errno.
   */
  int (*acquire_display)(void *context,
                          const struct bcm2835_framebuffer_config_s *config,
                          bool adopt_existing);
  int (*map)(void *context,
             const struct bcm2835_framebuffer_info_s *info,
             uint8_t **memory, struct bcm2835_framebuffer_flush_s *flush);
  int (*unmap)(void *context,
               const struct bcm2835_framebuffer_info_s *info,
               uint8_t *memory);
  int (*release_display)(void *context);
  void *context;
};

struct raspi4b_framebuffer_bus_config_s
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  struct bcm2835_framebuffer_config_s framebuffer;
  struct raspi4b_framebuffer_platform_s platform;
  bool adopt_existing; /* Set only by prepare_existing_bus/direct unit models. */
};

struct raspi4b_framebuffer_bus_s
{
  struct raspi4b_framebuffer_bus_s *identity;
  struct bcm2835_framebuffer_info_s info;
  struct bcm2835_framebuffer_surface_s surface;
  struct raspi4b_framebuffer_platform_s platform;
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  int error;
  int cleanup_error;
  uint8_t *memory;
  bool display_started;
  bool firmware_active;
  bool mapped;
  bool ready;
  bool fault;
};

/* Pure config validation happens before display acquire. Acquisition order:
 * acquire display/mailbox ownership -> atomic firmware configure+allocate and
 * pitch/offset validation -> provider reserve/map/cache contract -> surface
 * bind. No automatic startup call or OS device registration exists.
 *
 * Failed configure is treated conservatively as possibly having allocated or
 * disabled the prior framebuffer, so cleanup requests firmware release. This
 * explicit takeover cannot preserve old pixels. A successfully opened bus
 * exposes its surface through get_surface only while ready; clients call only
 * surface pixel/fill/flush operations and never its uninitialize.
 */
int raspi4b_framebuffer_open(struct raspi4b_framebuffer_bus_s *bus,
                             const struct raspi4b_framebuffer_bus_config_s *config);
/* Adopt an allocation configured before the OS heap was initialized. Requires
 * config->adopt_existing, validates the exact metadata against config, acquires
 * display ownership, maps and binds it without issuing another mailbox request.
 * Closing releases that existing firmware allocation like any other open bus.
 */
int raspi4b_framebuffer_adopt(struct raspi4b_framebuffer_bus_s *bus,
                              const struct raspi4b_framebuffer_bus_config_s *config,
                              const struct bcm2835_framebuffer_info_s *existing);
int raspi4b_framebuffer_get_surface(struct raspi4b_framebuffer_bus_s *bus,
                                    struct bcm2835_framebuffer_surface_s **surface);
int raspi4b_framebuffer_get_info(struct raspi4b_framebuffer_bus_s *bus,
                                 struct bcm2835_framebuffer_info_s *info);

/* Flush/clear surface, release/disable firmware framebuffer, unmap reserved
 * CPU memory, then release display/mailbox ownership. A failure in any stage
 * stops further cleanup and retains remaining ownership for recover_close.
 */
int raspi4b_framebuffer_close(struct raspi4b_framebuffer_bus_s *bus);
/* Owner-only after repairing cause and revalidating ownership. Retried steps
 * are forward cleanup only: never reallocates, remaps or restores pixels.
 */
int raspi4b_framebuffer_recover_close(struct raspi4b_framebuffer_bus_s *bus);
