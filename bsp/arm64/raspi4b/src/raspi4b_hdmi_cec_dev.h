/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_dev.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2711_hdmi_cec_dev.h"

#include "raspi4b_hdmi_cec_runtime.h"

struct raspi4b_hdmi_cec_dev_s
{
  struct raspi4b_hdmi_cec_dev_s *identity;
  struct bcm2711_hdmi_cec_dev_s device;
  struct raspi4b_hdmi_cec_runtime_s *runtime;
  int last_error;
  bool ready;
  bool registered;
  bool fault;
};

int raspi4b_hdmi_cec_dev_initialize(
  struct raspi4b_hdmi_cec_dev_s *owner,
  struct raspi4b_hdmi_cec_runtime_s *runtime);
int raspi4b_hdmi_cec_dev_close(
  struct raspi4b_hdmi_cec_dev_s *owner);
int raspi4b_hdmi_cec_dev_recover_close(
  struct raspi4b_hdmi_cec_dev_s *owner);
