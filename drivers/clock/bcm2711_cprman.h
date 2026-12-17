/****************************************************************************
 * drivers/clock/bcm2711_cprman.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_CPRMAN_MIN_SIZE 0x2000u

enum bcm2711_cprman_clock_e
{
  BCM2711_CPRMAN_CLOCK_TIMER = 17,
  BCM2711_CPRMAN_CLOCK_UART = 19,
  BCM2711_CPRMAN_CLOCK_VPU = 20,
  BCM2711_CPRMAN_CLOCK_V3D = 21,
  BCM2711_CPRMAN_CLOCK_ISP = 22,
  BCM2711_CPRMAN_CLOCK_H264 = 23,
  BCM2711_CPRMAN_CLOCK_VEC = 24,
  BCM2711_CPRMAN_CLOCK_HSM = 25,
  BCM2711_CPRMAN_CLOCK_SDRAM = 26,
  BCM2711_CPRMAN_CLOCK_TSENS = 27,
  BCM2711_CPRMAN_CLOCK_EMMC = 28,
  BCM2711_CPRMAN_CLOCK_PWM = 30,
  BCM2711_CPRMAN_CLOCK_GP0 = 38,
  BCM2711_CPRMAN_CLOCK_GP1 = 39,
  BCM2711_CPRMAN_CLOCK_GP2 = 40,
  BCM2711_CPRMAN_CLOCK_SMI = 42,
  BCM2711_CPRMAN_CLOCK_DPI = 44,
  BCM2711_CPRMAN_CLOCK_CAM0 = 45,
  BCM2711_CPRMAN_CLOCK_CAM1 = 46,
  BCM2711_CPRMAN_CLOCK_EMMC2 = 51
};

struct bcm2711_cprman_s
{
  volatile uint32_t *base;
  size_t size;
  uint32_t oscillator_hz;
};

struct bcm2711_cprman_clock_info_s
{
  bool enabled;
  unsigned int source;
  uint32_t parent_hz;
  uint32_t ctl;
  uint32_t div;
  uint64_t rate_hz;
};

int bcm2711_cprman_initialize(struct bcm2711_cprman_s *cprman,
                              volatile uint32_t *base, size_t size,
                              uint32_t oscillator_hz);
int bcm2711_cprman_get_clock(const struct bcm2711_cprman_s *cprman,
                             unsigned int clock_id,
                             struct bcm2711_cprman_clock_info_s *info);
int bcm2711_cprman_enable_clock(struct bcm2711_cprman_s *cprman,
                                unsigned int clock_id,
                                uint32_t max_rate_hz);
