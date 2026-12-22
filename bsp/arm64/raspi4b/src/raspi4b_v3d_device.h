/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_device.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_v3d_device.h"
#include "raspi4b_v3d_reset.h"

struct raspi4b_v3d_device_s
{
  struct bcm2711_v3d_device_s device;
  struct raspi4b_v3d_reset_s reset;
  struct raspi_firmware_power_s *power;
  struct firmware_clock_s clock;
  struct raspi4b_v3d_probe_result_s probe;
};

struct raspi4b_v3d_device_test_result_s
{
  struct bcm2711_v3d_identity_s identity;
  bool powered_on;
  bool clocked_on;
  bool restored;
  int recovery_error;
};

int raspi4b_v3d_device_initialize(struct raspi4b_v3d_device_s *session);
int raspi4b_v3d_device_start(struct raspi4b_v3d_device_s *session);
int raspi4b_v3d_device_restore(struct raspi4b_v3d_device_s *session);
int raspi4b_v3d_device_close(struct raspi4b_v3d_device_s *session);
int raspi4b_v3d_device_recover_close(struct raspi4b_v3d_device_s *session);

/* Explicit real-hardware transaction: power domain1 and clock5 on when they
 * were originally off, reset/ASB, read identity, and restore the original
 * domain, clock and reset state. A disabled stock DTB node returns -ENODEV
 * before firmware or MMIO access. */
int raspi4b_v3d_device_selftest(
  struct raspi4b_v3d_device_test_result_s *result);
