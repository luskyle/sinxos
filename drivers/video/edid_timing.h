/****************************************************************************
 * drivers/video/edid_timing.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_hdmi_timing.h"
#include "raspberrypi_edid.h"

/* Decode the first valid Detailed Timing Descriptor (DTD) in block 0. No
 * extension-block timing or display policy is inferred. */
int raspberrypi_edid_preferred_timing(
  const struct raspberrypi_edid_s *edid, uint32_t *pixel_hz,
  struct bcm2711_hdmi_timing_s *timing);
