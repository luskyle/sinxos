/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_display.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/video/bcm2835_framebuffer_surface.h"
#include "drivers/video/raspberrypi_edid.h"

#include "raspi4b_hdmi_hpd.h"
#include "raspi4b_hdmi_pipeline.h"
#include "raspi4b_hdmi_flip.h"
#include "raspi4b_framebuffer_session.h"
#include "raspi4b_framebuffer_dev.h"

struct raspi4b_hdmi_display_config_s
{
  struct raspi4b_hdmi_pipeline_config_s pipeline;
  const struct raspi4b_hdmi_flip_ops_s *flip_ops;
};

struct raspi4b_hdmi_display_s
{
  struct raspi4b_hdmi_display_s *identity;
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct raspi4b_hdmi_l2_controller_s l2_controller;
  struct raspi4b_hdmi_l2_s l2;
  struct raspi4b_hdmi_hpd_s hpd;
  struct raspi4b_framebuffer_session_s framebuffer;
  struct raspi4b_hdmi_flip_s flip;
  const struct raspi4b_hdmi_flip_ops_s *flip_ops;
  struct raspi4b_framebuffer_dev_s fbdev;
  struct raspberrypi_edid_s edid;
  int last_error;
  bool ready;
  bool hotplug_started;
  bool edid_valid;
  bool framebuffer_started;
  bool framebuffer_published;
  bool flip_started;
  bool flip_committed;
  bool connected;
  bool video_started;
  bool fault;
};

/* Bind HDMI pipeline and HPD resources without touching hardware. */
int raspi4b_hdmi_display_initialize(
  struct raspi4b_hdmi_display_s *display,
  const struct raspi4b_hdmi_display_config_s *config);

/* Start HPD and observe the current state, without consuming pending HPD
 * edges. If connected, read EDID and start the validated pipeline. A
 * disconnected result leaves video off and returns success with
 * *connected=false. */
int raspi4b_hdmi_display_start(
  struct raspi4b_hdmi_display_s *display,
  struct bcm2835_framebuffer_surface_s *surface,
  bool *connected);

/* Read EDID first, allocate a framebuffer matching its preferred timing,
 * then start the display pipeline. The display owns the framebuffer session
 * until stop, recover_close, or close. */
int raspi4b_hdmi_display_start_edid(
  struct raspi4b_hdmi_display_s *display,
  bool *connected);

/* Arm the active pipeline's PixelValve VFP_START source. HDMI1 shares its
 * PV4 IRQ142 line with DSI1 and therefore requires explicit quiet confirmation. */
int raspi4b_hdmi_display_arm_vsync(
  struct raspi4b_hdmi_display_s *display, bool confirm_shared_quiet);
int raspi4b_hdmi_display_disarm_vsync(
  struct raspi4b_hdmi_display_s *display);
uint32_t raspi4b_hdmi_display_take_vsync(
  struct raspi4b_hdmi_display_s *display, uint32_t mask);

int raspi4b_hdmi_display_prepare_flip(
  struct raspi4b_hdmi_display_s *display, uint32_t dlist_dword);
int raspi4b_hdmi_display_commit_flip(
  struct raspi4b_hdmi_display_s *display);
int raspi4b_hdmi_display_poll_flip(
  struct raspi4b_hdmi_display_s *display);
int raspi4b_hdmi_display_abort_flip(
  struct raspi4b_hdmi_display_s *display);

/* Consume one HPD event after start. A removed or disconnected edge stops
 * video; a connected edge invalidates the previous EDID and keeps video off
 * until the caller calls start again. */
int raspi4b_hdmi_display_service(
  struct raspi4b_hdmi_display_s *display,
  bool *connected, bool *reconnect_required);

int raspi4b_hdmi_display_stop(
  struct raspi4b_hdmi_display_s *display);
int raspi4b_hdmi_display_recover_close(
  struct raspi4b_hdmi_display_s *display);
int raspi4b_hdmi_display_close(
  struct raspi4b_hdmi_display_s *display);
