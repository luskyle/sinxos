/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_emmc2.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"
#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
#  include "sinxos/libs/dtb.h"
#  include "sinxos/libs/fdt.h"
#endif

#include "raspi4b_emmc2.h"

#define EMMC2_BASE          (CONFIG_DEVICEIO_BASEADDR + 0x340000)
#define EMMC2_PRESENT_STATE 0x24
#define EMMC2_CAPABILITIES  0x40
#define EMMC2_MIN_SIZE      0x100

int raspi4b_emmc2_probe(struct raspi4b_emmc2_info_s *info)
{
#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
  const void *fdt = fdt_get();
  volatile uint32_t *regs;
  struct raspi4b_emmc2_info_s result;
  unsigned long long address;
  unsigned long long size;
  int node;
  int match = -1;
  int ret;

  if (info == NULL)
    {
      return -EINVAL;
    }

  if (fdt == NULL)
    {
      return -ENODEV;
    }

  if (dtb_check(fdt, fdt_get_size()) < 0)
    {
      return -EINVAL;
    }

  node = dtb_path_offset(fdt, "/emmc2bus/mmc@7e340000");
  if (node < 0)
    {
      return -ENODEV;
    }

  do
    {
      match = dtb_next_compatible(fdt, match, "brcm,bcm2711-emmc2");
    }
  while (match >= 0 && match != node);

  if (match < 0)
    {
      return -ENODEV;
    }

  ret = dtb_node_available_recursive(fdt, node);
  if (ret <= 0)
    {
      return ret == 0 ? -ENODEV : -EINVAL;
    }

  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0 || address != EMMC2_BASE || size < EMMC2_MIN_SIZE ||
      address < CONFIG_DEVICEIO_BASEADDR ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR))
    {
      return -EINVAL;
    }

  ret = dtb_gicv2_interrupt(fdt, node, 0, &result.irq,
                            &result.irq_flags);
  if (ret < 0 || result.irq != 158 || result.irq_flags != 4)
    {
      return -EINVAL;
    }

  regs = (volatile uint32_t *)(uintptr_t)address;
  result.present_state = regs[EMMC2_PRESENT_STATE / sizeof(uint32_t)];
  result.capabilities = regs[EMMC2_CAPABILITIES / sizeof(uint32_t)];
  *info = result;
  return 0;
#else
  (void)info;
  return -ENOSYS;
#endif
}


int raspi4b_emmc2_dma_translate(const void *fdt, unsigned int fdt_size,
                                uintptr_t physical, size_t length,
                                uint32_t *dma_address)
{
  static const unsigned char expected_dma_ranges[] =
    {
      0x00, 0x00, 0x00, 0x00, 0xc0, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x40, 0x00, 0x00, 0x00
    };
  const void *ranges;
  unsigned long long address;
  uint64_t dma;
  int bus;
  int length_prop;
  int node;
  int simple;

  if (fdt == NULL || dma_address == NULL || length == 0 ||
      dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  if ((uint64_t)physical + length > 0x40000000ull)
    {
      return -ERANGE;
    }

  bus = dtb_path_offset(fdt, "/emmc2bus");
  node = dtb_path_offset(fdt, "/emmc2bus/mmc@7e340000");
  if (bus < 0 || node < 0 || dtb_parent(fdt, node) != bus ||
      dtb_parent(fdt, bus) != 0 || dtb_node_available_recursive(fdt, node) != 1 ||
      dtb_address_cells(fdt, bus) != 2 || dtb_size_cells(fdt, bus) != 1 ||
      dtb_address_cells(fdt, 0) != 2 || dtb_size_cells(fdt, 0) != 1)
    {
      return -ENODEV;
    }

  simple = -1;
  while ((simple = dtb_next_compatible(fdt, simple, "simple-bus")) >= 0 &&
         simple != bus)
    {
    }

  if (simple != bus ||
      dtb_property(fdt, node, "iommus", &length_prop) != NULL ||
      length_prop != DTB_ERR_NOTFOUND ||
      dtb_property(fdt, node, "iommu-map", &length_prop) != NULL ||
      length_prop != DTB_ERR_NOTFOUND)
    {
      return -ENOTSUP;
    }

  ranges = dtb_property(fdt, bus, "dma-ranges", &length_prop);
  if (ranges == NULL || length_prop != (int)sizeof(expected_dma_ranges) ||
      memcmp(ranges, expected_dma_ranges, sizeof(expected_dma_ranges)) != 0)
    {
      return -ENOTSUP;
    }

  address = (unsigned long long)physical;
  dma = 0xc0000000ull + address;
  if (dma + length - 1 > UINT32_MAX)
    {
      return -ERANGE;
    }

  *dma_address = (uint32_t)dma;
  return 0;
}
