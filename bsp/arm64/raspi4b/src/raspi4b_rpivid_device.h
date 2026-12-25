/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_device.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/firmware_clock.h"
#include "drivers/media/bcm2711_rpivid_device.h"
#include "raspi4b_rpivid_resources.h"

struct raspi4b_rpivid_device_s
{
  struct bcm2711_rpivid_device_s device;
  struct firmware_clock_state_session_s clock;
  struct raspi4b_rpivid_resources_s resources;
};

struct raspi4b_rpivid_device_test_result_s
{
  struct bcm2711_rpivid_identity_s identity;
  bool clocked_on;
  bool clock_cycled;
  bool restored;
  int recovery_error;
};

int raspi4b_rpivid_device_initialize(
  struct raspi4b_rpivid_device_s *session);
int raspi4b_rpivid_device_start(struct raspi4b_rpivid_device_s *session);
int raspi4b_rpivid_device_cycle_clock(
  struct raspi4b_rpivid_device_s *session);
int raspi4b_rpivid_device_restore(struct raspi4b_rpivid_device_s *session);
int raspi4b_rpivid_device_close(struct raspi4b_rpivid_device_s *session);
int raspi4b_rpivid_device_recover_close(
  struct raspi4b_rpivid_device_s *session);
int raspi4b_rpivid_device_selftest(
  struct raspi4b_rpivid_device_test_result_s *result);
