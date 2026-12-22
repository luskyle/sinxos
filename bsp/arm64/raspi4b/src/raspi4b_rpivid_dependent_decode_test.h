/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_dependent_decode_test.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_rpivid_decode_test_result_s
{
  uint32_t luma_checked;
  uint32_t chroma_checked;
  uint32_t commands;
  uint32_t phase2_writes;
  uint64_t active1_dispatches;
  uint64_t active2_dispatches;
  bool decoded;
  bool pixels_verified;
  bool watchdog_armed;
  bool watchdog_left_armed;
  bool restored;
  int recovery_error;
};

/* Real-hardware diagnostic using the fixed 332-byte dependent-WPP fixture. It
 * requires the HEVC clock/IRQ path, allocates real 64-byte aligned buffers,
 * arms the PM watchdog before submission, runs phase-1 then phase-2 within a
 * bounded poll, verifies the black-frame active samples and restores all
 * healthy owners. Any unconfirmed hardware stop deliberately leaves the
 * watchdog armed for reset instead of returning unsafe. */
int raspi4b_rpivid_dependent_decode_selftest(
  struct raspi4b_rpivid_decode_test_result_s *result);
