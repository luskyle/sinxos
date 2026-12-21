/****************************************************************************
 * drivers/video/bcm2835_framebuffer_surface.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "bcm2835_framebuffer_surface.h"

static bool wraps(const void *p, size_t size)
{ return (uintptr_t)p > UINTPTR_MAX - size; }
static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}
static bool valid(const struct bcm2835_framebuffer_surface_s *surface)
{ return surface != NULL && surface->active; }

static int rectangle(const struct bcm2835_framebuffer_surface_s *surface,
                      uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
  if (!valid(surface))
    {
      return -ENODEV;
    }
  if (!width || !height || x >= surface->width || y >= surface->height ||
      width > surface->width - x || height > surface->height - y)
    {
      return -ERANGE;
    }
  return 0;
}

int bcm2835_framebuffer_surface_initialize(
    struct bcm2835_framebuffer_surface_s *surface,
    const struct bcm2835_framebuffer_info_s *info,
    uint8_t *memory, size_t mapping_bytes,
    const struct bcm2835_framebuffer_flush_s *io)
{
  if (surface == NULL || info == NULL || memory == NULL || io == NULL ||
      io->flush == NULL || wraps(surface, sizeof(*surface)) ||
      wraps(info, sizeof(*info)) || wraps(io, sizeof(*io)) ||
      overlaps(surface, sizeof(*surface), info, sizeof(*info)) ||
      overlaps(surface, sizeof(*surface), io, sizeof(*io)) ||
      overlaps(info, sizeof(*info), io, sizeof(*io)) ||
      wraps(memory, mapping_bytes) ||
      overlaps(memory, mapping_bytes, surface, sizeof(*surface)) ||
      overlaps(memory, mapping_bytes, info, sizeof(*info)) ||
      overlaps(memory, mapping_bytes, io, sizeof(*io)) ||
      ((uintptr_t)memory & 3u) != 0 ||
      !info->virtual_width || !info->virtual_height ||
      info->depth != BCM2835_FRAMEBUFFER_DEPTH ||
      (info->pixel_order != BCM2835_FRAMEBUFFER_BGR &&
       info->pixel_order != BCM2835_FRAMEBUFFER_RGB) ||
      (info->alpha_mode != BCM2835_FRAMEBUFFER_ALPHA_ENABLED &&
       info->alpha_mode != BCM2835_FRAMEBUFFER_ALPHA_REVERSED &&
       info->alpha_mode != BCM2835_FRAMEBUFFER_ALPHA_IGNORED) ||
      info->virtual_offset_x || info->virtual_offset_y ||
      info->pitch_bytes < info->virtual_width * 4u ||
      (info->pitch_bytes & 3u) != 0 || !info->size_bytes ||
      mapping_bytes < info->size_bytes ||
      (uint64_t)info->pitch_bytes * info->virtual_height > info->size_bytes ||
      (uint64_t)info->bus_address + info->size_bytes > (UINT64_C(1) << 32))
    {
      return -EINVAL;
    }
  struct bcm2835_framebuffer_surface_s result =
  {
    .memory = memory, .mapping_bytes = mapping_bytes,
    .bus_address = info->bus_address, .size_bytes = info->size_bytes,
    .pitch_bytes = info->pitch_bytes, .width = info->virtual_width,
    .height = info->virtual_height, .pixel_order = info->pixel_order,
    .alpha_mode = info->alpha_mode, .io = *io, .active = true
  };
  *surface = result;
  return 0;
}

int bcm2835_framebuffer_surface_write_pixel(
    struct bcm2835_framebuffer_surface_s *surface,
    uint32_t x, uint32_t y, uint32_t value)
{
  if (!valid(surface))
    {
      return -ENODEV;
    }
  if (x >= surface->width || y >= surface->height)
    {
      return -ERANGE;
    }
  size_t offset = (size_t)y * surface->pitch_bytes + (size_t)x * 4u;
  memcpy(surface->memory + offset, &value, sizeof(value));
  return 0;
}

int bcm2835_framebuffer_surface_read_pixel(
    struct bcm2835_framebuffer_surface_s *surface,
    uint32_t x, uint32_t y, uint32_t *value)
{
  if (!valid(surface))
    {
      return -ENODEV;
    }
  if (value == NULL || overlaps(value, sizeof(*value), surface, sizeof(*surface)))
    {
      return -EINVAL;
    }
  if (x >= surface->width || y >= surface->height)
    {
      return -ERANGE;
    }
  size_t offset = (size_t)y * surface->pitch_bytes + (size_t)x * 4u;
  memcpy(value, surface->memory + offset, sizeof(*value));
  return 0;
}

int bcm2835_framebuffer_surface_flush_rect(
    struct bcm2835_framebuffer_surface_s *surface,
    uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
  int ret = rectangle(surface, x, y, width, height);
  if (ret == 0)
    {
      uintptr_t start = (uintptr_t)surface->memory +
                        (uintptr_t)y * surface->pitch_bytes + (uintptr_t)x * 4u;
      size_t length = (size_t)(height - 1u) * surface->pitch_bytes +
                      (size_t)width * 4u;
      surface->io.flush(surface->io.context, start, length);
    }
  return ret;
}

int bcm2835_framebuffer_surface_fill(
    struct bcm2835_framebuffer_surface_s *surface,
    uint32_t x, uint32_t y, uint32_t width, uint32_t height,
    uint32_t value)
{
  int ret = rectangle(surface, x, y, width, height);
  if (ret != 0)
    {
      return ret;
    }
  for (uint32_t row = 0; row < height; row++)
    {
      uint8_t *line = surface->memory +
        (size_t)(y + row) * surface->pitch_bytes + (size_t)x * 4u;
      for (uint32_t column = 0; column < width; column++)
        {
          memcpy(line + (size_t)column * 4u, &value, sizeof(value));
        }
    }
  return bcm2835_framebuffer_surface_flush_rect(surface, x, y, width, height);
}

int bcm2835_framebuffer_surface_flush_all(
    struct bcm2835_framebuffer_surface_s *surface)
{
  if (!valid(surface))
    {
      return -ENODEV;
    }
  surface->io.flush(surface->io.context, (uintptr_t)surface->memory,
                    surface->size_bytes);
  return 0;
}

int bcm2835_framebuffer_surface_uninitialize(
    struct bcm2835_framebuffer_surface_s *surface)
{
  int ret = bcm2835_framebuffer_surface_flush_all(surface);
  if (ret == 0)
    {
      memset(surface, 0, sizeof(*surface));
    }
  return ret;
}
