/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_bus.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_framebuffer_bus.h"

static int normal(int ret) { return ret > 0 ? -EIO : ret; }
static bool valid(struct raspi4b_framebuffer_bus_s *bus)
{ return bus != NULL && bus->identity == bus; }
static bool wraps(const void *p, size_t size)
{ return (uintptr_t)p > UINTPTR_MAX - size; }
static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static int close_resources(struct raspi4b_framebuffer_bus_s *bus)
{
  int ret;
  bus->ready = false;
  if (bus->surface.active)
    {
      ret = normal(bcm2835_framebuffer_surface_uninitialize(&bus->surface));
      if (ret < 0)
        {
          return ret;
        }
    }
  if (bus->firmware_active)
    {
      ret = normal(bcm2835_framebuffer_release(bus->mailbox_base,
                                               bus->mailbox_bus_address));
      if (ret < 0)
        {
          return ret;
        }
      bus->firmware_active = false;
    }
  if (bus->mapped)
    {
      ret = normal(bus->platform.unmap(bus->platform.context, &bus->info,
                                       bus->memory));
      if (ret < 0)
        {
          return ret;
        }
      bus->mapped = false;
      bus->memory = NULL;
    }
  if (bus->display_started)
    {
      ret = normal(bus->platform.release_display(bus->platform.context));
      if (ret < 0)
        {
          return ret;
        }
      bus->display_started = false;
    }
  return 0;
}

static int close_bus(struct raspi4b_framebuffer_bus_s *bus, bool recover)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(bus))
    {
      return -ENODEV;
    }
  if (bus->fault && !recover)
    {
      return -EUCLEAN;
    }
  int ret = close_resources(bus);
  if (ret < 0)
    {
      bus->cleanup_error = ret;
      bus->fault = true;
      return -EUCLEAN;
    }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

int raspi4b_framebuffer_close(struct raspi4b_framebuffer_bus_s *bus)
{
  return close_bus(bus, false);
}

int raspi4b_framebuffer_recover_close(struct raspi4b_framebuffer_bus_s *bus)
{
  return close_bus(bus, true);
}

int raspi4b_framebuffer_get_surface(struct raspi4b_framebuffer_bus_s *bus,
                                    struct bcm2835_framebuffer_surface_s **surface)
{
  if (!valid(bus) || surface == NULL ||
      overlaps(surface, sizeof(*surface), bus, sizeof(*bus)))
    {
      return -EINVAL;
    }
  if (bus->fault)
    {
      return -EUCLEAN;
    }
  if (!bus->ready || !bus->surface.active)
    {
      return -ENODEV;
    }
  *surface = &bus->surface;
  return 0;
}

int raspi4b_framebuffer_get_info(struct raspi4b_framebuffer_bus_s *bus,
                                 struct bcm2835_framebuffer_info_s *info)
{
  if (!valid(bus) || info == NULL ||
      overlaps(info, sizeof(*info), bus, sizeof(*bus)))
    {
      return -EINVAL;
    }
  if (bus->fault)
    {
      return -EUCLEAN;
    }
  if (!bus->ready)
    {
      return -ENODEV;
    }
  *info = bus->info;
  return 0;
}

static int open_bus(struct raspi4b_framebuffer_bus_s *bus,
                    const struct raspi4b_framebuffer_bus_config_s *c,
                    const struct bcm2835_framebuffer_info_s *existing)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (bus == NULL || c == NULL || wraps(c, sizeof(*c)) ||
      overlaps(c, sizeof(*c), bus, sizeof(*bus)))
    {
      return -EINVAL;
    }
  if (bus->identity != NULL)
    {
      return -EBUSY;
    }
  if (c->platform.acquire_display == NULL || c->platform.map == NULL ||
      c->platform.unmap == NULL || c->platform.release_display == NULL)
    {
      return -EINVAL;
    }
  if ((existing != NULL) != c->adopt_existing ||
      (existing != NULL && (wraps(existing, sizeof(*existing)) ||
       overlaps(existing, sizeof(*existing), bus, sizeof(*bus)) ||
       overlaps(existing, sizeof(*existing), c, sizeof(*c)))))
    {
      return -EINVAL;
    }
  int ret = existing != NULL ?
            bcm2835_framebuffer_validate_info(&c->framebuffer, existing) :
            bcm2835_framebuffer_validate(&c->framebuffer);
  if (ret < 0)
    {
      return ret;
    }

  bus->identity = bus;
  bus->platform = c->platform;
  bus->mailbox_base = c->mailbox_base;
  bus->mailbox_bus_address = c->mailbox_bus_address;
  bus->display_started = true;
  ret = normal(bus->platform.acquire_display(bus->platform.context,
                                             &c->framebuffer,
                                             existing != NULL));
  if (ret == 0)
    {
      bus->firmware_active = true; /* Includes conservative configure failure. */
      if (existing != NULL)
        {
          bus->info = *existing;
        }
      else
        {
          ret = normal(bcm2835_framebuffer_configure(bus->mailbox_base,
                                                     bus->mailbox_bus_address,
                                                     &c->framebuffer, &bus->info));
        }
    }
  if (ret == 0)
    {
      uint8_t *memory = NULL;
      struct bcm2835_framebuffer_flush_s flush = {0};
      int cleanup = normal(bus->platform.map(bus->platform.context,
                                             &bus->info, &memory, &flush));
      bus->memory = memory;
      bus->mapped = memory != NULL;
      if (cleanup < 0)
        {
          ret = cleanup;
        }
      else if (memory == NULL || flush.flush == NULL)
        {
          ret = -EINVAL;
        }
      else
        {
          ret = normal(bcm2835_framebuffer_surface_initialize(
            &bus->surface, &bus->info, memory, bus->info.size_bytes, &flush));
        }
    }
  if (ret == 0)
    {
      bus->ready = true;
      return 0;
    }

  bus->error = ret;
  int cleanup = close_resources(bus);
  if (cleanup < 0)
    {
      bus->cleanup_error = cleanup;
      bus->fault = true;
      return -EUCLEAN;
    }
  memset(bus, 0, sizeof(*bus));
  return ret;
}

int raspi4b_framebuffer_open(struct raspi4b_framebuffer_bus_s *bus,
                             const struct raspi4b_framebuffer_bus_config_s *config)
{
  return open_bus(bus, config, NULL);
}

int raspi4b_framebuffer_adopt(struct raspi4b_framebuffer_bus_s *bus,
                              const struct raspi4b_framebuffer_bus_config_s *config,
                              const struct bcm2835_framebuffer_info_s *existing)
{
  if (existing == NULL)
    {
      return -EINVAL;
    }
  return open_bus(bus, config, existing);
}
