/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_bus_dtb.h"

#define RASPI4B_PWM_CHANNELS 2u

struct raspi4b_pwm_resources_s
{
  uintptr_t base;
  size_t size;
  uintptr_t gpio_base;
  size_t gpio_size; /* Original provider range, never extended here. */
  unsigned int instance; /* 0 or1 selects PWM0 or PWM1. */
  unsigned int clock_id; /* CPRMAN clock30. */
  uint32_t assigned_rate_hz; /* DTB advertisement only, not a clock lease. */
  unsigned int channel_mask; /* Only routed channels have pin entries. */
  int node;
  int clock_node;
  int gpio_node;
  struct raspi4b_bus_pin_s pins[RASPI4B_PWM_CHANNELS];
};

/* Pure DTB description for an enabled Pi 4B BCM2835-compatible PWM0/PWM1.
 * Validates exact 0x28 mapping, CPRMAN clock30, optional assigned clock/rate
 * consistency, #pwm-cells=3, no DMA property, one default pin route for each
 * selected channel, and declared pin/GPIO/MMIO conflicts. Legal external
 * routes are the manual's GPIO12/13/18/19/40/41/45 entries; internal-only
 * GPIO52/53 are rejected. Assigned rates and the nominal 50MHz advertisement
 * do not grant a continuous fixed or upper-bound parent clock. The blob and
 * output stay unchanged on failure. No MMIO, clock/pin/GPIO acquisition,
 * pinctrl write, DTB modification, output or OS registration occurs.
 */
int raspi4b_pwm_resources(const void *fdt, unsigned int fdt_size,
                           unsigned int instance,
                           struct raspi4b_pwm_resources_s *resources);
