/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_p_decode_test.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_rpivid_p_decode_test_result_s
{
  uint32_t idr_commands;
  uint32_t idr_luma_checked;
  uint32_t idr_chroma_checked;
  uint32_t p_commands;
  uint32_t p_luma_checked;
  uint32_t p_chroma_checked;
  uint32_t reference_luma_checked;
  uint32_t reference_chroma_checked;
  uint32_t phase2_writes;
  uint32_t dpb_generation;
  uint64_t active1_dispatches;
  uint64_t active2_dispatches;
  bool idr_decoded;
  bool p_decoded;
  bool reference_preserved;
  bool watchdog_armed;
  bool watchdog_left_armed;
  bool restored;
  int recovery_error;
};

/* Run the fixed 116-byte two-frame x265 stream on a Pi 4B with two real
 * output/auxiliary surfaces. The first job must install POC 0 in DPB slot 0;
 * the second must reference slot 0, install POC 1 in slot 1 and preserve the
 * reference output. All hardware owners are restored on success, while an
 * unconfirmed busy state leaves the 15-second PM watchdog armed for reset. */
int raspi4b_rpivid_p_decode_selftest(
  struct raspi4b_rpivid_p_decode_test_result_s *result);
