/****************************************************************************
 * drivers/video/bcm2835_framebuffer_dev.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/mutex.h"
#include "bcm2835_framebuffer_surface.h"

#define BCM2835_FRAMEBUFFER_DEV_PATH_MAX 32u

struct bcm2835_framebuffer_dev_ops_s
{
  /* Optional explicit display blank transition. The device serializes the
   * call with open/mapping/device lifecycle; it does not guess or restore the
   * prior state on close because the firmware interface cannot query it. */
  int (*blank)(void *context, bool blank);
  void *context;
};

struct bcm2835_framebuffer_dev_s
{
  struct bcm2835_framebuffer_dev_s *identity;
  struct bcm2835_framebuffer_surface_s *surface;
  const struct bcm2835_framebuffer_dev_ops_s *ops;
  uintptr_t physical_start;
  mutex_t lock;
  char path[BCM2835_FRAMEBUFFER_DEV_PATH_MAX];
  unsigned int opens;
  unsigned int mappings;
  bool registered;
};

/* Register a fixed, resident surface as a character device. The owner keeps
 * the surface mapping alive until unregister succeeds; unregister requires no
 * open descriptors and no active mappings. Read/write operate on raw bytes at each
 * file's f_pos within [0,size]; writes flush exactly the written byte span.
 * Read-only ioctls expose FBIOGET_VIDEOINFO/PLANEINFO and Linux compatible
 * VSCREENINFO/FSCREENINFO. Exact whole-surface MAP_SHARED mappings expose the
 * resident CPU range; msync flushes a validated mapped range and munmap flushes
 * the whole surface before dropping its count. A mapping remains pinned when
 * its descriptor closes and prevents unregister. An optional control callback
 * exposes explicit FBIOSET_BLANK transitions without guessing a prior state.
 * Mode changes, pan, vsync, cursor, overlay, colour conversion and firmware
 * release are not implemented.
 */
int bcm2835_framebuffer_dev_register(
  struct bcm2835_framebuffer_dev_s *dev, const char *path,
  struct bcm2835_framebuffer_surface_s *surface, uintptr_t physical_start,
  const struct bcm2835_framebuffer_dev_ops_s *ops);
int bcm2835_framebuffer_dev_unregister(
  struct bcm2835_framebuffer_dev_s *dev);
