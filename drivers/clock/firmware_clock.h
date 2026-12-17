/****************************************************************************
 * drivers/clock/firmware_clock.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

enum firmware_clock_id_e
{
  FIRMWARE_CLOCK_EMMC = 1,
  FIRMWARE_CLOCK_UART = 2,
  FIRMWARE_CLOCK_ARM = 3,
  FIRMWARE_CLOCK_CORE = 4,
  FIRMWARE_CLOCK_V3D = 5,
  FIRMWARE_CLOCK_H264 = 6,
  FIRMWARE_CLOCK_ISP = 7,
  FIRMWARE_CLOCK_SDRAM = 8,
  FIRMWARE_CLOCK_PIXEL = 9,
  FIRMWARE_CLOCK_PWM = 10,
  FIRMWARE_CLOCK_HEVC = 11,
  FIRMWARE_CLOCK_EMMC2 = 12,
  FIRMWARE_CLOCK_M2MC = 13,
  FIRMWARE_CLOCK_PIXEL_BVB = 14,
  FIRMWARE_CLOCK_VEC = 15,
  FIRMWARE_CLOCK_COUNT = 16
};

struct firmware_clock_s
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
};

int firmware_clock_initialize(struct firmware_clock_s *clock,
                              uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address);
int firmware_clock_get_rate(struct firmware_clock_s *clock,
                            unsigned int clock_id, uint32_t *rate_hz);
int firmware_clock_get_state(struct firmware_clock_s *clock,
                             unsigned int clock_id, bool *enabled);
int firmware_clock_get_max_rate(struct firmware_clock_s *clock,
                                unsigned int clock_id, uint32_t *rate_hz);
int firmware_clock_get_min_rate(struct firmware_clock_s *clock,
                                unsigned int clock_id, uint32_t *rate_hz);
