/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_pipeline.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/video/bcm2835_framebuffer_surface.h"

#include "raspi4b_hdmi.h"
#include "raspi4b_hdmi_clocks.h"
#include "raspi4b_hvs.h"
#include "raspi4b_pixelvalve.h"
#include "drivers/video/edid_timing.h"

struct raspi4b_hdmi_pipeline_config_s
{
  unsigned int port;
  uint32_t hvs_channel;
  uint32_t dlist_dword;
};

struct raspi4b_hdmi_pipeline_s
{
  struct raspi4b_hdmi_pipeline_s *identity;
  struct raspi4b_hdmi_s hdmi;
  struct raspi4b_hdmi_clocks_s clocks;
  struct raspi4b_hvs_s hvs;
  struct raspi4b_pixelvalve_s pixelvalve;
  int last_error;
  bool ready;
  bool fault;
  bool hvs_started;
  bool clocks_started;
  bool timing_applied;
  bool phy_applied;
  bool scheduler_started;
  bool pixelvalve_started;
};

/* Bind one HDMI port to HVS output4/output5, PV2/PV4 and the existing
 * clock/timing/PHY/scheduler sessions. No MMIO, clock or IRQ access occurs. */
int raspi4b_hdmi_pipeline_initialize(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct raspi4b_hdmi_pipeline_config_s *config);

/* Start HVS, acquire HDMI clocks, prepare timing and PHY, start PV, and finally
 * enter HDMI mode. The framebuffer dimensions must match the timing. */
int raspi4b_hdmi_pipeline_start(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  const struct bcm2711_hdmi_timing_s *timing, uint32_t pixel_hz);

int raspi4b_hdmi_pipeline_start_surface(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  const struct bcm2711_hdmi_timing_s *timing, uint32_t pixel_hz);

/* Read EDID from HDMI DDC, derive the first valid Detailed Timing Descriptor
 * and start the same explicit pipeline. */
int raspi4b_hdmi_pipeline_start_edid(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  struct raspberrypi_edid_s *edid);

int raspi4b_hdmi_pipeline_start_edid_surface(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  struct raspberrypi_edid_s *edid);

/* Stop scheduler, PV, PHY, timing, HVS and finally restore HDMI clocks. */
int raspi4b_hdmi_pipeline_stop(struct raspi4b_hdmi_pipeline_s *pipeline);
int raspi4b_hdmi_pipeline_recover_close(
  struct raspi4b_hdmi_pipeline_s *pipeline);
int raspi4b_hdmi_pipeline_close(
  struct raspi4b_hdmi_pipeline_s *pipeline);
