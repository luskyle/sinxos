/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_audio_infoframe.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_audio_infoframe.h"

#define INFOFRAME_HEADER 0x84u
#define INFOFRAME_VERSION 1u
#define INFOFRAME_LENGTH 5u
#define INFOFRAME_CHANNELS_MASK 0x07u
#define INFOFRAME_CODING_SHIFT 4u
#define INFOFRAME_SAMPLE_SIZE_MASK 0x03u
#define INFOFRAME_SAMPLE_RATE_MASK 0x0cu
#define INFOFRAME_SAMPLE_RATE_SHIFT 2u
#define INFOFRAME_LEVEL_SHIFT 4u

static uint8_t checksum(const uint8_t *bytes, unsigned int length)
{
  uint8_t sum = 0u;
  unsigned int i;

  for (i = 0u; i < length; i++)
    {
      sum = (uint8_t)(sum + bytes[i]);
    }
  return (uint8_t)(0u - sum);
}

int bcm2711_hdmi_audio_infoframe_build(
  uint8_t channels, uint8_t channel_allocation, uint8_t coding_type,
  uint8_t sample_size, uint8_t sample_rate, bool downmix_inhibit,
  struct bcm2711_hdmi_audio_infoframe_s *frame)
{
  struct bcm2711_hdmi_audio_infoframe_s result;

  if (frame == NULL || channels == 0u || channels > 8u ||
      coding_type > 15u || sample_size > 3u || sample_rate > 3u)
    {
      return -EINVAL;
    }
  memset(&result, 0, sizeof(result));
  result.bytes[0] = INFOFRAME_HEADER;
  result.bytes[1] = INFOFRAME_VERSION;
  result.bytes[2] = INFOFRAME_LENGTH;
  result.bytes[3] = (uint8_t)((channels - 1u) &
                              INFOFRAME_CHANNELS_MASK);
  result.bytes[3] |= (uint8_t)(coding_type << INFOFRAME_CODING_SHIFT);
  result.bytes[4] = (uint8_t)(sample_size & INFOFRAME_SAMPLE_SIZE_MASK);
  result.bytes[4] |= (uint8_t)(sample_rate << INFOFRAME_SAMPLE_RATE_SHIFT);
  result.bytes[5] = channel_allocation;
  result.bytes[6] = (uint8_t)(downmix_inhibit ? 0x80u : 0u);
  result.bytes[7] = 0u;
  result.bytes[8] = 0u;
  result.bytes[9] = checksum(result.bytes, 9u);
  result.channels = channels;
  result.coding_type = coding_type;
  result.sample_size = sample_size;
  result.sample_rate = sample_rate;
  result.channel_allocation = channel_allocation;
  result.downmix_inhibit = downmix_inhibit;
  result.level_shift = (uint8_t)(result.bytes[4] >> INFOFRAME_LEVEL_SHIFT);
  *frame = result;
  return 0;
}

int bcm2711_hdmi_audio_infoframe_validate(
  const struct bcm2711_hdmi_audio_infoframe_s *frame)
{
  uint8_t sum = 0u;
  unsigned int i;

  if (frame == NULL || frame->bytes[0] != INFOFRAME_HEADER ||
      frame->bytes[1] != INFOFRAME_VERSION ||
      frame->bytes[2] != INFOFRAME_LENGTH ||
      ((frame->bytes[3] & INFOFRAME_CHANNELS_MASK) + 1u) > 8u ||
      frame->channels != (uint8_t)((frame->bytes[3] &
                                    INFOFRAME_CHANNELS_MASK) + 1u))
    {
      return -EINVAL;
    }
  for (i = 0u; i < BCM2711_HDMI_AUDIO_INFOFRAME_SIZE; i++)
    {
      sum = (uint8_t)(sum + frame->bytes[i]);
    }
  if (sum != 0u)
    {
      return -EBADMSG;
    }
  return 0;
}
