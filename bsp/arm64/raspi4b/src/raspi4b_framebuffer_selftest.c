/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_selftest.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"

#include "raspi4b_framebuffer_selftest.h"
#include "raspi4b_framebuffer_session.h"

static struct raspi4b_framebuffer_session_s g_session;

static int cleanup_failure(int error)
{
  int cleanup = raspi4b_framebuffer_selftest_stop();
  return cleanup < 0 ? -EUCLEAN : error;
}

int raspi4b_framebuffer_selftest(
  struct raspi4b_framebuffer_selftest_s *result)
{
  static const uint32_t bars[8] =
  {
    0xffffffffu, 0xff00ffffu, 0xffffff00u, 0xff00ff00u,
    0xffff00ffu, 0xff0000ffu, 0xffff0000u, 0xff000000u
  };
  struct raspi4b_framebuffer_selftest_s local;
  struct bcm2835_framebuffer_surface_s *surface;
  struct bcm2835_framebuffer_info_s info;
  uint32_t checksum = 2166136261u;
  unsigned int bar_width;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }
  ret = raspi4b_framebuffer_session_initialize(&g_session, NULL);
  if (ret < 0)
    {
      return g_session.identity != NULL ? cleanup_failure(ret) : ret;
    }
  ret = raspi4b_framebuffer_session_get_surface(&g_session, &surface);
  if (ret == 0)
    {
      ret = raspi4b_framebuffer_session_get_info(&g_session, &info);
    }
  if (ret < 0)
    {
      return cleanup_failure(ret);
    }

  bar_width = surface->width / 8u;
  if (bar_width == 0)
    {
      return cleanup_failure(-ERANGE);
    }

  for (unsigned int i = 0; i < 8; i++)
    {
      uint32_t left = i * bar_width;
      uint32_t width = i == 7 ? surface->width - left : bar_width;
      ret = bcm2835_framebuffer_surface_fill(surface, left, 0,
                                             width, surface->height,
                                             bars[i]);
      if (ret < 0)
        {
          return cleanup_failure(ret);
        }
    }
  ret = bcm2835_framebuffer_surface_flush_all(surface);
  if (ret < 0)
    {
      return cleanup_failure(ret);
    }

  for (unsigned int i = 0; i < 8; i++)
    {
      uint32_t value = 0;
      ret = bcm2835_framebuffer_surface_read_pixel(
        surface, i * bar_width + bar_width / 2u, surface->height / 2u,
        &value);
      if (ret < 0)
        {
          return cleanup_failure(ret);
        }
      if (value != bars[i])
        {
          return cleanup_failure(-EIO);
        }
      checksum ^= value;
      checksum *= 16777619u;
    }

  local.bus_address = info.bus_address;
  local.size_bytes = info.size_bytes;
  local.pitch_bytes = info.pitch_bytes;
  local.width = surface->width;
  local.height = surface->height;
  local.sample_checksum = checksum;
  *result = local;
  return 0;
}

int raspi4b_framebuffer_selftest_stop(void)
{
  return raspi4b_framebuffer_session_recover_close(&g_session);
}
