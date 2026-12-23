/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_dvp.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_dvp.h"

#define RASPI4B_HDMI_DVP_BASE UINT32_C(0xfef00000)
#define RASPI4B_HDMI_DVP_SIZE 0x10u

struct raspi4b_hdmi_dvp_controller_s
{
  struct raspi4b_hdmi_dvp_controller_s *identity;
  struct bcm2711_dvp_s controller;
  bool ready;
};

struct raspi4b_hdmi_dvp_s
{
  struct raspi4b_hdmi_dvp_s *identity;
  struct raspi4b_hdmi_dvp_controller_s *controller;
  struct bcm2711_dvp_lease_s lease;
  unsigned int port;
  int last_error;
  bool ready;
  bool fault;
};

int raspi4b_hdmi_dvp_controller_initialize(
  struct raspi4b_hdmi_dvp_controller_s *controller);
int raspi4b_hdmi_dvp_initialize(struct raspi4b_hdmi_dvp_s *dvp,
                                struct raspi4b_hdmi_dvp_controller_s *controller,
                                unsigned int port);
/* Take this port's active-low MISC_CONFIG gate lease and enable the gate. */
int raspi4b_hdmi_dvp_start(struct raspi4b_hdmi_dvp_s *dvp);
int raspi4b_hdmi_dvp_stop(struct raspi4b_hdmi_dvp_s *dvp);
int raspi4b_hdmi_dvp_recover_close(struct raspi4b_hdmi_dvp_s *dvp);
int raspi4b_hdmi_dvp_close(struct raspi4b_hdmi_dvp_s *dvp);
int raspi4b_hdmi_dvp_controller_close(
  struct raspi4b_hdmi_dvp_controller_s *controller);
/* The reset provider has no pulse width; this returns -ENOTSUP. */
int raspi4b_hdmi_dvp_reset(struct raspi4b_hdmi_dvp_s *dvp);
