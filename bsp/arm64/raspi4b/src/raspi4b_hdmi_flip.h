/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_flip.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/video/bcm2835_framebuffer_surface.h"

enum raspi4b_hdmi_flip_owner_e
{
  RASPI4B_HDMI_FLIP_FRONT = 0,
  RASPI4B_HDMI_FLIP_BACK = 1
};

struct raspi4b_hdmi_flip_ops_s
{
  void *(*allocate)(void *context, size_t alignment, size_t size);
  void (*free)(void *context, void *memory);
  uint32_t (*dma_address)(void *context, const void *memory, size_t size);
  void (*flush)(void *context, uintptr_t start, size_t length);
  void *context;
};

struct raspi4b_hdmi_flip_buffer_s
{
  struct bcm2835_framebuffer_surface_s *surface;
  uint8_t *owned_memory;
  uint32_t owned_bytes;
  bool ready;
  bool resident;
};

struct raspi4b_hdmi_flip_s
{
  struct raspi4b_hdmi_flip_s *identity;
  struct raspi4b_hdmi_flip_ops_s ops;
  struct raspi4b_hdmi_flip_buffer_s front;
  struct raspi4b_hdmi_flip_buffer_s back;
  struct bcm2835_framebuffer_surface_s back_storage;
  enum raspi4b_hdmi_flip_owner_e front_owner;
  uint32_t commits;
  uint32_t completions;
  bool ready;
  bool committed;
};

extern const struct raspi4b_hdmi_flip_ops_s g_raspi4b_hdmi_flip_ops;

/* Bind a display-owned front surface and allocate one private, contiguous
 * back buffer with matching geometry, pitch, order, alpha and DMA bounds.
 * initialize performs no hardware access. The front surface remains owned by
 * its framebuffer session; only the back mapping is owned by this object. */
int raspi4b_hdmi_flip_initialize(struct raspi4b_hdmi_flip_s *flip,
                                 struct bcm2835_framebuffer_surface_s *front,
                                 const struct raspi4b_hdmi_flip_ops_s *ops);

/* Return the offscreen surface eligible to be staged next. */
struct bcm2835_framebuffer_surface_s *raspi4b_hdmi_flip_next_surface(
  struct raspi4b_hdmi_flip_s *flip);

/* Mark the back buffer as committed to hardware. It must not be modified or
 * freed until complete_flip or recover_close. */
int raspi4b_hdmi_flip_commit(struct raspi4b_hdmi_flip_s *flip);

/* Complete after hardware has adopted the back buffer and the display
 * pipeline has confirmed it. Ownership swaps atomically. */
int raspi4b_hdmi_flip_complete(struct raspi4b_hdmi_flip_s *flip);

/* Release all internal storage only after the caller has stopped or recovered
 * the display pipeline and proved neither surface is still scanned. The
 * original front surface remains owned by its framebuffer session. */
int raspi4b_hdmi_flip_release_stopped(struct raspi4b_hdmi_flip_s *flip);
