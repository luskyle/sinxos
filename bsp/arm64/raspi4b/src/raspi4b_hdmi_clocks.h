/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_clocks.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/firmware_clock.h"
#include "drivers/gpu/bcm2711_hdmi.h"

#include "raspi4b_hdmi_resources.h"

struct raspi4b_hdmi_clocks_s
{
  struct raspi4b_hdmi_clocks_s *identity;
  struct firmware_clock_s firmware_clock;
  struct firmware_clock_session_s rate[2];
  uint32_t original_hz[2];
  uint32_t target_hz[2];
  uint32_t minimum_hz[2];
  uint32_t maximum_hz[2];
  unsigned int port;
  int last_error;
  bool ready;
  bool rate_initialized[2];
  bool rate_acquired[2];
  bool original_enabled[2];
  bool current_enabled[2];
  bool enabled_known[2];
  bool fault;
};

int raspi4b_hdmi_clocks_initialize(
  struct raspi4b_hdmi_clocks_s *clocks, unsigned int port,
  const struct firmware_clock_s *firmware_clock);
int raspi4b_hdmi_clocks_start(struct raspi4b_hdmi_clocks_s *clocks,
                              uint32_t pixel_hz);
/* True only while both clock13/14 rate sessions and HSM clock state ownership
 * are held by this session. */
bool raspi4b_hdmi_clocks_owned(
  const struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_clocks_stop(struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_clocks_recover_close(
  struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_clocks_close(struct raspi4b_hdmi_clocks_s *clocks);
