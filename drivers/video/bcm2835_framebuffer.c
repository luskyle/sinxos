/****************************************************************************
 * drivers/video/bcm2835_framebuffer.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "drivers/mailbox/bcm2835_mailbox.h"
#include "bcm2835_framebuffer.h"

#define SET_PHYSICAL_WH  0x00048003u
#define SET_VIRTUAL_WH   0x00048004u
#define SET_DEPTH        0x00048005u
#define SET_PIXEL_ORDER  0x00048006u
#define SET_ALPHA_MODE   0x00048007u
#define ALLOCATE_BUFFER  0x00040001u
#define GET_PITCH        0x00040008u
#define GET_VIRT_OFFSET  0x00040009u
#define RELEASE_BUFFER   0x00048001u
#define BLANK_SCREEN     0x00040002u

static bool power_of_two(uint32_t value)
{
  return value && (value & (value - 1u)) == 0;
}

static int normalize_dma_address(uint32_t address, uint32_t *result)
{
  uint32_t physical;

  /* The firmware property interface has returned physical addresses and
   * VideoCore aliases using either the 0x40000000 or 0xc0000000 prefix.
   * Convert all accepted forms to the Raspberry Pi 4 peripheral DMA alias.
   * A 0x80000000-prefixed address is not an allocation result.
   */

  if (address == 0 || (address & 0xc0000000u) == 0x80000000u ||
      result == NULL)
    {
      return -EIO;
    }

  physical = address & 0x3fffffffu;
  if (physical == 0)
    {
      return -EIO;
    }

  *result = 0xc0000000u | physical;
  return 0;
}

int bcm2835_framebuffer_validate(
    const struct bcm2835_framebuffer_config_s *config)
{
  if (config == NULL ||
      !config->physical_width ||
      config->physical_width > BCM2835_FRAMEBUFFER_MAX_DIMENSION ||
      !config->physical_height ||
      config->physical_height > BCM2835_FRAMEBUFFER_MAX_DIMENSION ||
      config->virtual_width < config->physical_width ||
      config->virtual_height < config->physical_height ||
      config->virtual_width > BCM2835_FRAMEBUFFER_MAX_DIMENSION ||
      config->virtual_height > BCM2835_FRAMEBUFFER_MAX_DIMENSION ||
      (config->pixel_order != BCM2835_FRAMEBUFFER_BGR &&
       config->pixel_order != BCM2835_FRAMEBUFFER_RGB) ||
      (config->alpha_mode != BCM2835_FRAMEBUFFER_ALPHA_ENABLED &&
       config->alpha_mode != BCM2835_FRAMEBUFFER_ALPHA_REVERSED &&
       config->alpha_mode != BCM2835_FRAMEBUFFER_ALPHA_IGNORED) ||
      config->alignment < 16 || config->alignment > 65536 ||
      !power_of_two(config->alignment) || !config->maximum_bytes)
    {
      return -EINVAL;
    }
  uint64_t minimum = (uint64_t)config->virtual_width *
                     config->virtual_height * BCM2835_FRAMEBUFFER_DEPTH / 8u;
  if (minimum > config->maximum_bytes)
    {
      return -ERANGE;
    }
  return 0;
}

int bcm2835_framebuffer_validate_info(
  const struct bcm2835_framebuffer_config_s *config,
  const struct bcm2835_framebuffer_info_s *info)
{
  int ret;

  ret = bcm2835_framebuffer_validate(config);
  if (ret < 0 || info == NULL ||
      (const void *)config == (const void *)info)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  uint64_t minimum = (uint64_t)config->virtual_width *
                     config->virtual_height * BCM2835_FRAMEBUFFER_DEPTH / 8u;
  if (!info->bus_address || !info->size_bytes ||
      info->size_bytes > config->maximum_bytes ||
      info->alignment != config->alignment ||
      (info->bus_address & (config->alignment - 1u)) != 0 ||
      (uint64_t)info->bus_address + info->size_bytes >
        (UINT64_C(1) << 32) ||
      info->size_bytes < minimum ||
      info->physical_width != config->physical_width ||
      info->physical_height != config->physical_height ||
      info->virtual_width != config->virtual_width ||
      info->virtual_height != config->virtual_height ||
      info->depth != BCM2835_FRAMEBUFFER_DEPTH ||
      info->pixel_order != config->pixel_order ||
      info->alpha_mode != config->alpha_mode ||
      info->pitch_bytes < config->virtual_width * 4u ||
      (info->pitch_bytes & 3u) != 0 || info->virtual_offset_x ||
      info->virtual_offset_y ||
      (uint64_t)info->pitch_bytes * config->virtual_height >
        info->size_bytes)
    {
      return -EINVAL;
    }

  return 0;
}

int bcm2835_framebuffer_configure(uintptr_t mailbox_base,
                                  uint32_t mailbox_bus_address,
                                  const struct bcm2835_framebuffer_config_s *config,
                                  struct bcm2835_framebuffer_info_s *info)
{
  return bcm2835_framebuffer_configure_detailed(mailbox_base,
                                                 mailbox_bus_address,
                                                 config, info, NULL);
}

int bcm2835_framebuffer_configure_detailed(
  uintptr_t mailbox_base, uint32_t mailbox_bus_address,
  const struct bcm2835_framebuffer_config_s *config,
  struct bcm2835_framebuffer_info_s *info,
  struct bcm2835_framebuffer_diagnostic_s *diagnostic)
{
  if (info == NULL || (const void *)config == (const void *)info)
    {
      return -EINVAL;
    }
  if (diagnostic != NULL)
    {
      memset(diagnostic, 0, sizeof(*diagnostic));
    }
  int ret = bcm2835_framebuffer_validate(config);
  if (ret < 0)
    {
      if (diagnostic != NULL)
        {
          diagnostic->configure_error = ret;
        }
      return ret;
    }
  uint32_t physical[2] =
    {config->physical_width, config->physical_height};
  uint32_t virtual[2] =
    {config->virtual_width, config->virtual_height};
  uint32_t depth = BCM2835_FRAMEBUFFER_DEPTH;
  uint32_t order = config->pixel_order;
  uint32_t alpha = config->alpha_mode;
  uint32_t allocation[2] = {config->alignment, 0};
  struct bcm2835_mailbox_tag_s tags[6] =
  {
    {SET_PHYSICAL_WH, physical, 2, 0},
    {SET_VIRTUAL_WH, virtual, 2, 0},
    {SET_DEPTH, &depth, 1, 0},
    {SET_PIXEL_ORDER, &order, 1, 0},
    {SET_ALPHA_MODE, &alpha, 1, 0},
    {ALLOCATE_BUFFER, allocation, 2, 0}
  };
  ret = bcm2835_mailbox_properties_detailed(
    mailbox_base, mailbox_bus_address, tags, 6,
    diagnostic != NULL ? &diagnostic->configure : NULL);
  if (diagnostic != NULL)
    {
      diagnostic->configure_error = ret;
      diagnostic->configure_response_received =
        diagnostic->configure.response_received;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (diagnostic != NULL)
    {
      diagnostic->raw_allocate_address = allocation[0];
      diagnostic->raw_allocation_size = allocation[1];
    }
  if (tags[0].response_words != 2 || tags[1].response_words != 2 ||
      tags[2].response_words != 1 || tags[3].response_words != 1 ||
      tags[4].response_words != 1 || tags[5].response_words != 2 ||
      physical[0] != config->physical_width ||
      physical[1] != config->physical_height ||
      virtual[0] != config->virtual_width ||
      virtual[1] != config->virtual_height ||
      depth != BCM2835_FRAMEBUFFER_DEPTH || order != config->pixel_order ||
      alpha != config->alpha_mode)
    {
      if (diagnostic != NULL)
        {
          diagnostic->allocation_error = -EIO;
        }
      return -EIO;
    }
  uint32_t pitch = 0;
  uint32_t offset[2] = {0, 0};
  struct bcm2835_mailbox_tag_s geometry[2] =
  {
    {GET_PITCH, &pitch, 1, 0},
    {GET_VIRT_OFFSET, offset, 2, 0}
  };
  ret = bcm2835_mailbox_properties_detailed(
    mailbox_base, mailbox_bus_address, geometry, 2,
    diagnostic != NULL ? &diagnostic->geometry : NULL);
  if (diagnostic != NULL)
    {
      diagnostic->geometry_error = ret;
      diagnostic->geometry_response_received =
        diagnostic->geometry.response_received;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (geometry[0].response_words != 1 || geometry[1].response_words != 2)
    {
      if (diagnostic != NULL)
        {
          diagnostic->geometry_error = -EIO;
        }
      return -EIO;
    }

  uint32_t bus_address;

  if (normalize_dma_address(allocation[0], &bus_address) < 0)
    {
      if (diagnostic != NULL)
        {
          diagnostic->normalize_error = -EIO;
        }
      return -EIO;
    }

  struct bcm2835_framebuffer_info_s result =
  {
    .bus_address = bus_address, .size_bytes = allocation[1],
    .pitch_bytes = pitch,
    .physical_width = physical[0], .physical_height = physical[1],
    .virtual_width = virtual[0], .virtual_height = virtual[1],
    .depth = depth, .pixel_order = order, .alpha_mode = alpha,
    .virtual_offset_x = offset[0], .virtual_offset_y = offset[1],
    .alignment = config->alignment
  };
  if (diagnostic != NULL)
    {
      diagnostic->info = result;
    }
  if (bcm2835_framebuffer_validate_info(config, &result) < 0)
    {
      if (diagnostic != NULL)
        {
          diagnostic->validate_error = -EIO;
        }
      return -EIO;
    }
  *info = result;
  return 0;
}

int bcm2835_framebuffer_release(uintptr_t mailbox_base,
                                uint32_t mailbox_bus_address)
{
  return bcm2835_framebuffer_release_detailed(mailbox_base,
                                               mailbox_bus_address,
                                               NULL);
}

int bcm2835_framebuffer_release_detailed(
  uintptr_t mailbox_base, uint32_t mailbox_bus_address,
  struct bcm2835_mailbox_diagnostic_s *diagnostic)
{
  struct bcm2835_mailbox_tag_s tag =
    {.tag = RELEASE_BUFFER, .value = NULL, .value_words = 0,
     .response_words = 0};
  int ret = bcm2835_mailbox_properties_detailed(
    mailbox_base, mailbox_bus_address, &tag, 1, diagnostic);
  if (ret < 0)
    {
      return ret;
    }

  /* Some firmware accepts the zero-length release with a response size of
   * zero even though it omits the usual success bit. The transaction has
   * already checked the tag, lengths, message size and terminator.
   */
  return tag.response_words == 0 ? 0 : -EIO;
}

int bcm2835_framebuffer_blank(uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address, bool blank)
{
  uint32_t state = blank ? 1u : 0u;
  unsigned int response_words = 0;
  int ret;

  ret = bcm2835_mailbox_property(mailbox_base, mailbox_bus_address,
                                  BLANK_SCREEN, &state, 1u,
                                  &response_words);
  return ret < 0 ? ret :
         response_words == 1u && state == (blank ? 1u : 0u) ? 0 : -EIO;
}
