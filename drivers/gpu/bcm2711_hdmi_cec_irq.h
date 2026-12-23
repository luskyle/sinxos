/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_cec_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_hdmi_cec.h"

#define BCM2711_HDMI_CEC_EVENT_TX (UINT32_C(1) << 0)
#define BCM2711_HDMI_CEC_EVENT_RX (UINT32_C(1) << 1)
#define BCM2711_HDMI_CEC_EVENT_ALL \
  (BCM2711_HDMI_CEC_EVENT_TX | BCM2711_HDMI_CEC_EVENT_RX)

struct bcm2711_hdmi_cec_irq_ops_s
{
  int (*read_control)(void *context, uint32_t *value);
  int (*write_control)(void *context, uint32_t value);
  int (*read_rx)(void *context, unsigned int word, uint32_t *value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_hdmi_cec_irq_s
{
  struct bcm2711_hdmi_cec_irq_s *identity;
  struct bcm2711_hdmi_cec_irq_ops_s ops;
  uint32_t pending;
  uint32_t observed;
  uint32_t received_length;
  uint8_t received[BCM2711_HDMI_CEC_MAX_MESSAGE];
  uint64_t services;
  int last_error;
  bool ready;
  bool fault;
  bool tx_ready;
  bool tx_good;
  bool rx_ready;
  bool rx_good;
  bool received_valid;
};

int bcm2711_hdmi_cec_irq_initialize(
  struct bcm2711_hdmi_cec_irq_s *irq,
  const struct bcm2711_hdmi_cec_irq_ops_s *ops);

/* Interrupt-context entry for the external cec-tx/cec-rx L2 lines. */
int bcm2711_hdmi_cec_irq(struct bcm2711_hdmi_cec_irq_s *irq,
                         uint32_t events);
int bcm2711_hdmi_cec_irq_peek(const struct bcm2711_hdmi_cec_irq_s *irq);

/* Thread context: consume latched lines, read control, clear the receive
 * latch, capture one complete message and decode TX result. */
int bcm2711_hdmi_cec_irq_service(struct bcm2711_hdmi_cec_irq_s *irq,
                                 uint32_t *events);
int bcm2711_hdmi_cec_irq_receive(
  struct bcm2711_hdmi_cec_irq_s *irq, uint8_t *message, size_t *length);
int bcm2711_hdmi_cec_irq_recover_close(
  struct bcm2711_hdmi_cec_irq_s *irq);
int bcm2711_hdmi_cec_irq_uninitialize(
  struct bcm2711_hdmi_cec_irq_s *irq);
