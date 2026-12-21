/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pm.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"
#include "drivers/power/raspi_firmware_power_session.h"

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

struct raspi4b_watchdog_test_result_s
{
  uint32_t timeout_ms;
  uint32_t before_feed_ms;
  uint32_t after_feed_ms;
  uint32_t restart_ms;
};

int raspi4b_pm_discover(const void *fdt, unsigned int fdt_size,
                        uintptr_t mailbox_base,
                        uint32_t mailbox_bus_address);
int raspi4b_pm_initialize(void);
int raspi4b_pm_selftest(struct raspi4b_pm_test_result_s *result);
int raspi4b_watchdog_selftest(struct raspi4b_watchdog_test_result_s *result);
int raspi4b_watchdog_reset_test(bool arm);
struct raspi_firmware_power_s *raspi4b_pm_firmware_power(void);

#ifdef CONFIG_RASPI4B_PM_POWER_SESSION
int raspi4b_pm_power_session_initialize(
  struct raspi_firmware_power_session_s *session,
  uint32_t allowed_mask, unsigned int domain);
#endif
