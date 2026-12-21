/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_audio.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/i2s/bcm2835_i2s_dev.h"
#include "raspi4b_i2s_device.h"

struct raspi4b_i2s_audio_s
{
  struct raspi4b_i2s_device_s device;
  struct bcm2835_i2s_dev_s stream;
  unsigned int source;
  bool registered;
  bool ready;
};

/* Establish the board-discovered device and register its exclusive 0666
 * character stream at /dev/i2s0. Initialization does not call apply or enable
 * audio. On stream fault recovery the wrapper closes the faulted board device
 * and reinitializes it from the same source before allowing configuration.
 * No boot entry or parent-PLL lease is created here.
 */
int raspi4b_i2s_audio_initialize(struct raspi4b_i2s_audio_s *audio,
                                 unsigned int source);
/* Unregister the stream first; busy opens leave both layers unchanged. A
 * platform close failure retains the initialized device for recover_close.
 */
int raspi4b_i2s_audio_close(struct raspi4b_i2s_audio_s *audio);
int raspi4b_i2s_audio_recover_close(struct raspi4b_i2s_audio_s *audio);
