/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hvs_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_hvs_resources.h"

#define HVS_PATH          "/soc/hvs@7e400000"
#define HVS_COMPATIBLE    "brcm,bcm2711-hvs"
#define HVS_CPU_BASE      UINT32_C(0xfe400000)
#define HVS_WINDOW_SIZE   UINT32_C(0x8000)
#define HVS_IRQ           129u
#define CLOCK_PATH        "/soc/firmware/clocks"
#define CLOCK_COMPATIBLE  "raspberrypi,firmware-clocks"

static uint32_t hvs_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int hvs_node_compatible(const void *fdt, int node,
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

static int hvs_u32_property(const void *fdt, int node, const char *name,
                            uint32_t *value)
{
  const unsigned char *property;
  int length;

  property = dtb_property(fdt, node, name, &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }
  if (length != 4)
    {
      return -EINVAL;
    }
  *value = hvs_be32(property);
  return 0;
}

static bool hvs_name_is(const void *fdt, int node, const char *name)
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

static int hvs_validate_board(const void *fdt)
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
      !hvs_name_is(fdt, soc, "soc") ||
      hvs_node_compatible(fdt, soc, "simple-bus") != 1 ||
      dtb_node_available_recursive(fdt, soc) != 1 ||
      dtb_address_cells(fdt, soc) != 1 ||
      dtb_size_cells(fdt, soc) != 1)
    {
      return -EINVAL;
    }
  return 0;
}

static int hvs_locate(const void *fdt, int *node, bool *active)
{
  int actual = dtb_path_offset(fdt, HVS_PATH);
  int match = -1;
  int ret;
  int found = 0;

  while ((match = dtb_next_compatible(fdt, match, HVS_COMPATIBLE)) >= 0)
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

static int hvs_clock_provider(const void *fdt, int *provider)
{
  uint32_t cells;
  int first;
  int ret;

  first = dtb_next_compatible(fdt, -1, CLOCK_COMPATIBLE);
  if (first < 0)
    {
      return first == DTB_ERR_NOTFOUND ? -ENODEV : first;
    }
  if (dtb_next_compatible(fdt, first, CLOCK_COMPATIBLE) !=
        DTB_ERR_NOTFOUND ||
      first != dtb_path_offset(fdt, CLOCK_PATH))
    {
      return -EINVAL;
    }
  ret = dtb_node_available_recursive(fdt, first);
  if (ret != 1)
    {
      return ret < 0 ? ret : -ENODEV;
    }
  ret = hvs_u32_property(fdt, first, "#clock-cells", &cells);
  if (ret < 0)
    {
      return ret;
    }
  if (cells != 1u)
    {
      return -EINVAL;
    }
  *provider = first;
  return 0;
}

static int hvs_validate_interrupt(const void *fdt, int node)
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
  if (ret < 0 || irq != HVS_IRQ || flags != 4u ||
      dtb_gicv2_interrupt(fdt, node, 1, &irq, &flags) !=
        DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  return 0;
}

static int hvs_validate_clock(const void *fdt, int node)
{
  const unsigned char *property;
  int provider;
  int length;
  int ret;

  ret = hvs_clock_provider(fdt, &provider);
  if (ret < 0)
    {
      return ret;
    }
  property = dtb_property(fdt, node, "clocks", &length);
  if (property == NULL || length != 8 ||
      dtb_phandle_node(fdt, hvs_be32(property)) != provider ||
      hvs_be32(property + 4u) != RASPI4B_HVS_CORE_CLOCK)
    {
      return -EINVAL;
    }
  property = dtb_property(fdt, node, "clock-names", &length);
  if (property != NULL || length != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  property = dtb_property(fdt, node, "power-domains", &length);
  if (property != NULL || length != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  return 0;
}

static int hvs_validate(const void *fdt, int node,
                        struct raspi4b_hvs_resources_s *result)
{
  unsigned long long address;
  unsigned long long size;
  int ret;

  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0 || address != HVS_CPU_BASE || size != HVS_WINDOW_SIZE ||
      dtb_reg(fdt, node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = hvs_validate_interrupt(fdt, node);
  if (ret == 0)
    {
      ret = hvs_validate_clock(fdt, node);
    }
  if (ret < 0)
    {
      return ret;
    }

  memset(result, 0, sizeof(*result));
  result->present = true;
  result->active = true;
  result->node = node;
  result->base = HVS_CPU_BASE;
  result->size = HVS_WINDOW_SIZE;
  result->irq = HVS_IRQ;
  result->core_clock = RASPI4B_HVS_CORE_CLOCK;
  return 0;
}

int raspi4b_hvs_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_hvs_resources_s *resources)
{
  struct raspi4b_hvs_resources_s result;
  int node;
  bool active;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  ret = hvs_validate_board(fdt);
  if (ret < 0)
    {
      return ret;
    }
  ret = hvs_locate(fdt, &node, &active);
  if (ret < 0)
    {
      return ret;
    }

  memset(&result, 0, sizeof(result));
  if (node != DTB_ERR_NOTFOUND)
    {
      result.present = true;
      result.active = active;
      result.node = node;
      if (active)
        {
          ret = hvs_validate(fdt, node, &result);
          if (ret < 0)
            {
              return ret;
            }
        }
    }

  *resources = result;
  return 0;
}
