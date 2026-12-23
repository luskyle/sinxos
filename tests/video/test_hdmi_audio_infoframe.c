/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_audio_infoframe.h"

int main(void)
{
  struct bcm2711_hdmi_audio_infoframe_s frame;

  assert(bcm2711_hdmi_audio_infoframe_build(0u, 0u, 1u, 1u, 2u, false,
                                            &frame) == -EINVAL);
  assert(bcm2711_hdmi_audio_infoframe_build(9u, 0u, 1u, 1u, 2u, false,
                                            &frame) == -EINVAL);
  assert(bcm2711_hdmi_audio_infoframe_build(2u, 0u, 16u, 1u, 2u, false,
                                            &frame) == -EINVAL);
  assert(bcm2711_hdmi_audio_infoframe_build(2u, 0u, 1u, 4u, 2u, false,
                                            &frame) == -EINVAL);
  assert(bcm2711_hdmi_audio_infoframe_build(2u, 0u, 1u, 1u, 4u, false,
                                            &frame) == -EINVAL);
  assert(bcm2711_hdmi_audio_infoframe_build(2u, 0u, 1u, 1u, 2u, false,
                                            NULL) == -EINVAL);

  assert(bcm2711_hdmi_audio_infoframe_build(2u, 0u, 1u, 1u, 2u, false,
                                            &frame) == 0);
  assert(frame.bytes[0] == 0x84u && frame.bytes[1] == 1u &&
         frame.bytes[2] == 5u && frame.bytes[3] == 0x11u &&
         frame.bytes[4] == 0x09u && frame.bytes[5] == 0u &&
         frame.bytes[6] == 0u && frame.bytes[7] == 0u &&
         frame.bytes[8] == 0u && frame.bytes[9] == 0x5cu);
  assert(frame.channels == 2u && frame.coding_type == 1u &&
         frame.sample_size == 1u && frame.sample_rate == 2u &&
         frame.level_shift == 0u && !frame.downmix_inhibit);
  assert(bcm2711_hdmi_audio_infoframe_validate(&frame) == 0);

  assert(bcm2711_hdmi_audio_infoframe_build(8u, 0x13u, 1u, 1u, 2u, true,
                                            &frame) == 0);
  assert(frame.bytes[3] == 0x17u && frame.bytes[5] == 0x13u &&
         frame.bytes[6] == 0x80u &&
         bcm2711_hdmi_audio_infoframe_validate(&frame) == 0);
  frame.bytes[9] ^= 1u;
  assert(bcm2711_hdmi_audio_infoframe_validate(&frame) == -EBADMSG);
  frame.bytes[9] ^= 1u;
  frame.bytes[1] = 2u;
  assert(bcm2711_hdmi_audio_infoframe_validate(&frame) == -EINVAL);
  frame.bytes[1] = 1u;
  frame.bytes[0] = 0u;
  assert(bcm2711_hdmi_audio_infoframe_validate(&frame) == -EINVAL);
  assert(bcm2711_hdmi_audio_infoframe_validate(NULL) == -EINVAL);

  puts("BCM2711 HDMI audio infoframe tests passed.");
  return 0;
}
