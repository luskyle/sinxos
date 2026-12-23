/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_cec_protocol.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_hdmi_cec.h"

#define BCM2711_HDMI_CEC_PROTOCOL_QUEUE_DEPTH 4u
#define BCM2711_HDMI_CEC_PROTOCOL_MAX_ATTEMPTS 5u

enum bcm2711_hdmi_cec_tx_result_e
{
  BCM2711_HDMI_CEC_TX_OK = 0,
  BCM2711_HDMI_CEC_TX_NACK,
  BCM2711_HDMI_CEC_TX_ARBITRATION_LOST,
  BCM2711_HDMI_CEC_TX_DEVICE_ERROR
};

struct bcm2711_hdmi_cec_protocol_ops_s
{
  /* Start one transmission without waiting for its completion. */
  int (*begin)(void *context, const uint8_t *message, size_t length);
  void *context;
};

struct bcm2711_hdmi_cec_protocol_message_s
{
  uint8_t bytes[BCM2711_HDMI_CEC_MAX_MESSAGE];
  uint8_t length;
  uint8_t attempts;
};

struct bcm2711_hdmi_cec_protocol_s
{
  struct bcm2711_hdmi_cec_protocol_s *identity;
  struct bcm2711_hdmi_cec_protocol_ops_s ops;
  struct bcm2711_hdmi_cec_protocol_message_s queue[
    BCM2711_HDMI_CEC_PROTOCOL_QUEUE_DEPTH];
  uint8_t rx[BCM2711_HDMI_CEC_MAX_MESSAGE];
  uint8_t rx_length;
  unsigned int head;
  unsigned int count;
  uint64_t accepted;
  uint64_t started;
  uint64_t retries;
  uint64_t completed;
  uint64_t failed;
  uint64_t received;
  uint64_t delivered;
  int last_error;
  enum bcm2711_hdmi_cec_tx_result_e last_tx_result;
  bool ready;
  bool active;
  bool starting;
  bool rx_pending;
  bool fault;
};

int bcm2711_hdmi_cec_protocol_initialize(
  struct bcm2711_hdmi_cec_protocol_s *protocol,
  const struct bcm2711_hdmi_cec_protocol_ops_s *ops);

/* Validate/copy a 1..16 byte CEC frame, then start it if the transmitter is
 * idle. attempts is the total allowed transmissions (1..5); a NACK is retried
 * while attempts remain. Unread receive data does not block transmission. */
int bcm2711_hdmi_cec_protocol_transmit(
  struct bcm2711_hdmi_cec_protocol_s *protocol,
  const uint8_t *message, size_t length, unsigned int attempts);

/* Deliver the external cec-tx completion from thread context. */
int bcm2711_hdmi_cec_protocol_tx_complete(
  struct bcm2711_hdmi_cec_protocol_s *protocol,
  enum bcm2711_hdmi_cec_tx_result_e result);

/* Latch one validated external cec-rx message. A second frame is refused
 * until the first is consumed. */
int bcm2711_hdmi_cec_protocol_rx(
  struct bcm2711_hdmi_cec_protocol_s *protocol,
  const uint8_t *message, size_t length);
int bcm2711_hdmi_cec_protocol_receive(
  struct bcm2711_hdmi_cec_protocol_s *protocol,
  uint8_t *message, size_t *length);

/* Bounded completion timeout: retain FAULT for recover_close. */
int bcm2711_hdmi_cec_protocol_timeout(
  struct bcm2711_hdmi_cec_protocol_s *protocol);

/* Healthy close requires an idle transmitter, no queued frames and no unread
 * receive frame. recover_close clears latched protocol state after the hardware
 * owner has quiesced the CEC controller and L2 sources. */
int bcm2711_hdmi_cec_protocol_stop(
  struct bcm2711_hdmi_cec_protocol_s *protocol);
int bcm2711_hdmi_cec_protocol_recover_close(
  struct bcm2711_hdmi_cec_protocol_s *protocol);
int bcm2711_hdmi_cec_protocol_uninitialize(
  struct bcm2711_hdmi_cec_protocol_s *protocol);
