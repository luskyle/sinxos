/****************************************************************************
 * drivers/video/bcm2835_framebuffer_dev.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/mutex.h"
#include "bcm2835_framebuffer_surface.h"

#define BCM2835_FRAMEBUFFER_DEV_PATH_MAX 32u

struct bcm2835_framebuffer_dev_s
{
  struct bcm2835_framebuffer_dev_s *identity;
  struct bcm2835_framebuffer_surface_s *surface;
  uintptr_t physical_start;
  mutex_t lock;
  char path[BCM2835_FRAMEBUFFER_DEV_PATH_MAX];
  unsigned int opens;
  bool registered;
};

/* Register a fixed, resident surface as a character device. The owner keeps
 * the surface mapping alive until unregister succeeds; unregister requires no
 * open descriptors. Read/write operate on raw native-endian bytes at each
 * file's f_pos within [0,size]; writes flush exactly the written byte span.
 * Read-only ioctls expose FBIOGET_VIDEOINFO/PLANEINFO and Linux compatible
 * VSCREENINFO/FSCREENINFO. Mode changes, mmap, pan, vsync, cursor, overlay,
 * colour conversion and firmware release are not implemented.
 */
int bcm2835_framebuffer_dev_register(
  struct bcm2835_framebuffer_dev_s *dev, const char *path,
  struct bcm2835_framebuffer_surface_s *surface, uintptr_t physical_start);
int bcm2835_framebuffer_dev_unregister(
  struct bcm2835_framebuffer_dev_s *dev);
