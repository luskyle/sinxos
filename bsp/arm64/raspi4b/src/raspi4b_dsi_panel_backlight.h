/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_panel_backlight.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_dsi_panel.h"
#include "raspi4b_dsi_panel_resources.h"
#include "raspi4b_pwm_session.h"

struct raspi4b_dsi_panel_backlight_s
{
  struct raspi4b_dsi_panel_backlight_s *identity;
  struct raspi4b_pwm_session_s pwm;
  int backlight_node;
  unsigned int pwm_index;
  unsigned int channel;
  uint32_t period_ns;
  uint32_t max_clock_hz;
  uint32_t range;
  int last_error;
  bool inverted;
  bool ready;
  bool active;
  bool fault;
};

/* Bind a validated active pwm-backlight PWM spec without hardware access.
 * max_clock_hz is the caller's explicit fixed/ceiling parent-rate contract
 * for the existing PWM session. No brightness table or partial brightness
 * policy is invented: on requests full duty and off requests zero duty. */
int raspi4b_dsi_panel_backlight_initialize(
  struct raspi4b_dsi_panel_backlight_s *binding,
  const struct raspi4b_dsi_panel_resources_s *resources,
  uint32_t max_clock_hz);

/* Open the exclusive PWM session, verify its parent rate and convert the DT
 * nanosecond period to a bounded cycle range. Failure retains an open session
 * when the PWM layer did so. */
int raspi4b_dsi_panel_backlight_acquire(
  struct raspi4b_dsi_panel_backlight_s *binding);

/* Set full brightness or off on the selected PWM channel using the exact DT
 * polarity. A failed apply is retained for close/recover_close. */
int raspi4b_dsi_panel_backlight_set(
  struct raspi4b_dsi_panel_backlight_s *binding, bool on);

/* Publish only the optional backlight callback; reset/supply remain NULL. */
int raspi4b_dsi_panel_backlight_sideband(
  struct raspi4b_dsi_panel_backlight_s *binding,
  struct raspi4b_dsi_panel_sideband_s *sideband);

/* Restore the original PWM snapshot while keeping the session open. */
int raspi4b_dsi_panel_backlight_restore(
  struct raspi4b_dsi_panel_backlight_s *binding);
/* Restore/close the PWM session to release all hardware but preserve the
 * validated descriptor so acquire may open it again. */
int raspi4b_dsi_panel_backlight_release(
  struct raspi4b_dsi_panel_backlight_s *binding);
int raspi4b_dsi_panel_backlight_close(
  struct raspi4b_dsi_panel_backlight_s *binding);
int raspi4b_dsi_panel_backlight_recover_close(
  struct raspi4b_dsi_panel_backlight_s *binding);
