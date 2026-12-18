/****************************************************************************
 * drivers/watchdog/bcm2835_pm_wdt.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

/* BCM2835_PM_WDT_GUARD routes mutating APIs through independent leases keyed
 * by the original object address. Keep that address stable through successful
 * stop; failed start/stop may retain it. See bcm2835_pm_guard.h for semantics.
 */

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2835_PM_WDT_MAX_SECONDS 15u

struct bcm2835_pm_wdt_s
{
  uintptr_t base;
  size_t size;
  uint32_t reload_ticks;
};

int bcm2835_pm_wdt_initialize(struct bcm2835_pm_wdt_s *wdt,
                              uintptr_t base, size_t size);
int bcm2835_pm_wdt_is_running(const struct bcm2835_pm_wdt_s *wdt,
                              bool *running);
int bcm2835_pm_wdt_set_timeout(struct bcm2835_pm_wdt_s *wdt,
                               unsigned int seconds);
int bcm2835_pm_wdt_start(struct bcm2835_pm_wdt_s *wdt,
                         unsigned int seconds);
int bcm2835_pm_wdt_keepalive(struct bcm2835_pm_wdt_s *wdt);
int bcm2835_pm_wdt_stop(struct bcm2835_pm_wdt_s *wdt);
int bcm2835_pm_wdt_get_timeleft_ms(const struct bcm2835_pm_wdt_s *wdt,
                                   uint32_t *milliseconds);
int bcm2835_pm_wdt_snapshot(const struct bcm2835_pm_wdt_s *wdt,
                            uint32_t *rstc, uint32_t *wdog);
int bcm2835_pm_wdt_restore_timeout(struct bcm2835_pm_wdt_s *wdt,
                                   uint32_t raw_register);
int bcm2835_pm_wdt_reset(struct bcm2835_pm_wdt_s *wdt,
                         uint32_t *rstc, uint32_t *wdog);
int bcm2835_pm_wdt_poweroff(struct bcm2835_pm_wdt_s *wdt);
