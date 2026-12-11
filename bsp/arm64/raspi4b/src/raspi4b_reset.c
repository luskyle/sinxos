/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_reset.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/stdint.h"
#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
#  include "sinxos/libs/dtb.h"
#  include "sinxos/libs/fdt.h"
#endif

#include "raspi4b_reset.h"

#define RASPI4B_PM_BASE       (CONFIG_DEVICEIO_BASEADDR + 0x100000)
#define PM_RSTC               0x1c
#define PM_WDOG               0x24
#define PM_PASSWORD           0x5a000000u
#define PM_RESET_MODE_MASK    0x30u
#define PM_RESET_MODE_FULL    0x20u
#define PM_RESET_STOP         0x102u
#define PM_REBOOT_TICKS       6554u

int raspi4b_reset(void)
{
#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
  const void *fdt = fdt_get();
  unsigned long long address;
  unsigned long long size;
  volatile uint32_t *pm;
  uint32_t control;
  int node;
  int current;
  int ret;

  if (fdt == NULL)
    {
      return -ENODEV;
    }

  ret = dtb_check(fdt, fdt_get_size());
  if (ret < 0)
    {
      return -EINVAL;
    }

  node = dtb_next_compatible(fdt, -1, "brcm,bcm2711-pm");
  if (node < 0)
    {
      return -ENODEV;
    }

  for (current = node; current >= 0; current = dtb_parent(fdt, current))
    {
      ret = dtb_node_available(fdt, current);
      if (ret <= 0)
        {
          return ret == 0 ? -ENODEV : -EINVAL;
        }

      if (current == 0)
        {
          break;
        }
    }

  if (current != 0 ||
      dtb_translate_reg(fdt, node, 0, &address, &size) < 0 ||
      address != RASPI4B_PM_BASE || size < PM_WDOG + sizeof(uint32_t) ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR))
    {
      return -EINVAL;
    }

  pm = (volatile uint32_t *)(uintptr_t)address;
  control = pm[PM_RSTC / sizeof(uint32_t)] & 0x00ffffffu;
  pm[PM_WDOG / sizeof(uint32_t)] = PM_PASSWORD | PM_REBOOT_TICKS;
  pm[PM_RSTC / sizeof(uint32_t)] =
    PM_PASSWORD | (control & ~PM_RESET_MODE_MASK) | PM_RESET_MODE_FULL;
  __asm__ volatile ("dsb sy" ::: "memory");

  up_mdelay(500);
  pm[PM_RSTC / sizeof(uint32_t)] = PM_PASSWORD | PM_RESET_STOP;
  __asm__ volatile ("dsb sy" ::: "memory");
  return -EIO;
#else
  return -ENOSYS;
#endif
}
