/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_clock.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"
#include "raspi4b_pwm_bus.h"

/* PWM clock30 adapter for CPRMAN's fixed 54 MHz oscillator lease.  Callers
 * own the validated CPRMAN mapping and set the requested rate ceiling; this
 * adapter supplies only the platform acquire/release contract.  It grants no
 * PWM controller, GPIO, pinmux, power or consumer ownership. */
struct raspi4b_pwm_clock_s
{
  struct raspi4b_pwm_clock_s *identity;
  struct bcm2711_cprman_s *cprman;
  uint32_t max_rate_hz;
  uint32_t acquired_hz;
  bool acquired;
  struct raspi4b_pwm_platform_s platform;
};

int raspi4b_pwm_clock_initialize(struct raspi4b_pwm_clock_s *adapter,
                                 struct bcm2711_cprman_s *cprman,
                                 uint32_t max_rate_hz);
