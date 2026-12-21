/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_platform.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/cache.h"
#include "sinxos/string.h"

#include "raspi4b_framebuffer_platform.h"

static struct raspi4b_framebuffer_provider_s *g_owner;

static bool valid(const struct raspi4b_framebuffer_provider_s *platform)
{
  return platform != NULL && platform->identity == platform;
}

static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static bool reserved(const struct raspi4b_framebuffer_provider_s *platform,
                     uint64_t physical, size_t size)
{
  const struct raspi4b_framebuffer_platform_resources_s *r =
    &platform->resources;

  for (unsigned int i = 0; i < r->reservation_count; i++)
    {
      uint64_t base = r->reservations[i].physical;
      uint64_t bytes = r->reservations[i].size;
      if (physical >= base && physical - base <= bytes &&
          size <= bytes - (physical - base))
        {
          return true;
        }
    }

  return false;
}

static void platform_flush(void *context, uintptr_t start, size_t length)
{
  struct raspi4b_framebuffer_provider_s *platform = context;
  uintptr_t end;

  if (!valid(platform) || !platform->owned || !platform->mapped ||
      length == 0 || start < platform->mapped_physical ||
      start - platform->mapped_physical > platform->mapped_bytes ||
      length > platform->mapped_bytes - (start - platform->mapped_physical) ||
      start > UINTPTR_MAX - length)
    {
      return;
    }

  end = start + length;
  up_clean_dcache(start, end);
}

static int platform_acquire(void *context,
                            const struct bcm2835_framebuffer_config_s *config)
{
  struct raspi4b_framebuffer_provider_s *platform = context;

  if (!valid(platform))
    {
      return -ENODEV;
    }
  if (config == NULL)
    {
      return -EINVAL;
    }
  if (g_owner != NULL)
    {
      return -EBUSY;
    }

  g_owner = platform;
  platform->owned = true;
  return 0;
}

static int platform_map(void *context,
                        const struct bcm2835_framebuffer_info_s *info,
                        uint8_t **memory,
                        struct bcm2835_framebuffer_flush_s *flush)
{
  struct raspi4b_framebuffer_provider_s *platform = context;
  const struct raspi4b_framebuffer_platform_resources_s *r;
  uint64_t physical;
  size_t line_size;

  if (!valid(platform))
    {
      return -ENODEV;
    }
  if (info == NULL || memory == NULL || flush == NULL ||
      !platform->owned || platform->mapped || info->size_bytes == 0)
    {
      return -EINVAL;
    }
  if (info->bus_address < RASPI4B_FRAMEBUFFER_DMA_BASE ||
      info->alignment == 0 ||
      (info->alignment & (info->alignment - 1u)) != 0)
    {
      return -EINVAL;
    }

  physical = (uint64_t)info->bus_address - RASPI4B_FRAMEBUFFER_DMA_BASE;
  r = &platform->resources;
  if (physical < r->ram_start || physical >= r->ram_end ||
      info->size_bytes > r->ram_end - physical)
    {
      return -ERANGE;
    }
  if ((physical & (info->alignment - 1u)) != 0 ||
      physical > UINTPTR_MAX)
    {
      return -EINVAL;
    }
  if (!reserved(platform, physical, info->size_bytes))
    {
      return -ENODEV;
    }
  line_size = up_get_dcache_linesize();
  if (line_size == 0 || (line_size & (line_size - 1u)) != 0)
    {
      return -ENOTSUP;
    }

  platform->mapped_physical = (uintptr_t)physical;
  platform->mapped_bytes = info->size_bytes;
  platform->mapped_bus_address = info->bus_address;
  platform->mapped = true;
  *memory = (uint8_t *)platform->mapped_physical;
  flush->flush = platform_flush;
  flush->context = platform;
  return 0;
}

static int platform_unmap(void *context,
                         const struct bcm2835_framebuffer_info_s *info,
                         uint8_t *memory)
{
  struct raspi4b_framebuffer_provider_s *platform = context;

  if (!valid(platform) || info == NULL || !platform->owned)
    {
      return -ENODEV;
    }
  if (!platform->mapped || memory != (uint8_t *)platform->mapped_physical ||
      info->bus_address != platform->mapped_bus_address ||
      info->size_bytes != platform->mapped_bytes)
    {
      return -EINVAL;
    }

  platform->mapped = false;
  platform->mapped_bytes = 0;
  platform->mapped_bus_address = 0;
  platform->mapped_physical = 0;
  return 0;
}

static int platform_release(void *context)
{
  struct raspi4b_framebuffer_provider_s *platform = context;

  if (!valid(platform))
    {
      return -ENODEV;
    }
  if (g_owner != platform)
    {
      return 0;
    }
  if (platform->mapped)
    {
      return -EBUSY;
    }

  g_owner = NULL;
  platform->owned = false;
  return 0;
}

int raspi4b_framebuffer_provider_initialize(
  struct raspi4b_framebuffer_provider_s *platform,
  const struct raspi4b_framebuffer_platform_config_s *config)
{
  struct raspi4b_framebuffer_platform_resources_s resources;
  int ret;

  if (platform == NULL || config == NULL ||
      overlaps(platform, sizeof(*platform), config, sizeof(*config)) ||
      overlaps(platform, sizeof(*platform), config->fdt, config->fdt_size))
    {
      return -EINVAL;
    }
  if (platform->identity != NULL)
    {
      return -EBUSY;
    }

  ret = raspi4b_framebuffer_resources(config, &resources);
  if (ret < 0)
    {
      return ret;
    }

  memset(platform, 0, sizeof(*platform));
  platform->identity = platform;
  platform->resources = resources;
  return 0;
}

int raspi4b_framebuffer_provider_prepare_bus(
  struct raspi4b_framebuffer_provider_s *platform,
  const struct bcm2835_framebuffer_config_s *framebuffer,
  struct raspi4b_framebuffer_bus_config_s *config)
{
  int ret;

  if (!valid(platform))
    {
      return -ENODEV;
    }
  if (config == NULL || framebuffer == NULL)
    {
      return -EINVAL;
    }
  if (platform->owned || platform->mapped ||
      overlaps(config, sizeof(*config), platform, sizeof(*platform)) ||
      overlaps(config, sizeof(*config), framebuffer, sizeof(*framebuffer)))
    {
      return -EINVAL;
    }

  ret = bcm2835_framebuffer_validate(framebuffer);
  if (ret < 0)
    {
      return ret;
    }

  *config = (struct raspi4b_framebuffer_bus_config_s)
  {
    .mailbox_base = platform->resources.mailbox_base,
    .mailbox_bus_address = platform->resources.mailbox_bus_address,
    .framebuffer = *framebuffer,
    .platform =
    {
      .acquire_display = platform_acquire,
      .map = platform_map,
      .unmap = platform_unmap,
      .release_display = platform_release,
      .context = platform
    }
  };
  return 0;
}

int raspi4b_framebuffer_provider_uninitialize(
  struct raspi4b_framebuffer_provider_s *platform)
{
  if (!valid(platform))
    {
      return -ENODEV;
    }
  if (platform->owned || platform->mapped || g_owner == platform)
    {
      return -EBUSY;
    }

  memset(platform, 0, sizeof(*platform));
  return 0;
}
