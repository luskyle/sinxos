/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_cec.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_HDMI_CEC_MAX_MESSAGE 16u
#define BCM2711_HDMI_CEC_CLOCK_HZ 40000u
#define BCM2711_HDMI_CEC_ADDR_UNREGISTERED 15u

struct bcm2711_hdmi_cec_ops_s
{
  int (*read)(void *context, uint32_t offset, uint32_t *value);
  int (*write)(void *context, uint32_t offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_hdmi_cec_session_s
{
  struct bcm2711_hdmi_cec_session_s *identity;
  struct bcm2711_hdmi_cec_ops_s ops;
  uint32_t saved[9];
  unsigned int port;
  int last_error;
  bool ready;
  bool enabled;
  bool fault;
  bool snapshot_valid;
};

int bcm2711_hdmi_cec_session_initialize(
  struct bcm2711_hdmi_cec_session_s *session,
  const struct bcm2711_hdmi_cec_ops_s *ops, unsigned int port);
int bcm2711_hdmi_cec_session_enable(
  struct bcm2711_hdmi_cec_session_s *session, uint32_t cec_clock_hz);
int bcm2711_hdmi_cec_session_set_logical_address(
  struct bcm2711_hdmi_cec_session_s *session, uint8_t address);
int bcm2711_hdmi_cec_session_transmit(
  struct bcm2711_hdmi_cec_session_s *session, const uint8_t *message,
  size_t length, unsigned int poll_limit);
/* Load TX data and set START without waiting for cec-tx completion. */
int bcm2711_hdmi_cec_session_transmit_start(
  struct bcm2711_hdmi_cec_session_s *session, const uint8_t *message,
  size_t length);
/* Read one received CEC message and acknowledge/clear the receive latch.
 * Returns -ENOENT when no complete message is available. */
int bcm2711_hdmi_cec_session_receive(
  struct bcm2711_hdmi_cec_session_s *session, uint8_t *message, size_t *length);
int bcm2711_hdmi_cec_session_stop(
  struct bcm2711_hdmi_cec_session_s *session);
int bcm2711_hdmi_cec_session_recover_close(
  struct bcm2711_hdmi_cec_session_s *session);
int bcm2711_hdmi_cec_session_uninitialize(
  struct bcm2711_hdmi_cec_session_s *session);
