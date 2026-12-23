/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_service.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_hdmi.h"
#include "raspi4b_hdmi_cec_dev.h"
#include "raspi4b_hdmi_cec_runtime.h"
#include "raspi4b_hdmi_l2.h"

struct raspi4b_hdmi_cec_service_s
{
  struct raspi4b_hdmi_cec_service_s *identity;
  struct raspi4b_hdmi_s hdmi;
  struct raspi4b_hdmi_l2_controller_s l2_controller;
  struct raspi4b_hdmi_l2_s l2;
  struct raspi4b_hdmi_cec_runtime_s runtime;
  struct raspi4b_hdmi_cec_dev_s device;
  int last_error;
  bool ready;
  bool bound;
  bool fault;
};

int raspi4b_hdmi_cec_service_initialize(
  struct raspi4b_hdmi_cec_service_s *service, unsigned int port);
int raspi4b_hdmi_cec_service_close(
  struct raspi4b_hdmi_cec_service_s *service);
int raspi4b_hdmi_cec_service_recover_close(
  struct raspi4b_hdmi_cec_service_s *service);
