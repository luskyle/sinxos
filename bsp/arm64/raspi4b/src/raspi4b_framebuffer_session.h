/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_session.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_framebuffer_platform.h"

struct raspi4b_framebuffer_session_s
{
  struct raspi4b_framebuffer_session_s *identity;
  struct raspi4b_framebuffer_provider_s provider;
  struct raspi4b_framebuffer_bus_s bus;
  bool ready;
};

/* Compose the current DTB board provider with a bus. Early mode is adopted
 * exactly once without another firmware allocation; requested is used only
 * when no pre-heap allocation exists (fixed-reservation normal mode).
 */
int raspi4b_framebuffer_session_initialize(
  struct raspi4b_framebuffer_session_s *session,
  const struct bcm2835_framebuffer_config_s *requested);
int raspi4b_framebuffer_session_get_surface(
  struct raspi4b_framebuffer_session_s *session,
  struct bcm2835_framebuffer_surface_s **surface);
int raspi4b_framebuffer_session_get_info(
  struct raspi4b_framebuffer_session_s *session,
  struct bcm2835_framebuffer_info_s *info);
int raspi4b_framebuffer_session_blank(
  struct raspi4b_framebuffer_session_s *session, bool blank);
int raspi4b_framebuffer_session_close(
  struct raspi4b_framebuffer_session_s *session);
int raspi4b_framebuffer_session_recover_close(
  struct raspi4b_framebuffer_session_s *session);
