/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_tone.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define RASPI4B_I2S_TONE_FRAMES 4800u

struct raspi4b_i2s_tone_result_s
{
  unsigned int frames_written;
  unsigned int writes;
  int error;
  bool restored;
};

/* Dedicated hardware diagnostic: initialize board source xosc, apply 48 kHz
 * 16-bit stereo TX, write a bounded square wave as frame-packed FIFO words,
 * then restore and close. No receiver verification is performed. A failure
 * retains the resident device for reboot recovery. Not called unless the
 * explicit RASPI4B_I2S_TONE configuration is selected.
 */
int raspi4b_i2s_tone_run(struct raspi4b_i2s_tone_result_s *result);
