/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_hdmi_cec_runtime.h"

#define CEC_CNTRL_1 0x010u
#define CEC_START (UINT32_C(1) << 20)
#define CEC_TX_EOM (UINT32_C(1) << 31)
#define CEC_TX_GOOD (UINT32_C(1) << 30)
#define CEC_RX_EOM (UINT32_C(1) << 29)
#define CEC_RX_GOOD (UINT32_C(1) << 28)

static bool g_interrupt;
static int g_cec_enable_result;
static int g_cec_address_result;
static int g_cec_stop_result;
static int g_hdmi_recover_result;
static int g_tx_start_result;
static unsigned int g_enable_calls;
static unsigned int g_address_calls;
static unsigned int g_stop_calls;
static unsigned int g_recover_calls;
static unsigned int g_tx_start_calls;
static uint8_t g_tx_started[BCM2711_HDMI_CEC_MAX_MESSAGE];
static size_t g_tx_started_length;
static uint32_t g_control;
static uint32_t g_rx;
static int g_l2_start_result;
static int g_l2_stop_result;
static int g_l2_recover_result;
static unsigned int g_l2_session_start_calls;
static unsigned int g_l2_session_stop_calls;
static unsigned int g_l2_start_calls;
static unsigned int g_l2_stop_calls;
static unsigned int g_l2_recover_calls;
static bcm2711_hdmi_l2_dispatch_t g_dispatch;
static void *g_dispatch_context;
static int g_parent_result;
static unsigned int g_parent_acquire;
static unsigned int g_parent_arm;
static unsigned int g_parent_disarm;
static unsigned int g_parent_release;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

int raspi4b_hdmi_cec_enable(struct raspi4b_hdmi_s *session)
{
  g_enable_calls++;
  if (g_cec_enable_result < 0)
    {
      return g_cec_enable_result;
    }
  session->cec.enabled = true;
  session->clock_acquired = true;
  return 0;
}

int raspi4b_hdmi_cec_set_logical_address(struct raspi4b_hdmi_s *session,
                                         uint8_t address)
{
  (void)address;
  g_address_calls++;
  if (g_cec_address_result < 0)
    {
      session->cec.fault = true;
      return g_cec_address_result;
    }
  return 0;
}

int raspi4b_hdmi_cec_stop(struct raspi4b_hdmi_s *session)
{
  g_stop_calls++;
  if (g_cec_stop_result < 0)
    {
      session->cec.fault = true;
      return g_cec_stop_result;
    }
  session->cec.enabled = false;
  session->clock_acquired = false;
  return 0;
}

int raspi4b_hdmi_recover_close(struct raspi4b_hdmi_s *session)
{
  g_recover_calls++;
  if (g_hdmi_recover_result < 0)
    {
      return g_hdmi_recover_result;
    }
  session->fault = false;
  session->cec.fault = false;
  session->cec.enabled = false;
  session->cec.snapshot_valid = false;
  session->clock_acquired = false;
  session->clock_initialized = false;
  return 0;
}

int bcm2711_hdmi_cec_session_transmit_start(
  struct bcm2711_hdmi_cec_session_s *session, const uint8_t *message,
  size_t length)
{
  g_tx_start_calls++;
  if (g_tx_start_result < 0)
    {
      if (g_tx_start_result == -EIO)
        {
          session->fault = true;
          session->last_error = g_tx_start_result;
        }
      return g_tx_start_result;
    }
  assert(length <= sizeof(g_tx_started));
  memcpy(g_tx_started, message, length);
  g_tx_started_length = length;
  g_control |= CEC_START;
  return 0;
}

int raspi4b_hdmi_l2_controller_parent_acquire(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  (void)controller;
  g_parent_acquire++;
  if (g_parent_result < 0)
    {
      controller->controller.fault = true;
    }
  return g_parent_result;
}

int raspi4b_hdmi_l2_controller_parent_arm(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  (void)controller;
  g_parent_arm++;
  return g_parent_result;
}

int raspi4b_hdmi_l2_controller_parent_disarm(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  (void)controller;
  g_parent_disarm++;
  return g_parent_result;
}

int raspi4b_hdmi_l2_controller_parent_release(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  (void)controller;
  g_parent_release++;
  return g_parent_result;
}

int raspi4b_hdmi_l2_controller_parent_recover_close(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  controller->controller.fault = false;
  controller->controller.parent_attached = false;
  controller->controller.parent_enabled = false;
  controller->parent_users = 0u;
  controller->parent_managed = false;
  return 0;
}

int raspi4b_hdmi_l2_start(struct raspi4b_hdmi_l2_s *session)
{
  g_l2_session_start_calls++;
  if (g_l2_start_result == 0)
    {
      session->session.active = true;
      session->session.port = session->port;
    }
  return g_l2_start_result;
}

int raspi4b_hdmi_l2_stop(struct raspi4b_hdmi_l2_s *session)
{
  g_l2_session_stop_calls++;
  if (g_l2_stop_result == 0 && session->session.active)
    {
      session->session.active = false;
    }
  return g_l2_stop_result;
}

int raspi4b_hdmi_l2_recover_close(struct raspi4b_hdmi_l2_s *session)
{
  g_l2_recover_calls++;
  if (g_l2_recover_result == 0)
    {
      session->fault = false;
      session->session.active = false;
    }
  return g_l2_recover_result;
}

int raspi4b_hdmi_l2_client_start(struct raspi4b_hdmi_l2_s *session,
                                 unsigned int client,
                                 bcm2711_hdmi_l2_dispatch_t dispatch,
                                 void *context)
{
  assert(client == RASPI4B_HDMI_L2_CLIENT_CEC);
  if (!session->session.active)
    {
      return -EBUSY;
    }
  g_l2_start_calls++;
  if (g_l2_start_result == 0)
    {
      g_dispatch = dispatch;
      g_dispatch_context = context;
    }
  return g_l2_start_result;
}

int raspi4b_hdmi_l2_client_stop(struct raspi4b_hdmi_l2_s *session,
                                unsigned int client)
{
  assert(client == RASPI4B_HDMI_L2_CLIENT_CEC);
  if (!session->session.active)
    {
      return -EINVAL;
    }
  g_l2_stop_calls++;
  if (g_l2_stop_result == 0)
    {
      g_dispatch = NULL;
      g_dispatch_context = NULL;
    }
  return g_l2_stop_result;
}

static int cec_read(void *context, uint32_t offset, uint32_t *value)
{
  (void)context;
  if (offset == CEC_CNTRL_1)
    {
      *value = g_control;
      return 0;
    }
  if (offset >= 0x038u && offset <= 0x044u)
    {
      *value = g_rx;
      return 0;
    }
  return -EINVAL;
}

static int cec_write(void *context, uint32_t offset, uint32_t value)
{
  (void)context;
  if (offset != CEC_CNTRL_1)
    {
      return -EINVAL;
    }
  g_control = value;
  return 0;
}

static void cec_barrier(void *context)
{
  (void)context;
}

static void reset(void)
{
  g_interrupt = false;
  g_cec_enable_result = 0;
  g_cec_address_result = 0;
  g_cec_stop_result = 0;
  g_hdmi_recover_result = 0;
  g_tx_start_result = 0;
  g_enable_calls = 0u;
  g_address_calls = 0u;
  g_stop_calls = 0u;
  g_recover_calls = 0u;
  g_tx_start_calls = 0u;
  g_tx_started_length = 0u;
  memset(g_tx_started, 0, sizeof(g_tx_started));
  g_control = 0u;
  g_rx = 0u;
  g_l2_start_result = 0;
  g_l2_stop_result = 0;
  g_l2_recover_result = 0;
  g_l2_session_start_calls = 0u;
  g_l2_session_stop_calls = 0u;
  g_l2_start_calls = 0u;
  g_l2_stop_calls = 0u;
  g_l2_recover_calls = 0u;
  g_dispatch = NULL;
  g_dispatch_context = NULL;
  g_parent_result = 0;
  g_parent_acquire = 0u;
  g_parent_arm = 0u;
  g_parent_disarm = 0u;
  g_parent_release = 0u;
}

static void make(struct raspi4b_hdmi_cec_runtime_s *runtime,
                 struct raspi4b_hdmi_s *hdmi,
                 struct raspi4b_hdmi_l2_s *l2,
                 struct raspi4b_hdmi_l2_controller_s *controller)
{
  memset(runtime, 0, sizeof(*runtime));
  memset(hdmi, 0, sizeof(*hdmi));
  memset(l2, 0, sizeof(*l2));
  memset(controller, 0, sizeof(*controller));
  reset();
  controller->identity = controller;
  controller->ready = true;
  controller->size = UINT32_C(0x30);
  controller->controller.identity = &controller->controller;
  hdmi->identity = hdmi;
  hdmi->ready = true;
  hdmi->port = 0u;
  hdmi->cec.identity = &hdmi->cec;
  hdmi->cec.ready = true;
  hdmi->cec.ops.read = cec_read;
  hdmi->cec.ops.write = cec_write;
  hdmi->cec.ops.barrier = cec_barrier;
  l2->identity = l2;
  l2->ready = true;
  l2->port = 0u;
  l2->controller = controller;
}

static void test_lifecycle(void)
{
  struct raspi4b_hdmi_cec_runtime_s runtime;
  struct raspi4b_hdmi_s hdmi;
  struct raspi4b_hdmi_l2_s l2;
  struct raspi4b_hdmi_l2_controller_s controller;
  uint8_t frame[2] = { 0x40u, 0x04u };
  uint8_t received[BCM2711_HDMI_CEC_MAX_MESSAGE];
  size_t received_length;
  uint32_t events;

  make(&runtime, &hdmi, &l2, &controller);
  hdmi.ready = false;
  assert(raspi4b_hdmi_cec_runtime_initialize(&runtime, &hdmi, &l2) == -EINVAL);
  make(&runtime, &hdmi, &l2, &controller);
  assert(raspi4b_hdmi_cec_runtime_initialize(&runtime, &hdmi, &l2) == 0);
  assert(raspi4b_hdmi_cec_runtime_start(&runtime, 15u) == -EINVAL);
  assert(raspi4b_hdmi_cec_runtime_start(&runtime, 4u) == 0);
  assert(g_enable_calls == 1u && g_address_calls == 1u);
  assert(g_l2_session_start_calls == 1u && l2.session.active);
  assert(raspi4b_hdmi_cec_runtime_transmit(&runtime,
    (uint8_t[]){ 0x10u, 0x82u }, 2u, 1u) == -EINVAL);
  assert(g_parent_acquire == 1u && g_parent_disarm == 1u &&
         g_parent_arm == 1u);
  assert(g_l2_start_calls == 1u && g_dispatch != NULL);

  assert(raspi4b_hdmi_cec_runtime_transmit(&runtime, frame, 2u, 2u) == 0);
  assert(g_tx_start_calls == 1u && g_tx_started_length == 2u);
  g_control &= ~CEC_START;
  g_control |= CEC_TX_EOM;
  g_control &= ~CEC_TX_GOOD;
  assert(bcm2711_hdmi_cec_irq(&runtime.irq.irq,
                              BCM2711_HDMI_CEC_EVENT_TX) == 0);
  assert(g_dispatch(g_dispatch_context, UINT32_C(0x01)) == 0);
  assert(raspi4b_hdmi_cec_runtime_service(&runtime, &events) == 0);
  assert(events == BCM2711_HDMI_CEC_EVENT_TX);
  assert(g_tx_start_calls == 2u && runtime.protocol.protocol.retries == 1u);
  g_control &= ~CEC_START;
  g_control |= CEC_TX_EOM | CEC_TX_GOOD;
  assert(bcm2711_hdmi_cec_irq(&runtime.irq.irq,
                              BCM2711_HDMI_CEC_EVENT_TX) == 0);
  assert(g_dispatch(g_dispatch_context, UINT32_C(0x01)) == 0);
  assert(raspi4b_hdmi_cec_runtime_service(&runtime, &events) == 0);
  assert(runtime.protocol.protocol.completed == 1u);

  g_rx = UINT32_C(0x00008204);
  g_control = CEC_RX_EOM | CEC_RX_GOOD | (UINT32_C(1) << 24);
  assert(bcm2711_hdmi_cec_irq(&runtime.irq.irq,
                              BCM2711_HDMI_CEC_EVENT_RX) == 0);
  assert(g_dispatch(g_dispatch_context, UINT32_C(0x02)) == 0);
  assert(raspi4b_hdmi_cec_runtime_service(&runtime, &events) == 0);
  received_length = sizeof(received);
  assert(raspi4b_hdmi_cec_runtime_receive(&runtime, received,
                                           &received_length) == 0);
  assert(received_length == 2u && received[0] == 0x04u &&
         received[1] == 0x82u);
  assert(raspi4b_hdmi_cec_runtime_stop(&runtime) == 0);
  assert(g_l2_stop_calls == 1u && g_parent_release == 1u);
  assert(g_l2_session_stop_calls == 1u && !l2.session.active);
  assert(g_stop_calls == 1u && !runtime.session_enabled);
  assert(raspi4b_hdmi_cec_runtime_close(&runtime) == 0);
}

static void test_failures(void)
{
  struct raspi4b_hdmi_cec_runtime_s runtime;
  struct raspi4b_hdmi_s hdmi;
  struct raspi4b_hdmi_l2_s l2;
  struct raspi4b_hdmi_l2_controller_s controller;

  make(&runtime, &hdmi, &l2, &controller);
  assert(raspi4b_hdmi_cec_runtime_initialize(&runtime, &hdmi, &l2) == 0);
  g_cec_enable_result = -EIO;
  assert(raspi4b_hdmi_cec_runtime_start(&runtime, 4u) == -EIO && runtime.fault);
  g_cec_enable_result = 0;
  assert(raspi4b_hdmi_cec_runtime_recover_close(&runtime) == 0);
  assert(raspi4b_hdmi_cec_runtime_close(&runtime) == 0);

  make(&runtime, &hdmi, &l2, &controller);
  assert(raspi4b_hdmi_cec_runtime_initialize(&runtime, &hdmi, &l2) == 0);
  g_cec_address_result = -EIO;
  assert(raspi4b_hdmi_cec_runtime_start(&runtime, 4u) == -EIO && runtime.fault);
  g_cec_address_result = 0;
  assert(raspi4b_hdmi_cec_runtime_recover_close(&runtime) == 0);
  assert(g_recover_calls == 1u);
  assert(raspi4b_hdmi_cec_runtime_close(&runtime) == 0);

  make(&runtime, &hdmi, &l2, &controller);
  assert(raspi4b_hdmi_cec_runtime_initialize(&runtime, &hdmi, &l2) == 0);
  g_parent_result = -EIO;
  assert(raspi4b_hdmi_cec_runtime_start(&runtime, 4u) == -EIO && runtime.fault);
  assert(g_parent_acquire == 1u);
  g_parent_result = 0;
  assert(raspi4b_hdmi_cec_runtime_recover_close(&runtime) == 0);
  assert(raspi4b_hdmi_cec_runtime_close(&runtime) == 0);

  make(&runtime, &hdmi, &l2, &controller);
  assert(raspi4b_hdmi_cec_runtime_initialize(&runtime, &hdmi, &l2) == 0);
  g_tx_start_result = -EIO;
  assert(raspi4b_hdmi_cec_runtime_start(&runtime, 4u) == 0);
  assert(raspi4b_hdmi_cec_runtime_transmit(&runtime,
    (uint8_t[]){ 0x40u, 0x04u }, 2u, 1u) == -EIO);
  assert(runtime.fault);
  assert(raspi4b_hdmi_cec_runtime_stop(&runtime) == -EUCLEAN);
  assert(raspi4b_hdmi_cec_runtime_close(&runtime) == -EUCLEAN);
  g_tx_start_result = 0;
  assert(raspi4b_hdmi_cec_runtime_recover_close(&runtime) == 0);
  assert(g_parent_release == 1u && g_recover_calls == 1u);
  assert(raspi4b_hdmi_cec_runtime_close(&runtime) == 0);
}

int main(void)
{
  test_lifecycle();
  test_failures();
  puts("Pi 4B HDMI CEC runtime board tests passed.");
  return 0;
}
