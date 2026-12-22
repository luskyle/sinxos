/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_b_decode_test.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_rpivid_b_decode_test_result_s
{
  uint32_t idr_commands;
  uint32_t p_commands;
  uint32_t b_commands;
  uint32_t idr_luma_checked;
  uint32_t idr_chroma_checked;
  uint32_t p_luma_checked;
  uint32_t p_chroma_checked;
  uint32_t b_luma_checked;
  uint32_t b_chroma_checked;
  uint32_t phase2_writes;
  uint32_t dpb_generation;
  uint64_t active1_dispatches;
  uint64_t active2_dispatches;
  bool idr_decoded;
  bool p_decoded;
  bool b_decoded;
  bool reordered;
  bool watchdog_armed;
  bool watchdog_left_armed;
  bool restored;
  int recovery_error;
};

/* Run the fixed 133-byte IDR/P/B x265 stream through three real surfaces.
 * Decode order 0,2,1 must install B in slot 2 and produce display order
 * IDR(0), B(1), P(2). The 15-second watchdog covers all three jobs; an
 * unconfirmed busy state leaves DMA memory and watchdog armed for reset. */
int raspi4b_rpivid_b_decode_selftest(
  struct raspi4b_rpivid_b_decode_test_result_s *result);
