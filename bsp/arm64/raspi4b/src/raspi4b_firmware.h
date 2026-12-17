/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_firmware.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_firmware_test_result_s
{
  uint32_t gpio_state_mask;
  uint32_t gpio_config_mask;
  bool act_led_on;
  bool pwr_led_on;
  bool sd_io_enabled;
  bool sd_vcc_enabled;
  uint32_t sd_io_uv;
  uint32_t sd_vcc_uv;
  uint32_t regulators_checked;
};

int raspi4b_firmware_discover(const void *fdt, unsigned int fdt_size,
                              uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address);
int raspi4b_firmware_initialize(void);
int raspi4b_firmware_selftest(
  struct raspi4b_firmware_test_result_s *result);
