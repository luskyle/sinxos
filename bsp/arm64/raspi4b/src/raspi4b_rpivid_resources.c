/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "raspi4b_rpivid_resources.h"

#define RPIVID_NODE_PATH   "/scb/codec@7eb10000"
#define RPIVID_CLOCK_PATH  "/soc/firmware/clocks"

static uint32_t rpivid_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int rpivid_u32_property(const void *fdt, int node, const char *name,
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
  *value = rpivid_be32(property);
  return 0;
}

static int rpivid_node_compatible(const void *fdt, int node,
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

int raspi4b_rpivid_resources_discover(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_rpivid_resources_s *resources)
{
  static const unsigned char reg_names[] = "intc\0hevc";
  static const unsigned char clock_names[] = "hevc";
  const unsigned char *property;
  unsigned long long intc = 0;
  unsigned long long hevc = 0;
  unsigned long long size;
  struct raspi4b_rpivid_resources_s result;
  uint32_t cells;
  unsigned int flags;
  unsigned int irq;
  int clock;
  int node;
  int bus;
  int length;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  node = dtb_next_compatible(fdt, -1,
                             "raspberrypi,rpivid-vid-decoder");
  if (node < 0)
    {
      return node == DTB_ERR_NOTFOUND ? -ENODEV : node;
    }
  if (dtb_next_compatible(fdt, node, "raspberrypi,rpivid-vid-decoder") !=
        DTB_ERR_NOTFOUND ||
      node != dtb_path_offset(fdt, RPIVID_NODE_PATH) ||
      dtb_node_available_recursive(fdt, node) != 1)
    {
      return -ENODEV;
    }
  bus = dtb_path_offset(fdt, "/scb");
  if (bus < 0 || dtb_parent(fdt, node) != bus ||
      dtb_node_available_recursive(fdt, bus) != 1 ||
      rpivid_node_compatible(fdt, bus, "simple-bus") != 1)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, node, "reg-names", &length);
  if (property == NULL || length != (int)sizeof(reg_names) ||
      memcmp(property, reg_names, sizeof(reg_names)) != 0)
    {
      return -EINVAL;
    }

  ret = dtb_translate_reg(fdt, node, 0, &intc, &size);
  if (ret < 0 || intc != RASPI4B_RPIVID_INTC_ADDRESS ||
      size != RASPI4B_RPIVID_INTC_SIZE)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = dtb_translate_reg(fdt, node, 1, &hevc, &size);
  if (ret < 0 || hevc != RASPI4B_RPIVID_HEVC_ADDRESS ||
      size != RASPI4B_RPIVID_HEVC_SIZE)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  if (dtb_reg(fdt, node, 2, &intc, &size) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, node, "interrupts", &length);
  if (property == NULL || length != 12)
    {
      return -EINVAL;
    }
  ret = dtb_gicv2_interrupt(fdt, node, 0, &irq, &flags);
  if (ret < 0 || irq != RASPI4B_RPIVID_IRQ || flags != 4u ||
      dtb_gicv2_interrupt(fdt, node, 1, &irq, &flags) !=
        DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  property = dtb_property(fdt, node, "clocks", &length);
  clock = dtb_path_offset(fdt, RPIVID_CLOCK_PATH);
  if (property == NULL || length != 8 || clock < 0 ||
      dtb_node_available_recursive(fdt, clock) != 1 ||
      dtb_phandle_node(fdt, rpivid_be32(property)) != clock ||
      rpivid_be32(property + 4) != RASPI4B_RPIVID_CLOCK_ID)
    {
      return -EINVAL;
    }
  if (dtb_next_compatible(fdt, -1, "raspberrypi,firmware-clocks") !=
        clock ||
      dtb_next_compatible(fdt, clock, "raspberrypi,firmware-clocks") !=
        DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  ret = rpivid_u32_property(fdt, clock, "#clock-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  property = dtb_property(fdt, node, "clock-names", &length);
  if (property == NULL || length != (int)sizeof(clock_names) ||
      memcmp(property, clock_names, sizeof(clock_names)) != 0)
    {
      return -EINVAL;
    }

  memset(&result, 0, sizeof(result));
  result.node = node;
  result.intc_base = (uintptr_t)intc;
  result.hevc_base = (uintptr_t)hevc;
  result.intc_size = RASPI4B_RPIVID_INTC_SIZE;
  result.hevc_size = RASPI4B_RPIVID_HEVC_SIZE;
  result.irq = RASPI4B_RPIVID_IRQ;
  result.clock_id = RASPI4B_RPIVID_CLOCK_ID;
  *resources = result;
  return 0;
}
