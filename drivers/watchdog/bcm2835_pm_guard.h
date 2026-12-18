/****************************************************************************
 * drivers/watchdog/bcm2835_pm_guard.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/
#pragma once

#include "bcm2835_pm_wdt.h"

#define BCM2835_PM_GUARD_CLIENTS 16u

struct bcm2835_pm_guard_status_s
{
  unsigned int clients;
  uint64_t earliest_counter;
  uint64_t frequency;
  int error;
  bool retained;
  bool fault;
  bool terminal;
};

/* With BCM2835_PM_WDT_GUARD, start/keepalive/stop on the ORIGINAL wdt object
 * are independent client leases. Keep its address stable until stop succeeds;
 * a failed start/stop may retain it. The registry never dereferences retained
 * caller objects. Initialize refuses to overwrite an active object's address.
 *
 * This query does not touch MMIO or renew a deadline, including after faults.
 * The implementation is limited to one physical PM block, single-core flat
 * task context. There is no feeder worker: HW counts down to the earliest
 * absolute CNTVCT deadline even when all software stops running.
 */
int bcm2835_pm_guard_status(const struct bcm2835_pm_wdt_s *wdt,
                            struct bcm2835_pm_guard_status_s *status);
