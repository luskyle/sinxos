/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_l2.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_hdmi_l2.h"

#include "raspi4b_hdmi_resources.h"

struct raspi4b_hdmi_l2_controller_s
{
  struct raspi4b_hdmi_l2_controller_s *identity;
  struct bcm2711_hdmi_l2_s controller;
  uintptr_t base;
  size_t size;
  int last_error;
  bool ready;
};

struct raspi4b_hdmi_l2_s
{
  struct raspi4b_hdmi_l2_s *identity;
  struct raspi4b_hdmi_l2_controller_s *controller;
  struct bcm2711_hdmi_l2_session_s session;
  unsigned int port;
  int last_error;
  bool ready;
  bool fault;
};

/* Bind only the exact validated L2 window shared by the active HDMI ports. */
int raspi4b_hdmi_l2_controller_initialize(
  struct raspi4b_hdmi_l2_controller_s *controller,
  const struct raspi4b_hdmi_resources_s *resources);
int raspi4b_hdmi_l2_initialize(struct raspi4b_hdmi_l2_s *session,
                               struct raspi4b_hdmi_l2_controller_s *controller,
                               unsigned int port);
int raspi4b_hdmi_l2_start(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_mask(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_clear(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_unmask(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_take(struct raspi4b_hdmi_l2_s *session,
                         uint32_t *pending);
int raspi4b_hdmi_l2_stop(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_recover_close(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_close(struct raspi4b_hdmi_l2_s *session);
int raspi4b_hdmi_l2_controller_parent_attach(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_enable(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_disable(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_detach(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_controller_parent_recover_close(
  struct raspi4b_hdmi_l2_controller_s *controller);
int raspi4b_hdmi_l2_set_dispatch(struct raspi4b_hdmi_l2_s *session,
                                 bcm2711_hdmi_l2_dispatch_t dispatch,
                                 void *context);
int raspi4b_hdmi_l2_controller_close(
  struct raspi4b_hdmi_l2_controller_s *controller);
