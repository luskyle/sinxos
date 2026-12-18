/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "bcm2835_pm_guard.h"

/* Private implementation interface, not a bypass for clients. */
int bcm2835_pm_guard_start(struct bcm2835_pm_wdt_s *,unsigned int);
int bcm2835_pm_guard_keepalive(struct bcm2835_pm_wdt_s *);
int bcm2835_pm_guard_stop(struct bcm2835_pm_wdt_s *);
int bcm2835_pm_guard_initialize(const struct bcm2835_pm_wdt_s *);
int bcm2835_pm_guard_raw_lock(const struct bcm2835_pm_wdt_s *);
int bcm2835_pm_guard_raw_unlock(int);
int bcm2835_pm_guard_terminal(uintptr_t,size_t);
bool bcm2835_pm_guard_hardware_owned(void);
int bcm2835_pm_wdt_hw_arm(struct bcm2835_pm_wdt_s *,uint32_t);
int bcm2835_pm_wdt_hw_stop(struct bcm2835_pm_wdt_s *);
