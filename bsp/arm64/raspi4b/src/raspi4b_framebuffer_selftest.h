/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_selftest.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

struct raspi4b_framebuffer_selftest_s
{
  uint32_t bus_address;
  uint32_t size_bytes;
  uint32_t pitch_bytes;
  uint32_t width;
  uint32_t height;
  uint32_t sample_checksum;
};

/* Default-off dedicated diagnostic: adopt/start once, draw eight solid bars,
 * flush the complete buffer, and verify sampled pixels through the CPU surface.
 * The session remains open so the pattern is visible after return. Software
 * success does not prove a connected display or physical link accepted it.
 */
int raspi4b_framebuffer_selftest(
  struct raspi4b_framebuffer_selftest_s *result);
int raspi4b_framebuffer_selftest_stop(void);
