/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <string.h>

#include "sinxos/libs/dtb.h"
#include "drivers/net/bcmgenet/bcmgenet_address.h"
#include "raspi4b_genet.h"

int raspi4b_genet_discover(const void *fdt, unsigned int fdt_size,
                           struct raspi4b_genet_resources_s *resources)
{
  struct raspi4b_genet_resources_s result;
  unsigned long long phy_address;
  unsigned long long phy_size;
  unsigned long long mdio_offset;
  unsigned long long extra_address;
  unsigned long long extra_size;
  const char *mode;
  int node;
  int mdio;
  int phy;
  int length;
  int ret;

  if (resources == NULL || fdt == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  node = dtb_next_compatible(fdt, -1, "brcm,bcm2711-genet-v5");
  if (node == DTB_ERR_NOTFOUND)
    {
      return -ENODEV;
    }

  if (node < 0 || dtb_node_available_recursive(fdt, node) != 1)
    {
      return -EINVAL;
    }

  ret = dtb_next_compatible(fdt, node, "brcm,bcm2711-genet-v5");
  if (ret != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }

  if (dtb_translate_reg(fdt, node, 0, &result.address, &result.size) < 0 ||
      result.size == 0 ||
      dtb_gicv2_interrupt(fdt, node, 0, &result.irq[0],
                          &result.irq_flags[0]) < 0 ||
      dtb_gicv2_interrupt(fdt, node, 1, &result.irq[1],
                          &result.irq_flags[1]) < 0 ||
      result.irq[0] == result.irq[1])
    {
      return -EINVAL;
    }

  mode = dtb_property(fdt, node, "phy-mode", &length);
  if (mode == NULL || length != sizeof("rgmii-rxid") ||
      memcmp(mode, "rgmii-rxid", sizeof("rgmii-rxid")) != 0)
    {
      return -EINVAL;
    }

  phy = dtb_property_node(fdt, node, "phy-handle");
  if (phy < 0 || dtb_node_available_recursive(fdt, phy) != 1)
    {
      return -EINVAL;
    }

  mdio = dtb_parent(fdt, phy);
  if (mdio < 0 || dtb_parent(fdt, mdio) != node ||
      dtb_next_compatible(fdt, node, "brcm,genet-mdio-v5") != mdio ||
      dtb_reg(fdt, mdio, 0, &mdio_offset, &result.mdio_size) < 0 ||
      dtb_reg(fdt, mdio, 1, &extra_address, &extra_size) != DTB_ERR_NOTFOUND ||
      result.mdio_size < 8 || mdio_offset > result.size ||
      result.mdio_size > result.size - mdio_offset ||
      mdio_offset > ULLONG_MAX - result.address ||
      dtb_address_cells(fdt, mdio) != 1 || dtb_size_cells(fdt, mdio) != 0 ||
      dtb_reg(fdt, phy, 0, &phy_address, &phy_size) < 0 ||
      dtb_reg(fdt, phy, 1, &extra_address, &extra_size) != DTB_ERR_NOTFOUND ||
      phy_address > 31 || phy_size != 0)
    {
      return -EINVAL;
    }

  result.mdio_address = result.address + mdio_offset;
  result.phy_address = (unsigned int)phy_address;
  *resources = result;
  return 0;
}

int raspi4b_genet_mac_address(const void *fdt, unsigned int fdt_size,
                              unsigned char address[6])
{
  struct raspi4b_genet_resources_s resources;
  const unsigned char *mac;
  int node;
  int length;
  int ret;

  if (address == NULL)
    {
      return -EINVAL;
    }

  ret = raspi4b_genet_discover(fdt, fdt_size, &resources);
  if (ret < 0)
    {
      return ret;
    }

  node = dtb_next_compatible(fdt, -1, "brcm,bcm2711-genet-v5");
  mac = dtb_property(fdt, node, "mac-address", &length);
  if (mac == NULL && length == DTB_ERR_NOTFOUND)
    {
      mac = dtb_property(fdt, node, "local-mac-address", &length);
    }

  if (mac == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : -EINVAL;
    }

  if (length != 6 || !bcmgenet_mac_valid(mac))
    {
      return -EINVAL;
    }

  memmove(address, mac, 6);
  return 0;
}

static unsigned long long genet_read_u64(const unsigned char *data)
{
  unsigned long long value = 0;
  unsigned int i;

  for (i = 0; i < 8; i++)
    {
      value = (value << 8) | data[i];
    }

  return value;
}

static int genet_no_iommu(const void *fdt, int node)
{
  int length;

  if (dtb_property(fdt, node, "iommus", &length) != NULL ||
      length != DTB_ERR_NOTFOUND)
    {
      return 0;
    }

  if (dtb_property(fdt, node, "iommu-map", &length) != NULL ||
      length != DTB_ERR_NOTFOUND)
    {
      return 0;
    }

  return 1;
}

static int genet_simple_bus(const void *fdt, int bus)
{
  int node = -1;

  while ((node = dtb_next_compatible(fdt, node, "simple-bus")) >= 0)
    {
      if (node == bus)
        {
          return 1;
        }
    }

  return 0;
}

int raspi4b_genet_dma_translate(const void *fdt, unsigned int fdt_size,
                                unsigned long long physical,
                                unsigned long long length,
                                unsigned long long *dma_address)
{
  const unsigned char *ranges;
  unsigned long long result = 0;
  unsigned long long end;
  int node;
  int bus;
  int property_length;
  int offset;
  int found_offset = -1;
  int found = 0;

  if (fdt == NULL || dma_address == NULL || length == 0 ||
      length - 1 > ULLONG_MAX - physical || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  end = physical + length - 1;
  node = dtb_next_compatible(fdt, -1, "brcm,bcm2711-genet-v5");
  if (node < 0 || dtb_node_available_recursive(fdt, node) != 1 ||
      dtb_next_compatible(fdt, node, "brcm,bcm2711-genet-v5") !=
        DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }

  bus = dtb_parent(fdt, node);
  if (bus < 0 || dtb_node_name(fdt, bus) == NULL ||
      strcmp(dtb_node_name(fdt, bus), "scb") != 0 ||
      dtb_parent(fdt, bus) != 0 || !genet_simple_bus(fdt, bus) ||
      dtb_address_cells(fdt, bus) != 2 || dtb_size_cells(fdt, bus) != 2 ||
      dtb_address_cells(fdt, 0) != 2)
    {
      return -ENOTSUP;
    }

  if (!genet_no_iommu(fdt, node) || !genet_no_iommu(fdt, bus) ||
      !genet_no_iommu(fdt, 0))
    {
      return -ENOTSUP;
    }

  ranges = dtb_property(fdt, bus, "dma-ranges", &property_length);
  if (ranges == NULL || property_length <= 0 || property_length % 24 != 0)
    {
      return -EINVAL;
    }

  for (offset = 0; offset < property_length; offset += 24)
    {
      unsigned long long child = genet_read_u64(ranges + offset);
      unsigned long long parent = genet_read_u64(ranges + offset + 8);
      unsigned long long span = genet_read_u64(ranges + offset + 16);
      unsigned long long window_end;

      if (span == 0 || span - 1 > ULLONG_MAX - parent ||
          span - 1 > ULLONG_MAX - child)
        {
          return -EINVAL;
        }

      window_end = parent + span - 1;
      if (physical > window_end || end < parent)
        {
          continue;
        }

      if (found || physical < parent || end > window_end)
        {
          return -ERANGE;
        }

      result = child + (physical - parent);
      found = 1;
      found_offset = offset;
    }

  if (!found)
    {
      return -ERANGE;
    }

  for (offset = 0; offset < property_length; offset += 24)
    {
      unsigned long long child;
      unsigned long long span;

      if (offset == found_offset)
        {
          continue;
        }

      child = genet_read_u64(ranges + offset);
      span = genet_read_u64(ranges + offset + 16);
      if (result <= child + span - 1 && child <= result + length - 1)
        {
          return -ERANGE;
        }
    }

  *dma_address = result;
  return 0;
}
