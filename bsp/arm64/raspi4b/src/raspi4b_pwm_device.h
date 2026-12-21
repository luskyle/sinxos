/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_device.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_pwm_clock.h"

struct raspi4b_pwm_device_config_s
{
  struct bcm2711_cprman_s *cprman;
  uint32_t max_clock_hz;
  uintptr_t mmio_base;
  size_t mmio_size;
  struct raspi4b_pwm_io_s io;
};

struct raspi4b_pwm_device_s
{
  struct raspi4b_pwm_device_s *identity;
  struct raspi4b_pwm_bus_s bus;
  struct raspi4b_pwm_clock_s clock;
  unsigned int instance;
  bool ready;
  bool fault;
};

/* Compose one validated Pi 4B PWM instance with the board's resident writable
 * pinctrl, exact original pins, concrete PWM IO and CPRMAN fixed oscillator
 * clock adapter. No hardware output is enabled and no boot entry exists. */
int raspi4b_pwm_device_initialize(struct raspi4b_pwm_device_s *device,
                                  unsigned int instance,
                                  const struct raspi4b_pwm_device_config_s *config);
#ifdef CONFIG_RASPI4B_PWM_BOARD
int raspi4b_pwm_device_initialize_board(
  struct raspi4b_pwm_device_s *device, unsigned int instance,
  uint32_t max_clock_hz);
#endif
int raspi4b_pwm_device_apply(struct raspi4b_pwm_device_s *device,
                             const struct bcm2711_pwm_config_s *config);
int raspi4b_pwm_device_restore(struct raspi4b_pwm_device_s *device);
int raspi4b_pwm_device_close(struct raspi4b_pwm_device_s *device);
int raspi4b_pwm_device_recover_close(struct raspi4b_pwm_device_s *device);
