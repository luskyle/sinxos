/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_protocol.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_hdmi_cec_protocol.h"

#include "raspi4b_hdmi.h"
#include "raspi4b_hdmi_cec_irq.h"

struct raspi4b_hdmi_cec_protocol_s
{
  struct raspi4b_hdmi_cec_protocol_s *identity;
  struct bcm2711_hdmi_cec_protocol_s protocol;
  struct raspi4b_hdmi_cec_irq_s *irq;
  int last_error;
  bool ready;
  bool started;
  bool fault;
};

int raspi4b_hdmi_cec_protocol_initialize(
  struct raspi4b_hdmi_cec_protocol_s *owner,
  struct raspi4b_hdmi_cec_irq_s *irq);
int raspi4b_hdmi_cec_protocol_start(
  struct raspi4b_hdmi_cec_protocol_s *owner);
int raspi4b_hdmi_cec_protocol_transmit(
  struct raspi4b_hdmi_cec_protocol_s *owner, const uint8_t *message,
  size_t length, unsigned int attempts);
int raspi4b_hdmi_cec_protocol_service(
  struct raspi4b_hdmi_cec_protocol_s *owner, uint32_t *events);
int raspi4b_hdmi_cec_protocol_receive(
  struct raspi4b_hdmi_cec_protocol_s *owner, uint8_t *message,
  size_t *length);
int raspi4b_hdmi_cec_protocol_timeout(
  struct raspi4b_hdmi_cec_protocol_s *owner);
int raspi4b_hdmi_cec_protocol_stop(
  struct raspi4b_hdmi_cec_protocol_s *owner);
int raspi4b_hdmi_cec_protocol_recover_close(
  struct raspi4b_hdmi_cec_protocol_s *owner);
int raspi4b_hdmi_cec_protocol_close(
  struct raspi4b_hdmi_cec_protocol_s *owner);
