/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "raspi4b_v3d_resources.h"

#define V3D_BUS_PATH     "/v3dbus"
#define V3D_NODE_PATH    "/v3dbus/v3d@7ec04000"
#define V3D_CLOCK_PATH   "/soc/cprman@7e101000"
#define V3D_PM_PATH      "/soc/watchdog@7e100000"

static uint32_t v3d_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int v3d_node_compatible(const void *fdt, int node,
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

static int v3d_u32_property(const void *fdt, int node, const char *name,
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

  *value = v3d_be32(property);
  return 0;
}

static int v3d_spec(const void *fdt, int node, const char *name,
                    int target, uint32_t cell)
{
  const unsigned char *property;
  int length;

  property = dtb_property(fdt, node, name, &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }
  if (length != 8 ||
      dtb_phandle_node(fdt, v3d_be32(property)) != target ||
      v3d_be32(property + 4) != cell)
    {
      return -EINVAL;
    }
  return 0;
}

int raspi4b_v3d_resources_discover(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_v3d_resources_s *resources)
{
  static const unsigned char reg_names[] = "hub\0core0";
  const unsigned char *property;
  unsigned long long hub = 0;
  unsigned long long core = 0;
  unsigned long long size;
  struct raspi4b_v3d_resources_s result;
  uint32_t cells;
  int bus;
  int clock;
  unsigned int flags;
  unsigned int irq;
  int node;
  int pm;
  int soc;
  int length;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  node = dtb_next_compatible(fdt, -1, "brcm,2711-v3d");
  if (node < 0)
    {
      return node == DTB_ERR_NOTFOUND ? -ENODEV : node;
    }
  if (dtb_next_compatible(fdt, node, "brcm,2711-v3d") !=
      DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  if (node != dtb_path_offset(fdt, V3D_NODE_PATH) ||
      dtb_node_available_recursive(fdt, node) != 1)
    {
      return -ENODEV;
    }

  bus = dtb_path_offset(fdt, V3D_BUS_PATH);
  if (bus < 0 || dtb_parent(fdt, node) != bus ||
      dtb_node_available_recursive(fdt, bus) != 1 ||
      v3d_node_compatible(fdt, bus, "simple-bus") != 1)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, node, "reg-names", &length);
  if (property == NULL || length != (int)sizeof(reg_names) ||
      memcmp(property, reg_names, sizeof(reg_names)) != 0)
    {
      return -EINVAL;
    }

  ret = dtb_translate_reg(fdt, node, 0, &hub, &size);
  if (ret < 0 || hub != RASPI4B_V3D_HUB_ADDRESS ||
      size != RASPI4B_V3D_WINDOW_SIZE)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = dtb_translate_reg(fdt, node, 1, &core, &size);
  if (ret < 0 || core != RASPI4B_V3D_CORE0_ADDRESS ||
      size != RASPI4B_V3D_WINDOW_SIZE)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  if (dtb_reg(fdt, node, 2, &hub, &size) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, node, "interrupts", &length);
  if (property == NULL || length != 12)
    {
      return -EINVAL;
    }

  ret = dtb_gicv2_interrupt(fdt, node, 0, &irq, &flags);
  if (ret < 0 || irq != RASPI4B_V3D_IRQ || flags != 4u ||
      dtb_gicv2_interrupt(fdt, node, 1, &irq, &flags) !=
        DTB_ERR_NOTFOUND)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  pm = dtb_path_offset(fdt, V3D_PM_PATH);
  soc = dtb_path_offset(fdt, "/soc");
  if (pm < 0 || soc < 0 || dtb_parent(fdt, pm) != soc ||
      dtb_node_available_recursive(fdt, pm) != 1 ||
      v3d_node_compatible(fdt, pm, "brcm,bcm2711-pm") != 1 ||
      v3d_node_compatible(fdt, pm, "brcm,bcm2835-pm-wdt") != 1)
    {
      return -EINVAL;
    }

  ret = v3d_u32_property(fdt, pm, "#power-domain-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = v3d_u32_property(fdt, pm, "#reset-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = v3d_spec(fdt, node, "power-domains", pm,
                 RASPI4B_V3D_POWER_DOMAIN);
  if (ret < 0)
    {
      return ret;
    }
  ret = v3d_spec(fdt, node, "resets", pm,
                 RASPI4B_V3D_RESET_ID);
  if (ret < 0)
    {
      return ret;
    }

  clock = dtb_path_offset(fdt, V3D_CLOCK_PATH);
  if (clock < 0 || soc < 0 || dtb_parent(fdt, clock) != soc ||
      dtb_node_available_recursive(fdt, clock) != 1 ||
      v3d_node_compatible(fdt, clock, "brcm,bcm2711-cprman") != 1)
    {
      return -EINVAL;
    }
  ret = v3d_u32_property(fdt, clock, "#clock-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = v3d_spec(fdt, node, "clocks", clock,
                 RASPI4B_V3D_CLOCK_ID);
  if (ret < 0)
    {
      return ret;
    }

  memset(&result, 0, sizeof(result));
  result.node = node;
  result.hub_base = (uintptr_t)hub;
  result.core_base = (uintptr_t)core;
  result.hub_size = (uint32_t)RASPI4B_V3D_WINDOW_SIZE;
  result.core_size = (uint32_t)RASPI4B_V3D_WINDOW_SIZE;
  result.irq = RASPI4B_V3D_IRQ;
  result.clock_id = RASPI4B_V3D_CLOCK_ID;
  result.power_domain = RASPI4B_V3D_POWER_DOMAIN;
  result.reset_id = RASPI4B_V3D_RESET_ID;
  *resources = result;
  return 0;
}
