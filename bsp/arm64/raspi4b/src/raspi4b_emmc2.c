/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_emmc2.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/stdint.h"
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
