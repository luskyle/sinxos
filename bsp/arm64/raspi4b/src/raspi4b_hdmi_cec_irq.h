/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_hdmi_cec_irq.h"

#include "raspi4b_hdmi.h"
#include "raspi4b_hdmi_l2.h"

struct raspi4b_hdmi_cec_irq_s
{
  struct raspi4b_hdmi_cec_irq_s *identity;
  struct bcm2711_hdmi_cec_irq_s irq;
  struct raspi4b_hdmi_s *hdmi;
  struct raspi4b_hdmi_l2_s *l2;
  int last_error;
  bool ready;
  bool started;
  bool parent_held;
  bool fault;
};

int raspi4b_hdmi_cec_irq_initialize(
  struct raspi4b_hdmi_cec_irq_s *owner,
  struct raspi4b_hdmi_s *hdmi, struct raspi4b_hdmi_l2_s *l2);
int raspi4b_hdmi_cec_irq_start(struct raspi4b_hdmi_cec_irq_s *owner);
int raspi4b_hdmi_cec_irq_service(struct raspi4b_hdmi_cec_irq_s *owner,
                                 uint32_t *events);
int raspi4b_hdmi_cec_irq_receive(
  struct raspi4b_hdmi_cec_irq_s *owner, uint8_t *message, size_t *length);
int raspi4b_hdmi_cec_irq_stop(struct raspi4b_hdmi_cec_irq_s *owner);
int raspi4b_hdmi_cec_irq_recover_close(
  struct raspi4b_hdmi_cec_irq_s *owner);
int raspi4b_hdmi_cec_irq_close(struct raspi4b_hdmi_cec_irq_s *owner);
