/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pixelvalve_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_pixelvalve_resources.h"

struct pixelvalve_binding_s
{
  const char *path;
  const char *compatible;
  uintptr_t base;
  size_t size;
  unsigned int irq;
  uint8_t hvs_output;
  uint8_t hvs_channels;
  uint16_t fifo_depth;
  uint8_t pixels_per_clock;
};

static const struct pixelvalve_binding_s g_pixelvalve_bindings[] =
{
  {
    "/soc/pixelvalve@7e206000", "brcm,bcm2711-pixelvalve0",
    UINT32_C(0xfe206000), 0x100u, 141u, 0u, 0x01u, 64u, 1u
  },
  {
    "/soc/pixelvalve@7e207000", "brcm,bcm2711-pixelvalve1",
    UINT32_C(0xfe207000), 0x100u, 142u, 3u, 0x07u, 64u, 1u
  },
  {
    "/soc/pixelvalve@7e20a000", "brcm,bcm2711-pixelvalve2",
    UINT32_C(0xfe20a000), 0x100u, 133u, 4u, 0x07u, 256u, 2u
  },
  {
    "/soc/pixelvalve@7ec12000", "brcm,bcm2711-pixelvalve3",
    UINT32_C(0xfec12000), 0x100u, 138u, 1u, 0x02u, 64u, 1u
  },
  {
    "/soc/pixelvalve@7e216000", "brcm,bcm2711-pixelvalve4",
    UINT32_C(0xfe216000), 0x100u, 142u, 5u, 0x07u, 64u, 2u
  }
};

static int pv_node_compatible(const void *fdt, int node,
                              const char *compatible)
{
  int match = -1;

  while ((match = dtb_next_compatible(fdt, match, compatible)) >= 0)
    {
      if (match == node)
        {
          return 1;
        }
    }
  return match == DTB_ERR_NOTFOUND ? 0 : match;
}

static bool pv_name_is(const void *fdt, int node, const char *name)
{
  const char *actual = dtb_node_name(fdt, node);
  size_t length;

  if (actual == NULL)
    {
      return false;
    }
  length = strlen(name);
  return strncmp(actual, name, length) == 0 &&
         (actual[length] == '\0' ||
          (actual[length] == '@' && actual[length + 1] != '\0'));
}

static int pv_validate_board(const void *fdt)
{
  int node;
  int soc;

  node = dtb_next_compatible(fdt, -1, "raspberrypi,4-model-b");
  if (node != 0 ||
      dtb_next_compatible(fdt, node, "raspberrypi,4-model-b") !=
        DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  soc = dtb_path_offset(fdt, "/soc");
  if (soc <= 0 || dtb_parent(fdt, soc) != 0 ||
      !pv_name_is(fdt, soc, "soc") ||
      pv_node_compatible(fdt, soc, "simple-bus") != 1 ||
      dtb_node_available_recursive(fdt, soc) != 1 ||
      dtb_address_cells(fdt, soc) != 1 ||
      dtb_size_cells(fdt, soc) != 1)
    {
      return -EINVAL;
    }
  return 0;
}

static int pv_locate(const void *fdt,
                     const struct pixelvalve_binding_s *binding,
                     int *node, bool *active)
{
  int actual = dtb_path_offset(fdt, binding->path);
  int match = -1;
  int found = 0;
  int ret;

  while ((match = dtb_next_compatible(fdt, match, binding->compatible)) >= 0)
    {
      if (match != actual)
        {
          return -EINVAL;
        }
      found++;
    }
  if (match != DTB_ERR_NOTFOUND)
    {
      return match;
    }
  if (actual != DTB_ERR_NOTFOUND && !found)
    {
      return -EINVAL;
    }
  if (!found)
    {
      *node = DTB_ERR_NOTFOUND;
      *active = false;
      return 0;
    }
  ret = dtb_node_available_recursive(fdt, actual);
  if (ret < 0)
    {
      return ret;
    }
  *node = actual;
  *active = ret == 1;
  return 0;
}

static int pv_validate_interrupt(const void *fdt, int node,
                                 unsigned int expected)
{
  const unsigned char *property;
  unsigned int flags;
  unsigned int irq;
  int length;
  int ret;

  property = dtb_property(fdt, node, "interrupts", &length);
  if (property == NULL || length != 12)
    {
      return -EINVAL;
    }
  ret = dtb_gicv2_interrupt(fdt, node, 0, &irq, &flags);
  if (ret < 0 || irq != expected || flags != 4u ||
      dtb_gicv2_interrupt(fdt, node, 1, &irq, &flags) !=
        DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  return 0;
}

static int pv_require_absent(const void *fdt, int node, const char *property)
{
  int length;

  if (dtb_property(fdt, node, property, &length) != NULL ||
      length != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  return 0;
}

static int pv_validate(const void *fdt, int node,
                       const struct pixelvalve_binding_s *binding,
                       struct raspi4b_pixelvalve_resource_s *result)
{
  unsigned long long address;
  unsigned long long size;
  int ret;

  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0 || address != binding->base || size != binding->size ||
      dtb_reg(fdt, node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = pv_validate_interrupt(fdt, node, binding->irq);
  if (ret == 0)
    {
      ret = pv_require_absent(fdt, node, "clocks");
    }
  if (ret == 0)
    {
      ret = pv_require_absent(fdt, node, "resets");
    }
  if (ret == 0)
    {
      ret = pv_require_absent(fdt, node, "power-domains");
    }
  if (ret < 0)
    {
      return ret;
    }

  memset(result, 0, sizeof(*result));
  result->present = true;
  result->active = true;
  result->node = node;
  result->base = binding->base;
  result->size = binding->size;
  result->irq = binding->irq;
  result->hvs_output = binding->hvs_output;
  result->hvs_channels = binding->hvs_channels;
  result->fifo_depth = binding->fifo_depth;
  result->pixels_per_clock = binding->pixels_per_clock;
  return 0;
}

int raspi4b_pixelvalve_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_pixelvalve_resources_s *resources)
{
  struct raspi4b_pixelvalve_resources_s result;
  unsigned int index;
  int node;
  bool active;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  ret = pv_validate_board(fdt);
  if (ret < 0)
    {
      return ret;
    }
  memset(&result, 0, sizeof(result));
  for (index = 0; index < RASPI4B_PIXELVALVE_COUNT; index++)
    {
      ret = pv_locate(fdt, &g_pixelvalve_bindings[index], &node, &active);
      if (ret < 0)
        {
          return ret;
        }
      if (node != DTB_ERR_NOTFOUND)
        {
          result.port[index].present = true;
          result.port[index].active = active;
          result.port[index].node = node;
          if (active)
            {
              ret = pv_validate(fdt, node, &g_pixelvalve_bindings[index],
                                &result.port[index]);
              if (ret < 0)
                {
                  return ret;
                }
              result.active_count++;
            }
        }
    }
  *resources = result;
  return 0;
}
