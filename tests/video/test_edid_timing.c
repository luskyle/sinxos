/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/video/edid_timing.h"

static void make_edid(struct raspberrypi_edid_s *edid)
{
  uint8_t *d = &edid->data[54];
  uint8_t timing[18];

  memset(edid, 0, sizeof(*edid));
  edid->blocks = 1u;
  edid->data[0] = 0x00;
  edid->data[1] = 0xff;
  edid->data[7] = 0x00;
  memset(timing, 0, sizeof(timing));
  timing[0] = (2500u & 0xffu);
  timing[1] = (2500u >> 8);
  timing[2] = 640u & 0xffu;
  timing[3] = 160u & 0xffu;
  timing[4] = ((640u >> 8) << 4) | (uint8_t)(160u >> 8);
  timing[5] = 480u & 0xffu;
  timing[6] = 45u & 0xffu;
  timing[7] = (uint8_t)((480u >> 8) << 4) | (uint8_t)(45u >> 8);
  timing[8] = 16u;
  timing[9] = 96u;
  timing[10] = (uint8_t)((10u << 4) | 2u);
  timing[11] = 0u;
  timing[17] = 0x1eu;
  memcpy(d, timing, sizeof(timing));
}

int main(void)
{
  struct raspberrypi_edid_s edid;
  struct bcm2711_hdmi_timing_s timing;
  uint32_t pixel_hz;

  make_edid(&edid);
  assert(raspberrypi_edid_preferred_timing(NULL, &pixel_hz, &timing) ==
         -EINVAL);
  assert(raspberrypi_edid_preferred_timing(&edid, NULL, &timing) ==
         -EINVAL);
  assert(raspberrypi_edid_preferred_timing(&edid, &pixel_hz, NULL) ==
         -EINVAL);
  edid.data[71] |= 0x20u;
  assert(raspberrypi_edid_preferred_timing(&edid, &pixel_hz, &timing) ==
         -ENOTSUP);
  make_edid(&edid);
  edid.data[71] &= ~0x18u;
  assert(raspberrypi_edid_preferred_timing(&edid, &pixel_hz, &timing) ==
         -ENOTSUP);
  make_edid(&edid);
  edid.data[54] = 0;
  edid.data[55] = 0;
  assert(raspberrypi_edid_preferred_timing(&edid, &pixel_hz, &timing) ==
         -ENOENT);
  make_edid(&edid);
  assert(raspberrypi_edid_preferred_timing(&edid, &pixel_hz, &timing) ==
         0);
  assert(pixel_hz == UINT32_C(25000000));
  assert(timing.hdisplay == 640u && timing.hsync_start == 656u &&
         timing.hsync_end == 752u && timing.htotal == 800u &&
         timing.vdisplay == 480u && timing.vsync_start == 490u &&
         timing.vsync_end == 492u && timing.vtotal == 525u);
  assert(timing.hsync_positive && timing.vsync_positive &&
         !timing.interlaced && !timing.double_clock);
  puts("EDID preferred timing tests passed.");
  return 0;
}
