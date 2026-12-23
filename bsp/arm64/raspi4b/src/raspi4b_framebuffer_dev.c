/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_framebuffer_dev.h"

static struct raspi4b_framebuffer_dev_s g_framebuffer_dev;

static bool valid(const struct raspi4b_framebuffer_dev_s *dev)
{
  return dev != NULL && dev->identity == dev;
}

static int framebuffer_dev_blank(void *context, bool blank)
{
  struct raspi4b_framebuffer_dev_s *dev = context;

  return valid(dev) ?
         raspi4b_framebuffer_session_blank(&dev->session, blank) : -ENODEV;
}

int raspi4b_framebuffer_dev_register(
  struct raspi4b_framebuffer_dev_s *dev, const char *path)
{
  struct bcm2835_framebuffer_surface_s *surface;
  struct bcm2835_framebuffer_info_s info;
  uint64_t physical;
  int ret;

  if (dev == NULL || path == NULL)
    {
      return -EINVAL;
    }
  if (dev->identity != NULL)
    {
      return -EBUSY;
    }

  memset(dev, 0, sizeof(*dev));
  ret = raspi4b_framebuffer_session_initialize(&dev->session, NULL);
  if (ret < 0)
    {
      if (dev->session.identity != NULL)
        {
          dev->identity = dev;
        }
      return ret;
    }
  dev->identity = dev;
  ret = raspi4b_framebuffer_session_get_surface(&dev->session, &surface);
  if (ret == 0)
    {
      ret = raspi4b_framebuffer_session_get_info(&dev->session, &info);
    }
  if (ret < 0)
    {
      goto fail_session;
    }
  if (info.bus_address < RASPI4B_FRAMEBUFFER_DMA_BASE)
    {
      ret = -ENOTSUP;
      goto fail_session;
    }
  physical = (uint64_t)info.bus_address - RASPI4B_FRAMEBUFFER_DMA_BASE;
  if (physical == 0 || (uintptr_t)physical != (uintptr_t)surface->memory)
    {
      ret = -ENOTSUP;
      goto fail_session;
    }

  dev->control.blank = framebuffer_dev_blank;
  dev->control.context = dev;
  ret = bcm2835_framebuffer_dev_register(
    &dev->device, path, surface, (uintptr_t)physical, &dev->control);
  if (ret < 0)
    {
      goto fail_session;
    }
  dev->published = true;
  return 0;

fail_session:
  {
    int cleanup = raspi4b_framebuffer_session_recover_close(&dev->session);
    if (cleanup == 0)
      {
        memset(dev, 0, sizeof(*dev));
      }
    return cleanup < 0 ? -EUCLEAN : ret;
  }
}

int raspi4b_framebuffer_dev_attach(
  struct raspi4b_framebuffer_dev_s *dev, const char *path,
  struct raspi4b_framebuffer_session_s *session)
{
  struct bcm2835_framebuffer_surface_s *surface;
  struct bcm2835_framebuffer_info_s info;
  uint64_t physical;
  int ret;

  if (dev == NULL || path == NULL || session == NULL ||
      session->identity != session)
    {
      return -EINVAL;
    }
  if (dev->identity != NULL)
    {
      return -EBUSY;
    }
  ret = raspi4b_framebuffer_session_get_surface(session, &surface);
  if (ret == 0)
    {
      ret = raspi4b_framebuffer_session_get_info(session, &info);
    }
  if (ret < 0)
    {
      return ret;
    }
  if (info.bus_address < RASPI4B_FRAMEBUFFER_DMA_BASE)
    {
      return -ENOTSUP;
    }
  physical = (uint64_t)info.bus_address - RASPI4B_FRAMEBUFFER_DMA_BASE;
  if (physical == 0 || (uintptr_t)physical != (uintptr_t)surface->memory)
    {
      return -ENOTSUP;
    }

  memset(dev, 0, sizeof(*dev));
  dev->control.blank = NULL;
  ret = bcm2835_framebuffer_dev_register(
    &dev->device, path, surface, (uintptr_t)physical, NULL);
  if (ret < 0)
    {
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  dev->identity = dev;
  dev->published = true;
  dev->attached = true;
  return 0;
}

int raspi4b_framebuffer_dev_unregister(
  struct raspi4b_framebuffer_dev_s *dev)
{
  int ret;

  if (!valid(dev))
    {
      return -ENODEV;
    }
  if (dev->published)
    {
      ret = bcm2835_framebuffer_dev_unregister(&dev->device);
      if (ret < 0)
        {
          return ret;
        }
      dev->published = false;
    }

  if (dev->attached)
    {
      memset(dev, 0, sizeof(*dev));
      return 0;
    }
  ret = raspi4b_framebuffer_session_recover_close(&dev->session);
  if (ret < 0)
    {
      return ret;
    }
  memset(dev, 0, sizeof(*dev));
  return 0;
}

int raspi4b_framebuffer_dev_initialize(void)
{
  return raspi4b_framebuffer_dev_register(&g_framebuffer_dev, "/dev/fb0");
}

int raspi4b_framebuffer_dev_shutdown(void)
{
  return raspi4b_framebuffer_dev_unregister(&g_framebuffer_dev);
}
