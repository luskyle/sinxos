/****************************************************************************
 * drivers/video/bcm2835_framebuffer_surface.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "bcm2835_framebuffer.h"

struct bcm2835_framebuffer_flush_s
{
  /* Required cache writeback for display visibility. Receives the exact byte
   * range covering dirty pixels (first pixel through last pixel, including
   * intervening row padding). The implementation owns line rounding, cache
   * maintenance ordering and any hardware-required synchronization.
   */
  void (*flush)(void *context, uintptr_t start, size_t length);
  void *context;
};

struct bcm2835_framebuffer_surface_s
{
  uint8_t *memory; /* CPU mapping proven to correspond to info.bus_address. */
  size_t mapping_bytes;
  uint32_t bus_address;
  uint32_t size_bytes;
  uint32_t pitch_bytes;
  uint32_t width;
  uint32_t height;
  enum bcm2835_framebuffer_order_e pixel_order;
  enum bcm2835_framebuffer_alpha_e alpha_mode;
  struct bcm2835_framebuffer_flush_s io;
  bool active;
};

/* Bind an existing CPU mapping to framebuffer geometry. The caller guarantees
 * that memory really maps the complete info.bus_address..size range, remains
 * resident until uninitialize, is not concurrently accessed, and that the
 * mapping's cacheability matches the supplied flush callback. This function
 * performs no mapping, allocation, cache operation or firmware call. It only
 * accepts depth32, zero virtual offset, valid RGB/BGR and alpha metadata,
 * 4-byte-aligned CPU memory, pitch>=width*4, pitch%4==0,
 * pitch*height<=size<=mapping_bytes and nonwrapping 32-bit DMA bounds.
 */
int bcm2835_framebuffer_surface_initialize(
    struct bcm2835_framebuffer_surface_s *surface,
    const struct bcm2835_framebuffer_info_s *info,
    uint8_t *memory, size_t mapping_bytes,
    const struct bcm2835_framebuffer_flush_s *io);

/* Raw native-endian 32-bit pixel word. The surface stores/returns the word
 * unchanged and does not convert RGB/BGR/alpha bytes; callers use pixel_order
 * and alpha_mode metadata to encode colours for the actual display path.
 */
int bcm2835_framebuffer_surface_write_pixel(
    struct bcm2835_framebuffer_surface_s *surface,
    uint32_t x, uint32_t y, uint32_t value);
int bcm2835_framebuffer_surface_read_pixel(
    struct bcm2835_framebuffer_surface_s *surface,
    uint32_t x, uint32_t y, uint32_t *value);
/* Fill a non-empty in-bounds rectangle and flush its complete dirty byte span.
 * Partial failure cannot occur after validation because pixel stores cannot
 * fail; flush callbacks return void. Caller provides all external exclusion.
 */
int bcm2835_framebuffer_surface_fill(
    struct bcm2835_framebuffer_surface_s *surface,
    uint32_t x, uint32_t y, uint32_t width, uint32_t height,
    uint32_t value);
/* Flush an in-bounds pixel rectangle without writing it. flush_all covers the
 * complete mapping buffer size including row padding and cannot be omitted
 * before uninitialize; uninitialize also calls flush_all.
 */
int bcm2835_framebuffer_surface_flush_rect(
    struct bcm2835_framebuffer_surface_s *surface,
    uint32_t x, uint32_t y, uint32_t width, uint32_t height);
int bcm2835_framebuffer_surface_flush_all(
    struct bcm2835_framebuffer_surface_s *surface);
/* Flushes the whole buffer then clears the surface. This does not release the
 * firmware framebuffer: call bcm2835_framebuffer_release explicitly only after
 * uninitializing every surface/user of that allocation.
 */
int bcm2835_framebuffer_surface_uninitialize(
    struct bcm2835_framebuffer_surface_s *surface);
