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
#include "raspi4b_pixelvalve_irq.h"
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
  struct bcm2711_pixelvalve_events_s vsync_events;
  struct raspi4b_pixelvalve_irq_s vsync_irq;
  int last_error;
  uint64_t flip_vsync_service;
  bool ready;
  bool fault;
  bool hvs_started;
  bool clocks_started;
  bool timing_applied;
  bool phy_applied;
  bool scheduler_started;
  bool pixelvalve_started;
  bool vsync_armed;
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

/* After a fully active HDMI0/1 pipeline, own its PV2/PV4 VFP_START source and
 * enable the exclusive GIC IRQ. HDMI1 shares IRQ142 with DSI1, so the caller
 * must confirm the other owner is quiet before arming it. */
int raspi4b_hdmi_pipeline_arm_vsync(
  struct raspi4b_hdmi_pipeline_s *pipeline, bool confirm_shared_quiet);
int raspi4b_hdmi_pipeline_disarm_vsync(
  struct raspi4b_hdmi_pipeline_s *pipeline);
uint32_t raspi4b_hdmi_pipeline_take_vsync(
  struct raspi4b_hdmi_pipeline_s *pipeline, uint32_t mask);

/* Stage and commit a same-format framebuffer into a non-overlapping DList
 * slot. A new VFP_START service after commit is required before DISPLACT
 * confirmation. While a committed flip is pending, callers must retain
 * both framebuffers and the display lists. */
int raspi4b_hdmi_pipeline_prepare_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  uint32_t dlist_dword);
int raspi4b_hdmi_pipeline_prepare_flip_surface(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  uint32_t dlist_dword);
int raspi4b_hdmi_pipeline_commit_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline);
int raspi4b_hdmi_pipeline_poll_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline);
int raspi4b_hdmi_pipeline_abort_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline);

/* Stop scheduler, PV, PHY, timing, HVS and finally restore HDMI clocks. */
int raspi4b_hdmi_pipeline_stop(struct raspi4b_hdmi_pipeline_s *pipeline);
int raspi4b_hdmi_pipeline_recover_close(
  struct raspi4b_hdmi_pipeline_s *pipeline);
int raspi4b_hdmi_pipeline_close(
  struct raspi4b_hdmi_pipeline_s *pipeline);
