/****************************************************************************
 * drivers/watchdog/bcm_pm_reset.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"

#include "bcm_pm_reset.h"
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
#include "bcm2835_pm_guard_internal.h"
#endif

#define PM_RSTC               0x1cu
#define PM_WDOG               0x24u
#define PM_PASSWORD           0x5a000000u
#define PM_RESET_MODE_MASK    0x30u
#define PM_RESET_MODE_FULL    0x20u
#define PM_RESET_STOP         0x102u
#define PM_REBOOT_TICKS       6554u

int bcm_pm_reset(uintptr_t base, size_t size)
{
  uint32_t control;

  if (base == 0 || (base & (sizeof(uint32_t) - 1)) != 0 ||
      size < PM_WDOG + sizeof(uint32_t) ||
      base > UINTPTR_MAX - (PM_WDOG + sizeof(uint32_t) - 1))
    {
      return -EINVAL;
    }

#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  int ret = bcm2835_pm_guard_terminal(base, size);
  if (ret != 0) { return ret; }
#endif
  control = getreg32(base + PM_RSTC) & 0x00ffffffu;
  putreg32(PM_PASSWORD | PM_REBOOT_TICKS, base + PM_WDOG);
  putreg32(PM_PASSWORD | (control & ~PM_RESET_MODE_MASK) |
           PM_RESET_MODE_FULL, base + PM_RSTC);
  ARM64_DSB();

  up_mdelay(500);
#ifndef CONFIG_BCM2835_PM_WDT_GUARD
  putreg32(PM_PASSWORD | PM_RESET_STOP, base + PM_RSTC);
  ARM64_DSB();
#endif
  return -EIO;
}
