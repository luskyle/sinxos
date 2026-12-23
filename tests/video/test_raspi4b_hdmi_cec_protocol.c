/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_hdmi_cec_protocol.h"

static bool g_interrupt;
static int g_l2_start;
static int g_l2_stop;
static unsigned int g_irq_starts;
static unsigned int g_irq_stops;
static int g_tx_start_result;
static unsigned int g_tx_starts;
static uint8_t g_tx_started[BCM2711_HDMI_CEC_MAX_MESSAGE];
static size_t g_tx_started_length;
static uint32_t g_control;
static bool g_fail_read;
static bool g_fail_write;
static bcm2711_hdmi_l2_dispatch_t g_dispatch;
static void *g_dispatch_context;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

int raspi4b_hdmi_cec_irq_start(struct raspi4b_hdmi_cec_irq_s *owner)
{
  (void)owner;
  g_irq_starts++;
  if (g_l2_start >= 0)
    {
      owner->started = true;
    }
  return g_l2_start;
}

int raspi4b_hdmi_cec_irq_stop(struct raspi4b_hdmi_cec_irq_s *owner)
{
  (void)owner;
  g_irq_stops++;
  if (g_l2_stop >= 0)
    {
      owner->started = false;
    }
  return g_l2_stop;
}

int raspi4b_hdmi_cec_irq_service(struct raspi4b_hdmi_cec_irq_s *owner,
                                 uint32_t *events)
{
  int ret;

  ret = bcm2711_hdmi_cec_irq_service(&owner->irq, events);
  if (ret < 0)
    {
      owner->fault = true;
      owner->last_error = ret;
    }
  return ret;
}

int raspi4b_hdmi_cec_irq_recover_close(struct raspi4b_hdmi_cec_irq_s *owner)
{
  int ret;

  ret = bcm2711_hdmi_cec_irq_recover_close(&owner->irq);
  if (ret == 0)
    {
      owner->fault = false;
      owner->started = false;
      owner->last_error = 0;
    }
  return ret;
}

int bcm2711_hdmi_cec_session_transmit_start(
  struct bcm2711_hdmi_cec_session_s *session, const uint8_t *message,
  size_t length)
{
  assert(session->enabled);
  g_tx_starts++;
  if (g_tx_start_result < 0)
    {
      if (g_tx_start_result == -EIO)
        {
          session->fault = true;
          session->last_error = g_tx_start_result;
        }
      return g_tx_start_result;
    }
  memcpy(g_tx_started, message, length);
  g_tx_started_length = length;
  g_control |= UINT32_C(1) << 20;
  return 0;
}

static int cec_read(void *context, uint32_t offset, uint32_t *value)
{
  (void)context;
  if (g_fail_read)
    {
      return -EIO;
    }
  assert(offset == 0x010u || (offset >= 0x038u && offset <= 0x044u));
  if (offset == 0x010u)
    {
      *value = g_control;
    }
  else
    {
      *value = UINT32_C(0x00008204);
    }
  return 0;
}

static int irq_read_control(void *context, uint32_t *value)
{
  (void)context;
  if (g_fail_read)
    {
      return -EIO;
    }
  *value = g_control;
  return 0;
}

static int irq_write_control(void *context, uint32_t value)
{
  (void)context;
  if (g_fail_write)
    {
      return -EIO;
    }
  g_control = value;
  return 0;
}

static int cec_read_rx(void *context, unsigned int word, uint32_t *value)
{
  (void)context;
  (void)word;
  if (g_fail_read)
    {
      return -EIO;
    }
  *value = word == 0u ? UINT32_C(0x00008204) :
                       UINT32_C(0x00000082);
  return 0;
}

static int cec_write(void *context, uint32_t offset, uint32_t value)
{
  (void)context;
  if (g_fail_write)
    {
      return -EIO;
    }
  assert(offset == 0x010u);
  g_control = value;
  return 0;
}

static void cec_barrier(void *context)
{
  (void)context;
}

static void make(struct raspi4b_hdmi_cec_protocol_s *owner,
                 struct raspi4b_hdmi_cec_irq_s *irq,
                 struct raspi4b_hdmi_s *hdmi)
{
  struct bcm2711_hdmi_cec_ops_s cec_ops =
    { cec_read, cec_write, cec_barrier, NULL };
  struct bcm2711_hdmi_cec_irq_ops_s irq_ops =
    { irq_read_control, irq_write_control, cec_read_rx, cec_barrier, irq };
  int ret;

  memset(owner, 0, sizeof(*owner));
  memset(irq, 0, sizeof(*irq));
  memset(hdmi, 0, sizeof(*hdmi));
  hdmi->cec.identity = &hdmi->cec;
  hdmi->cec.ready = true;
  hdmi->cec.ops = cec_ops;
  hdmi->cec.enabled = true;
  hdmi->clock_acquired = true;
  irq->hdmi = hdmi;
  ret = bcm2711_hdmi_cec_irq_initialize(&irq->irq, &irq_ops);
  assert(ret == 0);
  irq->identity = irq;
  irq->ready = true;
  assert(raspi4b_hdmi_cec_protocol_initialize(owner, irq) == 0);
  g_interrupt = false;
  g_l2_start = 0;
  g_l2_stop = 0;
  g_irq_starts = 0u;
  g_irq_stops = 0u;
  g_tx_start_result = 0;
  g_tx_starts = 0u;
  g_tx_started_length = 0u;
  g_control = 0u;
  g_fail_read = false;
  g_fail_write = false;
  g_dispatch = NULL;
  g_dispatch_context = NULL;
}

static void complete_owner_irq(struct raspi4b_hdmi_cec_irq_s *irq)
{
  g_control &= ~(UINT32_C(1) << 20);
  g_control |= UINT32_C(1) << 31;
  g_control |= UINT32_C(1) << 30;
  assert(bcm2711_hdmi_cec_irq(&irq->irq, BCM2711_HDMI_CEC_EVENT_TX) == 0);
}

static void test_lifecycle_and_tx(void)
{
  struct raspi4b_hdmi_cec_protocol_s owner;
  struct raspi4b_hdmi_cec_irq_s irq;
  struct raspi4b_hdmi_s hdmi;
  uint8_t frame[2] = { 0x04u, 0x82u };
  uint8_t second[2] = { 0x04u, 0x8au };
  uint32_t events;

  make(&owner, &irq, &hdmi);
  assert(raspi4b_hdmi_cec_protocol_transmit(&owner, frame, 2u, 1u) ==
         -EBUSY);
  assert(raspi4b_hdmi_cec_protocol_start(&owner) == 0 && owner.started);
  assert(g_irq_starts == 1u);
  assert(raspi4b_hdmi_cec_protocol_start(&owner) == -EBUSY);
  assert(raspi4b_hdmi_cec_protocol_transmit(&owner, frame, 2u, 2u) == 0);
  assert(g_tx_starts == 1u && g_tx_started_length == 2u);
  assert(raspi4b_hdmi_cec_protocol_transmit(&owner, second, 2u, 1u) == 0);
  assert(g_tx_starts == 1u);
  complete_owner_irq(&irq);
  assert(raspi4b_hdmi_cec_protocol_service(&owner, &events) == 0);
  assert(events == BCM2711_HDMI_CEC_EVENT_TX);
  assert(g_tx_starts == 2u && owner.protocol.completed == 1u);
  assert(g_tx_started[1] == second[1]);
  assert(raspi4b_hdmi_cec_protocol_stop(&owner) == -EBUSY);
  complete_owner_irq(&irq);
  assert(raspi4b_hdmi_cec_protocol_service(&owner, &events) == 0);
  assert(bcm2711_hdmi_cec_irq(&irq.irq, BCM2711_HDMI_CEC_EVENT_RX) == 0);
  assert(raspi4b_hdmi_cec_protocol_stop(&owner) == -EBUSY);
  g_control = (UINT32_C(1) << 29) | (UINT32_C(1) << 28) |
              (UINT32_C(1) << 24);
  assert(raspi4b_hdmi_cec_protocol_service(&owner, &events) == 0);
  {
    uint8_t output[BCM2711_HDMI_CEC_MAX_MESSAGE];
    size_t length = sizeof(output);

    assert(raspi4b_hdmi_cec_protocol_receive(&owner, output, &length) == 0);
  }
  assert(raspi4b_hdmi_cec_protocol_stop(&owner) == 0);
  assert(g_irq_stops == 1u && !owner.started);
  assert(raspi4b_hdmi_cec_protocol_close(&owner) == 0);
}

static void test_nack_and_errors(void)
{
  struct raspi4b_hdmi_cec_protocol_s owner;
  struct raspi4b_hdmi_cec_irq_s irq;
  struct raspi4b_hdmi_s hdmi;
  uint8_t frame[2] = { 0x04u, 0x82u };
  uint32_t events;

  make(&owner, &irq, &hdmi);
  assert(raspi4b_hdmi_cec_protocol_start(&owner) == 0);
  assert(raspi4b_hdmi_cec_protocol_transmit(&owner, frame, 2u, 2u) == 0);
  g_control &= ~(UINT32_C(1) << 20);
  g_control &= ~(UINT32_C(1) << 30);
  g_control |= UINT32_C(1) << 31;
  assert(bcm2711_hdmi_cec_irq(&irq.irq,
                              BCM2711_HDMI_CEC_EVENT_TX) == 0);
  assert(raspi4b_hdmi_cec_protocol_service(&owner, &events) == 0);
  assert(events == BCM2711_HDMI_CEC_EVENT_TX);
  assert(g_tx_starts == 2u && owner.protocol.retries == 1u);
  assert(!owner.fault && owner.protocol.active);
  g_control |= UINT32_C(1) << 30;
  g_control &= ~(UINT32_C(1) << 20);
  complete_owner_irq(&irq);
  assert(raspi4b_hdmi_cec_protocol_service(&owner, &events) == 0);
  assert(owner.protocol.completed == 1u && !owner.protocol.active);
  assert(raspi4b_hdmi_cec_protocol_stop(&owner) == 0);
  assert(raspi4b_hdmi_cec_protocol_close(&owner) == 0);

  make(&owner, &irq, &hdmi);
  assert(raspi4b_hdmi_cec_protocol_start(&owner) == 0);
  g_tx_start_result = -EIO;
  assert(raspi4b_hdmi_cec_protocol_transmit(&owner, frame, 2u, 1u) == -EIO);
  assert(owner.fault && owner.protocol.fault);
  assert(raspi4b_hdmi_cec_protocol_stop(&owner) == -EUCLEAN);
  assert(raspi4b_hdmi_cec_protocol_recover_close(&owner) == 0);
  assert(!owner.fault && !owner.protocol.fault && !owner.started);
  assert(raspi4b_hdmi_cec_protocol_close(&owner) == 0);
}

static void test_rx_handoff(void)
{
  struct raspi4b_hdmi_cec_protocol_s owner;
  struct raspi4b_hdmi_cec_irq_s irq;
  struct raspi4b_hdmi_s hdmi;
  uint8_t output[BCM2711_HDMI_CEC_MAX_MESSAGE];
  size_t length;
  uint32_t events;

  make(&owner, &irq, &hdmi);
  assert(raspi4b_hdmi_cec_protocol_start(&owner) == 0);
  g_control = (UINT32_C(1) << 29) | (UINT32_C(1) << 28) |
              (UINT32_C(1) << 24);
  assert(bcm2711_hdmi_cec_irq(&irq.irq, BCM2711_HDMI_CEC_EVENT_RX) == 0);
  assert(raspi4b_hdmi_cec_protocol_service(&owner, &events) == 0);
  assert(events == BCM2711_HDMI_CEC_EVENT_RX);
  assert(owner.protocol.rx_pending);
  assert(bcm2711_hdmi_cec_irq(&irq.irq, BCM2711_HDMI_CEC_EVENT_RX) == 0);
  assert(raspi4b_hdmi_cec_protocol_service(&owner, &events) == -EBUSY);
  length = sizeof(output);
  assert(raspi4b_hdmi_cec_protocol_receive(&owner, output, &length) == 0);
  assert(length == 2u && output[1] == 0x82u);
  assert(raspi4b_hdmi_cec_protocol_service(&owner, &events) == 0);
  assert(events == BCM2711_HDMI_CEC_EVENT_RX);
  length = sizeof(output);
  assert(raspi4b_hdmi_cec_protocol_receive(&owner, output, &length) == 0);
  assert(length == 2u && output[1] == 0x82u);
  length = 1u;
  assert(raspi4b_hdmi_cec_protocol_receive(&owner, output, &length) ==
         -ENOENT);
  assert(raspi4b_hdmi_cec_protocol_stop(&owner) == 0);
  assert(raspi4b_hdmi_cec_protocol_close(&owner) == 0);
}

static void test_fault_recovery(void)
{
  struct raspi4b_hdmi_cec_protocol_s owner;
  struct raspi4b_hdmi_cec_irq_s irq;
  struct raspi4b_hdmi_s hdmi;
  uint8_t frame[2] = { 0x04u, 0x82u };

  make(&owner, &irq, &hdmi);
  assert(raspi4b_hdmi_cec_protocol_start(&owner) == 0);
  assert(raspi4b_hdmi_cec_protocol_transmit(&owner, frame, 2u, 1u) == 0);
  assert(raspi4b_hdmi_cec_protocol_timeout(&owner) == -ETIMEDOUT);
  assert(owner.fault && owner.protocol.fault);
  assert(raspi4b_hdmi_cec_protocol_recover_close(&owner) == 0);
  assert(!owner.fault && !owner.started && !owner.protocol.active);
  assert(g_irq_stops == 1u);
  assert(raspi4b_hdmi_cec_protocol_close(&owner) == 0);
}

int main(void)
{
  test_lifecycle_and_tx();
  test_nack_and_errors();
  test_rx_handoff();
  test_fault_recovery();
  puts("Pi 4B HDMI CEC protocol owner tests passed.");
  return 0;
}
