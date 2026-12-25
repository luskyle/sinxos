/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_early.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/video/bcm2835_framebuffer.h"
#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_FRAMEBUFFER_EARLY_WIDTH 640u
#define RASPI4B_FRAMEBUFFER_EARLY_HEIGHT 480u

struct raspi4b_framebuffer_early_record_s
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  uintptr_t heap_start;
  uintptr_t heap_limit_before_cut;
  uintptr_t ram_start;
  uintptr_t ram_end;
  uintptr_t physical;
  struct bcm2835_framebuffer_info_s info;
};

struct raspi4b_framebuffer_early_probe_s
{
  struct bcm2835_framebuffer_info_s info;
  uintptr_t heap_start;
  uintptr_t heap_end;
  uintptr_t ram_start;
  uintptr_t ram_end;
  uintptr_t physical;
  bool within_heap;
  bool within_ram;
  bool aligned;
};

struct raspi4b_framebuffer_early_diagnostic_s
{
  int stage_error;
  int cleanup_error;
  bool have_allocation;
  uintptr_t physical;
  struct bcm2835_framebuffer_info_s info;
  struct bcm2835_framebuffer_diagnostic_s framebuffer;
  struct bcm2835_mailbox_diagnostic_s release;
};

/* Return the most recent early allocation failure and its raw mailbox
 * observations. Reading the record performs no mailbox or allocator access.
 */
void raspi4b_framebuffer_early_diagnostic_get(
  struct raspi4b_framebuffer_early_diagnostic_s *diagnostic);

/* Read-only-side diagnostic variant: request the exact same firmware
 * framebuffer, publish the returned metadata without requiring the allocation
 * to fit the candidate heap, and release it again. It never changes the heap
 * and is intended only for a pre-heap bounded diagnostic image.
 */
int raspi4b_framebuffer_early_probe(const void *fdt, unsigned int fdt_size,
                                    uintptr_t mailbox_buffer,
                                    uintptr_t heap_start,
                                    uintptr_t heap_end,
                                    uintptr_t ram_start,
                                    uintptr_t ram_end,
                                    struct raspi4b_framebuffer_early_probe_s
                                      *result);

/* Called once after the scheduler's idle TCB and semaphore facility exist but
 * before up_allocate_heap publishes the heap. It validates the mailbox/fb
 * path, atomically configures a 640x480 RGB32 firmware framebuffer, verifies
 * the returned DMA range is wholly inside the candidate heap and mapped RAM,
 * keeps that allocation owned by firmware, and returns its physical start as
 * the new heap end. Failure releases the allocation; a return of -EUCLEAN
 * means release itself was uncertain. No caller-selected address or late
 * heap carving is used.
 */
int raspi4b_framebuffer_early_reserve(const void *fdt, unsigned int fdt_size,
                                     uintptr_t mailbox_buffer,
                                     uintptr_t heap_start,
                                     uintptr_t heap_end,
                                     uintptr_t ram_start,
                                     uintptr_t ram_end,
                                     uintptr_t *capped_heap_end);
/* Publish a copy exactly once to the board provider; claim then transfers
 * that one-shot ownership. No allocation or mailbox access occurs here.
 */
int raspi4b_framebuffer_early_get(
  struct raspi4b_framebuffer_early_record_s *record);
int raspi4b_framebuffer_early_claim(void);
