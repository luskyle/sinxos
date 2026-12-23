/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_runtime.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_hdmi_cec_protocol.h"

#include "raspi4b_hdmi.h"
#include "raspi4b_hdmi_cec_irq.h"
#include "raspi4b_hdmi_cec_protocol.h"

struct raspi4b_hdmi_cec_runtime_s
{
  struct raspi4b_hdmi_cec_runtime_s *identity;
  struct raspi4b_hdmi_cec_protocol_s protocol;
  struct raspi4b_hdmi_cec_irq_s irq;
  struct raspi4b_hdmi_s *hdmi;
  struct raspi4b_hdmi_l2_s *l2;
  uint8_t logical_address;
  bool logical_address_set;
  int last_error;
  bool ready;
  bool l2_started;
  bool session_enabled;
  bool started;
  bool fault;
};

int raspi4b_hdmi_cec_runtime_initialize(
  struct raspi4b_hdmi_cec_runtime_s *runtime,
  struct raspi4b_hdmi_s *hdmi, struct raspi4b_hdmi_l2_s *l2);
int raspi4b_hdmi_cec_runtime_start(
  struct raspi4b_hdmi_cec_runtime_s *runtime, uint8_t logical_address);
int raspi4b_hdmi_cec_runtime_transmit(
  struct raspi4b_hdmi_cec_runtime_s *runtime, const uint8_t *message,
  size_t length, unsigned int attempts);
int raspi4b_hdmi_cec_runtime_service(
  struct raspi4b_hdmi_cec_runtime_s *runtime, uint32_t *events);
int raspi4b_hdmi_cec_runtime_receive(
  struct raspi4b_hdmi_cec_runtime_s *runtime, uint8_t *message,
  size_t *length);
int raspi4b_hdmi_cec_runtime_timeout(
  struct raspi4b_hdmi_cec_runtime_s *runtime);
int raspi4b_hdmi_cec_runtime_stop(
  struct raspi4b_hdmi_cec_runtime_s *runtime);
int raspi4b_hdmi_cec_runtime_recover_close(
  struct raspi4b_hdmi_cec_runtime_s *runtime);
int raspi4b_hdmi_cec_runtime_close(
  struct raspi4b_hdmi_cec_runtime_s *runtime);
