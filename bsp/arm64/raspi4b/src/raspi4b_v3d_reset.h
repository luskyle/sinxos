/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_reset.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/firmware_clock.h"
#include "drivers/gpu/bcm2711_v3d_reset.h"
#include "drivers/power/raspi_firmware_power.h"
#include "raspi4b_v3d.h"

struct raspi4b_v3d_reset_s
{
  struct bcm2711_v3d_reset_s controller;
  struct raspi_firmware_power_s *power;
  struct firmware_clock_s clock;
};

struct raspi4b_v3d_reset_test_result_s
{
  struct bcm2711_v3d_identity_s before;
  struct bcm2711_v3d_identity_s after;
  uint32_t bridge_id;
  unsigned int resets;
  bool restored;
  int recovery_error;
};

int raspi4b_v3d_reset_initialize(struct raspi4b_v3d_reset_s *session);
int raspi4b_v3d_reset_execute(struct raspi4b_v3d_reset_s *session);
int raspi4b_v3d_reset_restore(struct raspi4b_v3d_reset_s *session);
int raspi4b_v3d_reset_close(struct raspi4b_v3d_reset_s *session);
int raspi4b_v3d_reset_recover_close(struct raspi4b_v3d_reset_s *session);

/* Explicit real-hardware diagnostic. A disabled/absent stock DTB node returns
 * -ENODEV before any MMIO access. With an enabled node, read identity, issue
 * one reset, read identity again, and restore the original register snapshot. */
int raspi4b_v3d_reset_selftest(
  struct raspi4b_v3d_reset_test_result_s *result);
