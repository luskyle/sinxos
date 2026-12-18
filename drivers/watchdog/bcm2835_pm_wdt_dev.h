/****************************************************************************
 * drivers/watchdog/bcm2835_pm_wdt_dev.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcm2835_pm_wdt.h"
#include "sinxos/libs/timers/watchdog.h"

struct bcm2835_pm_wdt_dev_s
{
  struct bcm2835_pm_wdt_s wdt;
  uint32_t timeout_ms;
};

int bcm2835_pm_wdt_register(const char *path,
                            struct bcm2835_pm_wdt_dev_s *dev);
