/****************************************************************************
 * drivers/video/bcm2835_framebuffer.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "drivers/mailbox/bcm2835_mailbox.h"

#define BCM2835_FRAMEBUFFER_DEPTH 32u
#define BCM2835_FRAMEBUFFER_MAX_DIMENSION 16384u

enum bcm2835_framebuffer_order_e
{
  BCM2835_FRAMEBUFFER_BGR = 0,
  BCM2835_FRAMEBUFFER_RGB = 1
};

enum bcm2835_framebuffer_alpha_e
{
  BCM2835_FRAMEBUFFER_ALPHA_ENABLED = 0,
  BCM2835_FRAMEBUFFER_ALPHA_REVERSED = 1,
  BCM2835_FRAMEBUFFER_ALPHA_IGNORED = 2
};

struct bcm2835_framebuffer_config_s
{
  uint32_t physical_width;
  uint32_t physical_height;
  uint32_t virtual_width; /* Must be >= physical width. */
  uint32_t virtual_height; /* Must be >= physical height. */
  enum bcm2835_framebuffer_order_e pixel_order;
  enum bcm2835_framebuffer_alpha_e alpha_mode;
  uint32_t alignment; /* Power-of-two 16..65536 for framebuffer base. */
  uint32_t maximum_bytes; /* Reject oversize or overflow allocations. */
};

struct bcm2835_framebuffer_info_s
{
  uint32_t bus_address; /* Firmware DMA-bus address, not a CPU pointer. */
  uint32_t size_bytes;
  uint32_t pitch_bytes;
  uint32_t physical_width;
  uint32_t physical_height;
  uint32_t virtual_width;
  uint32_t virtual_height;
  uint32_t depth;
  enum bcm2835_framebuffer_order_e pixel_order;
  enum bcm2835_framebuffer_alpha_e alpha_mode;
  uint32_t virtual_offset_x;
  uint32_t virtual_offset_y;
  uint32_t alignment;
};

/* Pure preflight of requested geometry/format/alignment/bounds. Returns EINVAL
 * for malformed/null fields and ERANGE when the minimum 32-bit virtual surface
 * exceeds maximum_bytes. Performs no mailbox access or state change.
 */
int bcm2835_framebuffer_validate(
    const struct bcm2835_framebuffer_config_s *config);

/* Validate already-published firmware allocation metadata against the exact
 * request. The allocation must echo every geometry/mode field, use depth32,
 * zero virtual offset, alignment from config, a 4-byte-aligned pitch covering
 * the virtual width, pitch*height<=size<=maximum_bytes, and a non-wrapping
 * DMA range. No mailbox or state change occurs. Used when adopting an
 * allocation created before the OS heap was initialized.
 */
int bcm2835_framebuffer_validate_info(
  const struct bcm2835_framebuffer_config_s *config,
  const struct bcm2835_framebuffer_info_s *info);

/* Explicit firmware framebuffer takeover. The owner must hold display and
 * mailbox exclusivity. One atomic mailbox request sets physical/virtual size,
 * depth32, pixel order, alpha mode and allocates a new buffer. A second
 * request obtains/validates pitch and requires virtual offset(0,0). Firmware
 * may implicitly free the previous buffer: this cannot preserve its pixels.
 * Returns zero and publishes complete info only after both responses validate
 * and the buffer is aligned, bounded by maximum_bytes, large enough for pitch
 * times virtual height, and non-wrapping on the 32-bit DMA bus. Any error
 * leaves *info unchanged. If the first request succeeded but the second failed,
 * the framebuffer may remain allocated; mailbox timeout quarantine still
 * forbids misuse. Call release only after confirming the failure state.
 * No CPU mapping, cache maintenance, pixel writes, display setup, blanking or
 * OS framebuffer registration is performed here.
 */
int bcm2835_framebuffer_configure(uintptr_t mailbox_base,
                                  uint32_t mailbox_bus_address,
                                  const struct bcm2835_framebuffer_config_s *config,
                                  struct bcm2835_framebuffer_info_s *info);

struct bcm2835_framebuffer_diagnostic_s
{
  int configure_error;
  int allocation_error;
  int geometry_error;
  int normalize_error;
  int validate_error;
  bool configure_response_received;
  bool geometry_response_received;
  struct bcm2835_mailbox_diagnostic_s configure;
  struct bcm2835_mailbox_diagnostic_s geometry;
  uint32_t raw_allocate_address;
  uint32_t raw_allocation_size;
  struct bcm2835_framebuffer_info_s info; /* Candidate, even if rejected. */
};

/* Same takeover request as bcm2835_framebuffer_configure, with read-only
 * observation at each stage. It returns the same result and publishes *info
 * under the same rules. The diagnostic records the raw configure and geometry
 * responses, candidate allocation metadata and the last failing stage without
 * issuing any extra mailbox request. */
int bcm2835_framebuffer_configure_detailed(
  uintptr_t mailbox_base, uint32_t mailbox_bus_address,
  const struct bcm2835_framebuffer_config_s *config,
  struct bcm2835_framebuffer_info_s *info,
  struct bcm2835_framebuffer_diagnostic_s *diagnostic);

/* Explicitly release/disable the firmware framebuffer. Never called
 * automatically and never restores a previous image/buffer. Returns EIO if
 * the zero-length tag does not report an exact successful response.
 */
int bcm2835_framebuffer_release(uintptr_t mailbox_base,
                                uint32_t mailbox_bus_address);

/* Diagnostic adapter: submit the same zero-length Release tag while returning
 * the raw mailbox response snapshot. The normal caller-facing release path is
 * unchanged. */
int bcm2835_framebuffer_release_detailed(
  uintptr_t mailbox_base, uint32_t mailbox_bus_address,
  struct bcm2835_mailbox_diagnostic_s *diagnostic);

/* Explicitly set the firmware display blank state. The request is accepted
 * only when the response contains exactly the requested 0/1 bit. The mailbox
 * protocol has no matching get operation, so this API cannot snapshot or
 * restore the previous display state. The caller must own display/mailbox and
 * explicitly issue the desired reverse transition when appropriate.
 */
int bcm2835_framebuffer_blank(uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address, bool blank);
