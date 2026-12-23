/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_audio_infoframe.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define BCM2711_HDMI_AUDIO_INFOFRAME_SIZE 10u
#define BCM2711_HDMI_AUDIO_INFOFRAME_PACKET_ID 0x84u

struct bcm2711_hdmi_audio_infoframe_s
{
  uint8_t bytes[BCM2711_HDMI_AUDIO_INFOFRAME_SIZE];
  uint8_t channels;
  uint8_t coding_type;
  uint8_t sample_size;
  uint8_t sample_rate;
  uint8_t channel_allocation;
  uint8_t level_shift;
  bool downmix_inhibit;
};

/* Build the CEA-861 Audio InfoFrame body used by the VC5 HDMI packet RAM.
 * channel_count is 1..8, channel_allocation is the packed Speaker Allocation
 * byte, and sample_rate uses the CEA-861 code (0=unknown, 1=44.1k, 2=48k). */
int bcm2711_hdmi_audio_infoframe_build(
  uint8_t channels, uint8_t channel_allocation, uint8_t coding_type,
  uint8_t sample_size, uint8_t sample_rate, bool downmix_inhibit,
  struct bcm2711_hdmi_audio_infoframe_s *frame);

/* Validate a constructed frame, including header, length and checksum. */
int bcm2711_hdmi_audio_infoframe_validate(
  const struct bcm2711_hdmi_audio_infoframe_s *frame);
