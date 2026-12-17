/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pm.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_pm_test_result_s
{
  bool watchdog_running;
  uint32_t timeleft_ms;
  uint32_t timeout_readback_ms;
  uint32_t power_exists_mask;
  uint32_t power_on_mask;
  unsigned int power_domains;
  unsigned int power_on;
  unsigned int clock_count;
  unsigned int reg_count;
};

int raspi4b_pm_discover(const void *fdt, unsigned int fdt_size,
                        uintptr_t mailbox_base,
                        uint32_t mailbox_bus_address);
int raspi4b_pm_initialize(void);
int raspi4b_pm_selftest(struct raspi4b_pm_test_result_s *result);
