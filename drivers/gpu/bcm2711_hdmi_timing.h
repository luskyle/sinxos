/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_timing.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

struct bcm2711_hdmi_timing_s
{
  uint32_t hdisplay;
  uint32_t hsync_start;
  uint32_t hsync_end;
  uint32_t htotal;
  uint32_t vdisplay;
  uint32_t vsync_start;
  uint32_t vsync_end;
  uint32_t vtotal;
  bool hsync_positive;
  bool vsync_positive;
  bool interlaced;
  bool double_clock;
};

struct bcm2711_hdmi_timing_plan_s
{
  uint32_t horza;
  uint32_t horzb;
  uint32_t verta;
  uint32_t vertb_even;
  uint32_t vertb_odd;
  uint32_t misc_control;
  uint32_t vid_control;
  uint32_t scheduler_prepare;
  uint32_t scheduler_mode;
};

/* Derive the exact BCM2711 VC5 HDMI0/HDMI1 HORZ/VERT/MISC/VID_CTL/scheduler
 * values from one mode. No hardware access or clock operation is performed.
 * htotal >> (2 - pixel_repeat) and VERTB0/1 interlaced handling follow Linux
 * v6.6 vc5_hdmi_set_timings. Every field is checked against its actual bit
 * width before the output is published. */
int bcm2711_hdmi_timing_plan(unsigned int port,
                             const struct bcm2711_hdmi_timing_s *timing,
                             struct bcm2711_hdmi_timing_plan_s *plan);
