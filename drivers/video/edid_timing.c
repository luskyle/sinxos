/****************************************************************************
 * drivers/video/edid_timing.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "edid_timing.h"

#define EDID_DTD_START 54u
#define EDID_DTD_STEREO 0x20u

static bool valid_dtd(const uint8_t *descriptor)
{
  return descriptor[0] != 0u || descriptor[1] != 0u;
}

int raspberrypi_edid_preferred_timing(
  const struct raspberrypi_edid_s *edid, uint32_t *pixel_hz,
  struct bcm2711_hdmi_timing_s *timing)
{
  const uint8_t *descriptor;
  uint32_t pixels_per_10000;
  uint32_t hactive;
  uint32_t hblank;
  uint32_t vactive;
  uint32_t vblank;
  uint32_t hsync_offset;
  uint32_t hsync_width;
  uint32_t vsync_offset;
  uint32_t vsync_width;
  uint32_t clock_hz;

  if (edid == NULL || pixel_hz == NULL || timing == NULL ||
      edid->blocks == 0u || edid->data[0] != 0u ||
      edid->data[1] != 0xffu || edid->data[7] != 0u)
    {
      return -EINVAL;
    }
  descriptor = &edid->data[EDID_DTD_START];
  if (!valid_dtd(descriptor))
    {
      return -ENOENT;
    }
  if ((descriptor[17] & EDID_DTD_STEREO) != 0u ||
      (descriptor[17] & 0x18u) == 0u)
    {
      return -ENOTSUP;
    }
  pixels_per_10000 = descriptor[0] | (uint32_t)descriptor[1] << 8;
  if (pixels_per_10000 == 0u || pixels_per_10000 > 65535u)
    {
      return -ERANGE;
    }
  clock_hz = pixels_per_10000 * 10000u;
  hactive = descriptor[2] | (uint32_t)(descriptor[4] & 0xf0u) << 4u;
  hblank = descriptor[3] | (uint32_t)(descriptor[4] & 0x0fu) << 8u;
  vactive = descriptor[5] | (uint32_t)(descriptor[7] & 0xf0u) << 4u;
  vblank = descriptor[6] | (uint32_t)(descriptor[7] & 0x0fu) << 8u;
  hsync_offset = (uint32_t)descriptor[8] |
                 (uint32_t)(descriptor[11] & 0xc0u) << 2u;
  hsync_width = (uint32_t)descriptor[9] |
                (uint32_t)(descriptor[11] & 0x30u) << 4u;
  vsync_offset = (uint32_t)(descriptor[10] >> 4) |
                 (uint32_t)(descriptor[11] & 0x0cu) << 2u;
  vsync_width = (uint32_t)(descriptor[10] & 0x0fu) |
                (uint32_t)(descriptor[11] & 0x03u) << 4u;
  if (hactive == 0u || hblank == 0u || vactive == 0u ||
      vblank == 0u || hsync_width == 0u || vsync_width == 0u ||
      hsync_offset + hsync_width >= hactive + hblank ||
      vsync_offset + vsync_width >= vactive + vblank ||
      descriptor[17] == 0u)
    {
      return -ERANGE;
    }
  timing->hdisplay = hactive;
  timing->hsync_start = hactive + hsync_offset;
  timing->hsync_end = timing->hsync_start + hsync_width;
  timing->htotal = hactive + hblank;
  timing->vdisplay = vactive;
  timing->vsync_start = vactive + vsync_offset;
  timing->vsync_end = timing->vsync_start + vsync_width;
  timing->vtotal = vactive + vblank;
  timing->hsync_positive = (descriptor[17] & 0x02u) != 0u;
  timing->vsync_positive = (descriptor[17] & 0x04u) != 0u;
  timing->interlaced = (descriptor[17] & 0x80u) != 0u;
  timing->double_clock = false;
  *pixel_hz = clock_hz;
  return 0;
}
