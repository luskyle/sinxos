/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pcie.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "raspi4b_pcie.h"

static unsigned long long pcie_read_cells(const unsigned char *data,
                                           unsigned int count)
{
  unsigned long long value = 0;
  unsigned int i;

  for (i = 0; i < count * 4; i++)
    {
      value = (value << 8) | data[i];
    }

  return value;
}

static int pcie_parent_translate(const void *fdt, int parent,
                                 const char *property,
                                 unsigned long long start,
                                 unsigned long long size,
                                 unsigned long long *result)
{
  const unsigned char *ranges;
  unsigned long long end;
  unsigned long long translated = 0;
  int length;
  int offset;
  int matches = 0;

  if (size == 0 || size - 1 > ~0ULL - start)
    {
      return -EINVAL;
    }

  end = start + size - 1;
  ranges = dtb_property(fdt, parent, property, &length);
  if (ranges == NULL || length <= 0 || length % 24 != 0)
    {
      return -EINVAL;
    }

  for (offset = 0; offset < length; offset += 24)
    {
      unsigned long long child = pcie_read_cells(ranges + offset, 2);
      unsigned long long cpu = pcie_read_cells(ranges + offset + 8, 2);
      unsigned long long span = pcie_read_cells(ranges + offset + 16, 2);
      unsigned long long window_end;

      if (span == 0 || span - 1 > ~0ULL - child ||
          span - 1 > ~0ULL - cpu)
        {
          return -EINVAL;
        }

      window_end = child + span - 1;
      if (start > window_end || end < child)
        {
          continue;
        }

      if (matches || start < child || end > window_end)
        {
          return -ERANGE;
        }

      translated = cpu + (start - child);
      matches++;
    }

  if (matches != 1)
    {
      return -ERANGE;
    }

  *result = translated;
  return 0;
}

static int pcie_window(const void *fdt, int node, int parent,
                       const char *property, unsigned long long *pci,
                       unsigned long long *cpu, unsigned long long *size)
{
  const unsigned char *entry;
  unsigned long long pci_start;
  unsigned long long parent_start;
  unsigned long long length_value;
  unsigned long long cpu_start;
  int length;
  int ret;

  entry = dtb_property(fdt, node, property, &length);
  if (entry == NULL || length != 28 ||
      pcie_read_cells(entry, 1) != 0x02000000)
    {
      return -ENOTSUP;
    }

  pci_start = pcie_read_cells(entry + 4, 2);
  parent_start = pcie_read_cells(entry + 12, 2);
  length_value = pcie_read_cells(entry + 20, 2);
  if (length_value == 0 || length_value - 1 > ~0ULL - pci_start)
    {
      return -EINVAL;
    }

  ret = pcie_parent_translate(fdt, parent, property, parent_start,
                              length_value, &cpu_start);
  if (ret < 0)
    {
      return ret;
    }

  *pci = pci_start;
  *cpu = cpu_start;
  *size = length_value;
  return 0;
}

int raspi4b_pcie_resources(const void *fdt, unsigned int fdt_size,
                            struct raspi4b_pcie_resources_s *resources)
{
  struct raspi4b_pcie_resources_s result;
  unsigned long long extra_address;
  unsigned long long extra_size;
  unsigned int extra_irq;
  unsigned int extra_flags;
  int node;
  int scb;
  int simple;
  int current;
  int length;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  node = dtb_next_compatible(fdt, -1, "brcm,bcm2711-pcie");
  scb = dtb_path_offset(fdt, "/scb");
  if (node < 0 || scb < 0 || dtb_parent(fdt, node) != scb ||
      dtb_parent(fdt, scb) != 0 ||
      dtb_next_compatible(fdt, node, "brcm,bcm2711-pcie") != DTB_ERR_NOTFOUND ||
      dtb_node_available_recursive(fdt, node) != 1 ||
      dtb_address_cells(fdt, 0) != 2 || dtb_address_cells(fdt, scb) != 2 ||
      dtb_size_cells(fdt, scb) != 2 || dtb_address_cells(fdt, node) != 3 ||
      dtb_size_cells(fdt, node) != 2 ||
      dtb_translate_reg(fdt, node, 0, &result.address, &result.size) < 0 ||
      dtb_reg(fdt, node, 1, &extra_address, &extra_size) != DTB_ERR_NOTFOUND ||
      result.address != 0xfd500000 || result.size != 0x9310 ||
      dtb_gicv2_interrupt(fdt, node, 0, &result.irq[0],
                          &result.irq_flags[0]) < 0 ||
      dtb_gicv2_interrupt(fdt, node, 1, &result.irq[1],
                          &result.irq_flags[1]) < 0 ||
      dtb_gicv2_interrupt(fdt, node, 2, &extra_irq, &extra_flags) !=
        DTB_ERR_NOTFOUND ||
      result.irq[0] == result.irq[1])
    {
      return -ENODEV;
    }

  simple = -1;
  while ((simple = dtb_next_compatible(fdt, simple, "simple-bus")) >= 0 &&
         simple != scb)
    {
    }

  if (simple != scb)
    {
      return -ENOTSUP;
    }

  for (current = node; current >= 0; current = dtb_parent(fdt, current))
    {
      if (dtb_property(fdt, current, "iommus", &length) != NULL ||
          length != DTB_ERR_NOTFOUND ||
          dtb_property(fdt, current, "iommu-map", &length) != NULL ||
          length != DTB_ERR_NOTFOUND)
        {
          return -ENOTSUP;
        }

      if (current == 0)
        {
          break;
        }
    }

  ret = pcie_window(fdt, node, scb, "ranges", &result.pci_address,
                    &result.cpu_address, &result.window_size);
  if (ret < 0)
    {
      return ret;
    }

  ret = pcie_window(fdt, node, scb, "dma-ranges", &result.dma_address,
                    &result.dma_cpu_address, &result.dma_size);
  if (ret < 0)
    {
      return ret;
    }

  *resources = result;
  return 0;
}
