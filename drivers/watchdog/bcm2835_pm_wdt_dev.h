/****************************************************************************
 * drivers/watchdog/bcm2835_pm_wdt_dev.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcm2835_pm_wdt.h"

#define BCM2835_PM_WDT_STATUS_ACTIVE (1u << 0)
#define BCM2835_PM_WDT_STATUS_RESET  (1u << 1)

struct bcm2835_pm_wdt_status_s
{
  uint32_t flags;
  uint32_t timeout;
  uint32_t timeleft;
};

struct bcm2835_pm_wdt_dev_s
{
  struct bcm2835_pm_wdt_s wdt;
  uint32_t timeout_ms;
};

int bcm2835_pm_wdt_register(const char *path,
                            struct bcm2835_pm_wdt_dev_s *dev);
