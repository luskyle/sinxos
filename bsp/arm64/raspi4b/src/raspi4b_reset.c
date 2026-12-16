/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_reset.c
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

#include "raspi4b_reset.h"
#include "drivers/watchdog/bcm_pm_reset.h"

#define RASPI4B_PM_BASE       (CONFIG_DEVICEIO_BASEADDR + 0x100000)
#define PM_WDOG               0x24

int raspi4b_reset(void)
{
#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
  const void *fdt = fdt_get();
  unsigned long long address;
  unsigned long long size;
  int node;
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

  ret = dtb_node_available_recursive(fdt, node);
  if (ret <= 0)
    {
      return ret == 0 ? -ENODEV : -EINVAL;
    }

  if (dtb_translate_reg(fdt, node, 0, &address, &size) < 0 ||
      address != RASPI4B_PM_BASE || size < PM_WDOG + sizeof(uint32_t) ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR))
    {
      return -EINVAL;
    }

  return bcm_pm_reset((uintptr_t)address, (size_t)size);
#else
  return -ENOSYS;
#endif
}
