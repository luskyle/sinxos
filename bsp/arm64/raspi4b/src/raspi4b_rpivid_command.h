/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_command.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2711_rpivid_command.h"

struct raspi4b_rpivid_command_s
{
  struct bcm2711_rpivid_command_s command;
};

struct raspi4b_rpivid_command_test_result_s
{
  uint32_t commands;
  uint32_t used_bytes;
  uint32_t padded_bytes;
  bool sealed;
  bool rejected_start;
  bool rejected_phase2;
  bool rejected_version;
  bool plan_ok;
  bool prob_ok;
  bool bitstream_ok;
  bool sps_ok;
  bool pps_ok;
  bool slice_ok;
  bool job_ok;
  bool phase2_ok;
  bool buffers_ok;
  bool runner_ok;
  bool native_bound;
  bool reset;
  int recovery_error;
};

int raspi4b_rpivid_command_initialize(
  struct raspi4b_rpivid_command_s *session, uint8_t *buffer,
  uint64_t device_address, size_t capacity);
int raspi4b_rpivid_command_reset(
  struct raspi4b_rpivid_command_s *session);
int raspi4b_rpivid_command_close(
  struct raspi4b_rpivid_command_s *session);
int raspi4b_rpivid_command_selftest(
  struct raspi4b_rpivid_command_test_result_s *result);
