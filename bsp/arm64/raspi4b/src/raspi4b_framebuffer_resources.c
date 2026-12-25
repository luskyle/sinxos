/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_mailbox.h"
#include "raspi4b_framebuffer_resources.h"

static bool wraps(const void *p, size_t size)
{
  return (uintptr_t)p > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static int boolean_property(const void *fdt, int node, const char *name,
                            bool *present)
{
  int length;
  const void *property = dtb_property(fdt, node, name, &length);

  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? 0 : length;
    }

  if (length != 0)
    {
      return -EINVAL;
    }

  *present = true;
  return 0;
}

static int validate_firmware_path(const void *fdt, int mailbox)
{
  static const char compatible[] = "brcm,bcm2708-fb";
  static const char firmware_compatible[] = "raspberrypi,bcm2835-firmware";
  int fb;
  int firmware;
  int soc;
  int ret;

  soc = dtb_path_offset(fdt, "/soc");
  fb = dtb_path_offset(fdt, "/soc/fb");
  firmware = dtb_next_compatible(fdt, -1, firmware_compatible);
  if (soc < 0 || fb < 0 || dtb_parent(fdt, fb) != soc ||
      dtb_node_available_recursive(fdt, fb) != 1 ||
      dtb_next_compatible(fdt, -1, compatible) != fb ||
      dtb_next_compatible(fdt, fb, compatible) != DTB_ERR_NOTFOUND ||
      firmware < 0 || dtb_parent(fdt, firmware) != soc ||
      dtb_node_available_recursive(fdt, firmware) != 1 ||
      dtb_next_compatible(fdt, firmware, firmware_compatible) !=
        DTB_ERR_NOTFOUND ||
      dtb_property_node(fdt, fb, "firmware") != firmware)
    {
      return -ENODEV;
    }

  /* The Pi 4 firmware node uses mboxes to select the mailbox. The fb node's
   * firmware phandle identifies this firmware node, rather than the mailbox
   * directly. Keep the whole chain explicit so an unrelated node cannot
   * satisfy either link.
   */
  if (dtb_property_node(fdt, firmware, "mboxes") != mailbox)
    {
      return -ENODEV;
    }

  /* The firmware framebuffer has no direct MMIO/DMA or IOMMU binding. This
   * provider maps only memory returned by the already validated mailbox.
   */
  static const char *const unsupported[] =
  {
    "reg", "interrupts", "dmas", "iommus", "iommu-map"
  };
  for (unsigned int i = 0; i < sizeof(unsupported) / sizeof(unsupported[0]);
       i++)
    {
      int length;
      if (dtb_property(fdt, fb, unsupported[i], &length) != NULL)
        {
          return -ENOTSUP;
        }
      if (length != DTB_ERR_NOTFOUND)
        {
          return length < 0 ? length : -EINVAL;
        }
    }

  ret = dtb_property_node(fdt, fb, "firmware");
  return ret == firmware ? 0 : -EINVAL;
}

static int add_region(
  struct raspi4b_framebuffer_platform_resources_s *result,
  unsigned long long address, unsigned long long size,
  uintptr_t heap_start, uintptr_t ram_end)
{
  if (size == 0)
    {
      return 0;
    }

  /* A fixed reservation at or below the initial heap start does not cap the
   * heap in the kernel limiter. Only regions strictly above the heap start
   * and wholly inside the identity-mapped RAM range can be published here.
   */
  if (address <= heap_start || address >= ram_end || address > UINTPTR_MAX ||
      size > SIZE_MAX || size > (unsigned long long)(ram_end - address))
    {
      return 0;
    }

  if (result->reservation_count == RASPI4B_FRAMEBUFFER_MAX_RESERVATIONS)
    {
      return -E2BIG;
    }

  struct raspi4b_framebuffer_reserved_region_s *region =
    &result->reservations[result->reservation_count++];
  region->physical = (uintptr_t)address;
  region->size = (size_t)size;
  return 0;
}

static int collect_reserved_memory(
  const void *fdt,
  struct raspi4b_framebuffer_platform_resources_s *result)
{
  int parent;
  int node;
  int ret;
  int length;
  const void *ranges;

  parent = dtb_path_offset(fdt, "/reserved-memory");
  if (parent == DTB_ERR_NOTFOUND)
    {
      return -ENODEV;
    }
  if (parent < 0 || dtb_node_available_recursive(fdt, parent) != 1 ||
      dtb_address_cells(fdt, parent) != dtb_address_cells(fdt, 0) ||
      dtb_size_cells(fdt, parent) != dtb_size_cells(fdt, 0))
    {
      return parent < 0 ? parent : -EINVAL;
    }

  ranges = dtb_property(fdt, parent, "ranges", &length);
  if (ranges == NULL || length != 0)
    {
      return -EINVAL;
    }

  for (node = dtb_first_child(fdt, parent); node >= 0;
       node = dtb_next_child(fdt, node))
    {
      bool reusable = false;
      bool no_map = false;
      const void *compatible;
      const void *reg;
      unsigned int index;

      ret = dtb_node_available_recursive(fdt, node);
      if (ret < 0)
        {
          return ret;
        }
      if (ret == 0)
        {
          continue;
        }

      compatible = dtb_property(fdt, node, "compatible", &length);
      if (compatible == NULL)
        {
          if (length == DTB_ERR_NOTFOUND)
            {
              continue;
            }
          return length;
        }
      if (length <= 0 ||
          memchr(compatible, '\0', (size_t)length) !=
            (const char *)compatible + length - 1)
        {
          return -EINVAL;
        }
      if (length != (int)sizeof("framebuffer") ||
          memcmp(compatible, "framebuffer", sizeof("framebuffer")) != 0)
        {
          continue;
        }

      ret = boolean_property(fdt, node, "reusable", &reusable);
      if (ret == 0)
        {
          ret = boolean_property(fdt, node, "no-map", &no_map);
        }
      if (ret < 0)
        {
          return ret;
        }
      if (reusable || no_map)
        {
          continue;
        }

      reg = dtb_property(fdt, node, "reg", &length);
      if (reg == NULL)
        {
          if (length != DTB_ERR_NOTFOUND)
            {
              return length;
            }

          if (dtb_property(fdt, node, "size", &length) != NULL &&
              length != dtb_size_cells(fdt, parent) * 4)
            {
              return -EINVAL;
            }
          if (length < 0 && length != DTB_ERR_NOTFOUND)
            {
              return length;
            }
          continue;
        }

      for (index = 0; ; index++)
        {
          unsigned long long address;
          unsigned long long size;

          ret = dtb_translate_reg(fdt, node, index, &address, &size);
          if (ret == DTB_ERR_NOTFOUND && index > 0)
            {
              break;
            }
          if (ret < 0)
            {
              return ret;
            }

          ret = add_region(result, address, size, result->heap_start,
                           result->ram_end);
          if (ret < 0)
            {
              return ret;
            }
        }
    }

  return node == DTB_ERR_NOTFOUND ? 0 : node;
}

int raspi4b_framebuffer_path_resources(const void *fdt, unsigned int fdt_size,
                                      uintptr_t mailbox_buffer,
                                      uintptr_t *mailbox_base,
                                      uint32_t *mailbox_bus_address)
{
  int mailbox;
  int ret;

  if (fdt == NULL || mailbox_base == NULL || mailbox_bus_address == NULL ||
      wraps(fdt, fdt_size))
    {
      return -EINVAL;
    }

  ret = dtb_check(fdt, fdt_size);
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi4b_mailbox_resources(fdt, fdt_size, mailbox_buffer,
                                  mailbox_base, mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  mailbox = dtb_next_compatible(fdt, -1, "brcm,bcm2835-mbox");
  return validate_firmware_path(fdt, mailbox);
}

int raspi4b_framebuffer_resources(
  const struct raspi4b_framebuffer_platform_config_s *config,
  struct raspi4b_framebuffer_platform_resources_s *resources)
{
  struct raspi4b_framebuffer_platform_resources_s result;
  int ret;

  if (config == NULL || resources == NULL || config->fdt == NULL ||
      wraps(config->fdt, config->fdt_size) ||
      wraps(config, sizeof(*config)) || wraps(resources, sizeof(*resources)) ||
      overlaps(config, sizeof(*config), resources, sizeof(*resources)) ||
      overlaps(resources, sizeof(*resources), config->fdt, config->fdt_size) ||
      config->ram_start >= config->ram_end ||
      config->heap_start <= config->ram_start ||
      config->heap_start >= config->ram_end)
    {
      return -EINVAL;
    }

  memset(&result, 0, sizeof(result));
  result.heap_start = config->heap_start;
  result.ram_start = config->ram_start;
  result.ram_end = config->ram_end;
  ret = raspi4b_framebuffer_path_resources(config->fdt, config->fdt_size,
                                           config->mailbox_buffer,
                                           &result.mailbox_base,
                                           &result.mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = collect_reserved_memory(config->fdt, &result);
  if (ret < 0)
    {
      return ret;
    }
  if (result.reservation_count == 0)
    {
      return -ENODEV;
    }

  *resources = result;
  return 0;
}
