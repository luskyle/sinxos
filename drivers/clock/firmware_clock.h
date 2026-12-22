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

struct firmware_clock_limits_s
{
  uint32_t minimum_hz;
  uint32_t configured_hz; /* Configured value, not a measurement. */
  uint32_t maximum_hz;
};

int firmware_clock_initialize(struct firmware_clock_s *clock,
                              uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address);
int firmware_clock_get_rate(struct firmware_clock_s *clock,
                            unsigned int clock_id, uint32_t *rate_hz);
/* Query the firmware's measured rate after clamp/throttle/divider effects.
 * This is still a point-in-time observation, not a continuous guarantee. */
int firmware_clock_get_measured_rate(struct firmware_clock_s *clock,
                                     unsigned int clock_id,
                                     uint32_t *rate_hz);
int firmware_clock_get_state(struct firmware_clock_s *clock,
                             unsigned int clock_id, bool *enabled);
int firmware_clock_get_max_rate(struct firmware_clock_s *clock,
                                unsigned int clock_id, uint32_t *rate_hz);
int firmware_clock_get_min_rate(struct firmware_clock_s *clock,
                                unsigned int clock_id, uint32_t *rate_hz);
/* Read max/min, configured rate, then min/max again. Reject changing or
 * inconsistent ranges; publish only on success. Five bounded queries,
 * no clock writes. This is observation of advertised limits, NOT a lease,
 * proof of continuous clock stability, or protection against ABA changes.
 */
int firmware_clock_get_limits(struct firmware_clock_s *clock,
                               unsigned int clock_id,
                               struct firmware_clock_limits_s *limits);
/* Request a configured rate after validating the current advertised limits.
 * Firmware may clamp the request; actual_hz is published only after the SET
 * response and a subsequent GET_CLOCK_RATE agree, and it reports the clamped
 * configured rate rather than a measured rate. This stateless write is not a
 * clock lease, has no automatic rollback, and requires the caller to serialize
 * the clock ID and retain its own previous-rate recovery policy. A mailbox
 * error, malformed SET response or post-write read failure leaves the physical
 * result uncertain;
 * do not blindly retry or assume the old rate remains active. */
int firmware_clock_set_rate(struct firmware_clock_s *clock,
                            unsigned int clock_id, uint32_t requested_hz,
                            uint32_t *actual_hz);
