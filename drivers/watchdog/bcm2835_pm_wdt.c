/****************************************************************************
 * drivers/watchdog/bcm2835_pm_wdt.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * PM watchdog register behavior cross-checked against Linux v6.12
 * drivers/watchdog/bcm2835_wdt.c (GPL-2.0+). This is an independent
 * Apache-2.0 implementation with bounded register snapshots.
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"

#include "bcm2835_pm_wdt.h"
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
#include "bcm2835_pm_guard_internal.h"
#endif

#define PM_RSTC          0x1cu
#define PM_RSTS          0x20u
#define PM_WDOG          0x24u
#define PM_PASSWORD      0x5a000000u
#define PM_WDOG_MASK     0x000fffffu
#define PM_RSTC_WRCFG_CLR 0xffffffcfu
#define PM_RSTC_FULL     0x20u
#define PM_RSTC_STOP     0x102u
#define PM_RSTS_HALT     0x555u
#define WDOG_MIN_SIZE    (PM_WDOG + sizeof(uint32_t))

static int wdt_check(const struct bcm2835_pm_wdt_s *wdt)
{
  if (wdt == NULL || wdt->base == 0 ||
      (wdt->base & (sizeof(uint32_t) - 1u)) != 0 ||
      wdt->size < WDOG_MIN_SIZE ||
      wdt->base > UINTPTR_MAX - (WDOG_MIN_SIZE - 1u))
    {
      return -EINVAL;
    }

  return 0;
}

int bcm2835_pm_wdt_initialize(struct bcm2835_pm_wdt_s *wdt,
                              uintptr_t base, size_t size)
{
  int ret = wdt_check(&(struct bcm2835_pm_wdt_s)
                     { .base = base, .size = size });

  if (wdt == NULL)
    {
      return -EINVAL;
    }

  if (ret < 0)
    {
      return ret;
    }

#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  ret = bcm2835_pm_guard_initialize(wdt);
  if (ret != 0) { return ret; }
#endif
  wdt->base = base;
  wdt->size = size;
  wdt->reload_ticks = 0;
  return 0;
}

int bcm2835_pm_wdt_is_running(const struct bcm2835_pm_wdt_s *wdt,
                              bool *running)
{
  uint32_t control;
  int ret = wdt_check(wdt);

  if (ret < 0 || running == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  control = getreg32(wdt->base + PM_RSTC);
  if (control == UINT32_MAX)
    {
      return -EIO;
    }

  *running = (control & 0x30u) == PM_RSTC_FULL;
  return 0;
}

static int wdt_set_timeout(struct bcm2835_pm_wdt_s *wdt,
                            unsigned int seconds)
{
  uint32_t ticks;
  int ret = wdt_check(wdt);

  if (ret < 0)
    {
      return ret;
    }

  if (seconds == 0 || seconds > BCM2835_PM_WDT_MAX_SECONDS)
    {
      return -EINVAL;
    }

  ticks = seconds << 16;
  if ((ticks & ~PM_WDOG_MASK) != 0)
    {
      return -EINVAL;
    }

  putreg32(PM_PASSWORD | ticks, wdt->base + PM_WDOG);
  wdt->reload_ticks = ticks;
  return 0;
}

int bcm2835_pm_wdt_set_timeout(struct bcm2835_pm_wdt_s *wdt,
                               unsigned int seconds)
{
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  int ret = bcm2835_pm_guard_raw_lock(wdt);
  if (ret != 0) { return ret; }
  return bcm2835_pm_guard_raw_unlock(wdt_set_timeout(wdt, seconds));
#else
  return wdt_set_timeout(wdt, seconds);
#endif
}

int bcm2835_pm_wdt_start(struct bcm2835_pm_wdt_s *wdt,
                         unsigned int seconds)
{
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  return bcm2835_pm_guard_start(wdt, seconds);
#else
  uint32_t control;
  int ret;

  ret = wdt_check(wdt);
  if (ret < 0)
    {
      return ret;
    }

  if (seconds == 0 || seconds > BCM2835_PM_WDT_MAX_SECONDS)
    {
      return -EINVAL;
    }

  control = getreg32(wdt->base + PM_RSTC);
  if (control == UINT32_MAX)
    {
      return -EIO;
    }

  ret = wdt_set_timeout(wdt, seconds);
  if (ret < 0)
    {
      return ret;
    }

  putreg32(PM_PASSWORD | (control & PM_RSTC_WRCFG_CLR) | PM_RSTC_FULL,
           wdt->base + PM_RSTC);
  ARM64_DSB();
  return 0;
#endif
}

int bcm2835_pm_wdt_keepalive(struct bcm2835_pm_wdt_s *wdt)
{
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  return bcm2835_pm_guard_keepalive(wdt);
#else
  bool running;
  int ret = wdt_check(wdt);

  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2835_pm_wdt_is_running(wdt, &running);
  if (ret < 0)
    {
      return ret;
    }

  if (!running || wdt->reload_ticks == 0)
    {
      return -EINVAL;
    }

  putreg32(PM_PASSWORD | wdt->reload_ticks, wdt->base + PM_WDOG);
  ARM64_DSB();
  return 0;
#endif
}

int bcm2835_pm_wdt_stop(struct bcm2835_pm_wdt_s *wdt)
{
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  return bcm2835_pm_guard_stop(wdt);
#else
  int ret = wdt_check(wdt);

  if (ret < 0)
    {
      return ret;
    }

  putreg32(PM_PASSWORD | PM_RSTC_STOP, wdt->base + PM_RSTC);
  ARM64_DSB();
  return 0;
#endif
}

int bcm2835_pm_wdt_get_timeleft_ms(const struct bcm2835_pm_wdt_s *wdt,
                                   uint32_t *milliseconds)
{
  uint32_t ticks;
  uint32_t value;
  int ret = wdt_check(wdt);

  if (ret < 0 || milliseconds == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  value = getreg32(wdt->base + PM_WDOG);
  if (value == UINT32_MAX)
    {
      return -EIO;
    }

  ticks = value & PM_WDOG_MASK;
  value = (ticks * 1000u) >> 16;
  *milliseconds = value;
  return 0;
}

int bcm2835_pm_wdt_snapshot(const struct bcm2835_pm_wdt_s *wdt,
                            uint32_t *rstc, uint32_t *wdog)
{
  uint32_t value;
  int ret = wdt_check(wdt);

  if (ret < 0)
    {
      return ret;
    }

  if (rstc != NULL)
    {
      value = getreg32(wdt->base + PM_RSTC);
      if (value == UINT32_MAX)
        {
          return -EIO;
        }

      *rstc = value;
    }

  if (wdog != NULL)
    {
      value = getreg32(wdt->base + PM_WDOG);
      if (value == UINT32_MAX)
        {
          return -EIO;
        }

      *wdog = value;
    }

  return 0;
}

static int wdt_restore_timeout(struct bcm2835_pm_wdt_s *wdt,
                                uint32_t raw_register)
{
  int ret = wdt_check(wdt);

  if (ret < 0)
    {
      return ret;
    }

  putreg32(PM_PASSWORD | (raw_register & PM_WDOG_MASK),
           wdt->base + PM_WDOG);
  wdt->reload_ticks = raw_register & PM_WDOG_MASK;
  return 0;
}

int bcm2835_pm_wdt_restore_timeout(struct bcm2835_pm_wdt_s *wdt,
                                   uint32_t raw_register)
{
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  int ret = bcm2835_pm_guard_raw_lock(wdt);
  if (ret != 0) { return ret; }
  return bcm2835_pm_guard_raw_unlock(wdt_restore_timeout(wdt, raw_register));
#else
  return wdt_restore_timeout(wdt, raw_register);
#endif
}

#ifdef CONFIG_BCM2835_PM_WDT_GUARD
int bcm2835_pm_wdt_hw_arm(struct bcm2835_pm_wdt_s *wdt,uint32_t ticks)
{
  if (!bcm2835_pm_guard_hardware_owned()) { return -EPERM; }
  int ret = wdt_check(wdt);
  if (ret != 0) { return ret; }
  if (!ticks || ticks > PM_WDOG_MASK) { return -EINVAL; }
  uint32_t control = getreg32(wdt->base + PM_RSTC);
  if (control == UINT32_MAX) { return -EIO; }
  putreg32(PM_PASSWORD | ticks, wdt->base + PM_WDOG);
  putreg32(PM_PASSWORD | (control & PM_RSTC_WRCFG_CLR) | PM_RSTC_FULL,
           wdt->base + PM_RSTC);
  ARM64_DSB();
  return 0;
}

int bcm2835_pm_wdt_hw_stop(struct bcm2835_pm_wdt_s *wdt)
{
  if (!bcm2835_pm_guard_hardware_owned()) { return -EPERM; }
  int ret = wdt_check(wdt);
  if (ret != 0) { return ret; }
  putreg32(PM_PASSWORD | PM_RSTC_STOP, wdt->base + PM_RSTC);
  ARM64_DSB();
  return 0;
}
#endif

int bcm2835_pm_wdt_reset(struct bcm2835_pm_wdt_s *wdt,
                         uint32_t *rstc, uint32_t *wdog)
{
  uint32_t current;
  int ret = wdt_check(wdt);

  if (ret < 0)
    {
      return ret;
    }
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  ret = bcm2835_pm_guard_terminal(wdt->base, wdt->size);
  if (ret != 0) { return ret; }
#endif

  if (rstc != NULL)
    {
      current = getreg32(wdt->base + PM_RSTC);
      if (current == UINT32_MAX)
        {
          return -EIO;
        }

      *rstc = current;
    }

  if (wdog != NULL)
    {
      current = getreg32(wdt->base + PM_WDOG);
      if (current == UINT32_MAX)
        {
          return -EIO;
        }

      *wdog = current;
    }

  putreg32(PM_PASSWORD | 10u, wdt->base + PM_WDOG);
  current = getreg32(wdt->base + PM_RSTC);
  if (current == UINT32_MAX)
    {
      return -EIO;
    }

  current &= PM_RSTC_WRCFG_CLR;
  current |= PM_PASSWORD | PM_RSTC_FULL;
  putreg32(current, wdt->base + PM_RSTC);
  ARM64_DSB();
  return 0;
}

int bcm2835_pm_wdt_poweroff(struct bcm2835_pm_wdt_s *wdt)
{
  uint32_t value;
  int ret = wdt_check(wdt);

  if (ret < 0)
    {
      return ret;
    }
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  ret = bcm2835_pm_guard_terminal(wdt->base, wdt->size);
  if (ret != 0) { return ret; }
#endif

  value = getreg32(wdt->base + PM_RSTS);
  if (value == UINT32_MAX)
    {
      return -EIO;
    }

  putreg32(value | PM_PASSWORD | PM_RSTS_HALT, wdt->base + PM_RSTS);
  putreg32(PM_PASSWORD | 10u, wdt->base + PM_WDOG);
  value = getreg32(wdt->base + PM_RSTC);
  if (value == UINT32_MAX)
    {
      return -EIO;
    }

  value &= PM_RSTC_WRCFG_CLR;
  value |= PM_PASSWORD | PM_RSTC_FULL;
  putreg32(value, wdt->base + PM_RSTC);
  ARM64_DSB();
  return 0;
}
