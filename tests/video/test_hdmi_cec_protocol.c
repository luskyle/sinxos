/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_cec_protocol.h"

static bool g_interrupt;
static int g_begin_result;
static unsigned int g_begins;
static uint8_t g_started[BCM2711_HDMI_CEC_MAX_MESSAGE];
static size_t g_started_length;
static void (*g_on_begin)(void *context);

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static int begin(void *context, const uint8_t *message, size_t length)
{
  (void)context;

  g_begins++;
  assert(message != NULL && length > 0u &&
         length <= BCM2711_HDMI_CEC_MAX_MESSAGE);
  memcpy(g_started, message, length);
  g_started_length = length;
  if (g_on_begin != NULL)
    {
      g_on_begin(NULL);
    }
  return g_begin_result;
}

static struct bcm2711_hdmi_cec_protocol_ops_s ops(void)
{
  return (struct bcm2711_hdmi_cec_protocol_ops_s){ begin, NULL };
}

static void reset(void)
{
  g_interrupt = false;
  g_begin_result = 0;
  g_begins = 0u;
  g_started_length = 0u;
  g_on_begin = NULL;
  memset(g_started, 0, sizeof(g_started));
}

static void test_lifecycle_and_parameters(void)
{
  struct bcm2711_hdmi_cec_protocol_s protocol;
  struct bcm2711_hdmi_cec_protocol_ops_s op = ops();
  uint8_t frame[2] = { 0x04u, 0x82u };
  uint8_t output[BCM2711_HDMI_CEC_MAX_MESSAGE];
  size_t length = sizeof(output);

  reset();
  memset(&protocol, 0, sizeof(protocol));
  {
    struct bcm2711_hdmi_cec_protocol_ops_s missing = op;
    missing.begin = NULL;
    assert(bcm2711_hdmi_cec_protocol_initialize(&protocol, &missing) ==
           -EINVAL);
  }
  assert(bcm2711_hdmi_cec_protocol_initialize(NULL, &op) == -EINVAL);
  assert(bcm2711_hdmi_cec_protocol_transmit(NULL, frame, sizeof(frame),
                                             1u) == -ENODEV);
  assert(bcm2711_hdmi_cec_protocol_initialize(&protocol, &op) == 0);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, NULL,
                                             sizeof(frame), 1u) == -EINVAL);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 0u, 1u) ==
         -EINVAL);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 17u, 1u) ==
         -EINVAL);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, sizeof(frame),
                                             0u) == -EINVAL);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, sizeof(frame),
                                             6u) == -EINVAL);
  {
    uint8_t unregistered[2] = { 0xf4u, 0x82u };
    assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, unregistered,
                                               sizeof(unregistered), 1u) ==
           -EINVAL);
  }
  g_interrupt = true;
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, sizeof(frame),
                                             1u) == -EPERM);
  g_interrupt = false;
  assert(bcm2711_hdmi_cec_protocol_stop(&protocol) == 0);
  assert(bcm2711_hdmi_cec_protocol_recover_close(&protocol) == 0);
  assert(bcm2711_hdmi_cec_protocol_receive(&protocol, output, &length) ==
         -ENOENT);
  assert(bcm2711_hdmi_cec_protocol_timeout(&protocol) == -ENOENT);
  assert(bcm2711_hdmi_cec_protocol_tx_complete(&protocol,
                                                BCM2711_HDMI_CEC_TX_OK) ==
         -ENOENT);
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == 0);
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == -ENODEV);
}

static void test_fifo_and_queue_full(void)
{
  struct bcm2711_hdmi_cec_protocol_s protocol;
  struct bcm2711_hdmi_cec_protocol_ops_s op = ops();
  uint8_t frame[4][2] = {
    { 0x10u, 0x01u }, { 0x10u, 0x02u },
    { 0x10u, 0x03u }, { 0x10u, 0x04u }
  };

  reset();
  memset(&protocol, 0, sizeof(protocol));
  assert(bcm2711_hdmi_cec_protocol_initialize(&protocol, &op) == 0);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame[0], 2u, 1u) == 0);
  assert(g_begins == 1u && protocol.active && protocol.count == 1u);
  assert(g_started[0] == frame[0][0] && g_started[1] == frame[0][1]);
  for (unsigned int i = 1u; i < 4u; i++)
    {
      assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame[i], 2u,
                                                 1u) == 0);
    }
  assert(protocol.count == 4u && g_begins == 1u);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame[0], 2u, 1u) ==
         -ENOSPC);
  for (unsigned int i = 0u; i < 4u; i++)
    {
      assert(bcm2711_hdmi_cec_protocol_tx_complete(
        &protocol, BCM2711_HDMI_CEC_TX_OK) == 0);
      assert(protocol.completed == i + 1u);
      if (i + 1u < 4u)
        {
          assert(g_started[0] == frame[i + 1u][0] &&
                 g_started[1] == frame[i + 1u][1]);
        }
    }
  assert(g_begins == 4u && protocol.count == 0u && !protocol.active);
  assert(bcm2711_hdmi_cec_protocol_stop(&protocol) == 0);
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == 0);
}

static void test_nack_retry_and_terminal_errors(void)
{
  struct bcm2711_hdmi_cec_protocol_s protocol;
  struct bcm2711_hdmi_cec_protocol_ops_s op = ops();
  uint8_t frame[2] = { 0x40u, 0x04u };

  reset();
  memset(&protocol, 0, sizeof(protocol));
  assert(bcm2711_hdmi_cec_protocol_initialize(&protocol, &op) == 0);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 2u, 2u) == 0);
  assert(bcm2711_hdmi_cec_protocol_tx_complete(
    &protocol, BCM2711_HDMI_CEC_TX_NACK) == 0);
  assert(g_begins == 2u && protocol.retries == 1u && protocol.active);
  assert(protocol.queue[protocol.head].attempts == 1u);
  assert(bcm2711_hdmi_cec_protocol_tx_complete(
    &protocol, BCM2711_HDMI_CEC_TX_OK) == 0);
  assert(protocol.completed == 1u && protocol.count == 0u && !protocol.active);

  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 2u, 2u) == 0);
  assert(bcm2711_hdmi_cec_protocol_tx_complete(
    &protocol, BCM2711_HDMI_CEC_TX_NACK) == 0);
  assert(bcm2711_hdmi_cec_protocol_tx_complete(
    &protocol, BCM2711_HDMI_CEC_TX_NACK) == -EREMOTEIO);
  assert(protocol.failed == 1u && protocol.count == 0u && !protocol.fault);
  assert(bcm2711_hdmi_cec_protocol_stop(&protocol) == 0);

  reset();
  memset(&protocol, 0, sizeof(protocol));
  assert(bcm2711_hdmi_cec_protocol_initialize(&protocol, &op) == 0);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 2u, 5u) == 0);
  assert(bcm2711_hdmi_cec_protocol_tx_complete(
    &protocol, BCM2711_HDMI_CEC_TX_ARBITRATION_LOST) == -EIO);
  assert(protocol.failed == 1u && g_begins == 1u && !protocol.active);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 2u, 1u) == 0);
  assert(bcm2711_hdmi_cec_protocol_tx_complete(
    &protocol, BCM2711_HDMI_CEC_TX_DEVICE_ERROR) == -EIO);
  assert(protocol.failed == 2u && g_begins == 2u);
  assert(bcm2711_hdmi_cec_protocol_tx_complete(&protocol,
                                                (enum bcm2711_hdmi_cec_tx_result_e)99) ==
         -EINVAL);
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == 0);
}

static void test_begin_failures_and_recovery(void)
{
  struct bcm2711_hdmi_cec_protocol_s protocol;
  struct bcm2711_hdmi_cec_protocol_ops_s op = ops();
  uint8_t frame[2] = { 0x04u, 0x82u };
  uint8_t second[2] = { 0x04u, 0x8au };

  reset();
  memset(&protocol, 0, sizeof(protocol));
  assert(bcm2711_hdmi_cec_protocol_initialize(&protocol, &op) == 0);
  g_begin_result = -EIO;
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 2u, 3u) ==
         -EIO);
  assert(protocol.fault && protocol.count == 0u && protocol.accepted == 0u);
  assert(bcm2711_hdmi_cec_protocol_stop(&protocol) == -EUCLEAN);
  assert(bcm2711_hdmi_cec_protocol_recover_close(&protocol) == 0);
  assert(!protocol.fault && protocol.count == 0u);
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == 0);

  reset();
  memset(&protocol, 0, sizeof(protocol));
  assert(bcm2711_hdmi_cec_protocol_initialize(&protocol, &op) == 0);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 2u, 2u) == 0);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, second, 2u, 2u) == 0);
  g_begin_result = -EIO;
  assert(bcm2711_hdmi_cec_protocol_tx_complete(
    &protocol, BCM2711_HDMI_CEC_TX_NACK) == -EIO);
  assert(protocol.fault && protocol.count == 2u && !protocol.active);
  assert(protocol.queue[protocol.head].attempts == 1u);
  assert(bcm2711_hdmi_cec_protocol_tx_complete(
    &protocol, BCM2711_HDMI_CEC_TX_OK) == -EUCLEAN);
  assert(bcm2711_hdmi_cec_protocol_stop(&protocol) == -EUCLEAN);
  assert(bcm2711_hdmi_cec_protocol_recover_close(&protocol) == 0);
  assert(!protocol.fault && !protocol.active && protocol.count == 0u);
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == 0);
}

static void test_rx_single_slot(void)
{
  struct bcm2711_hdmi_cec_protocol_s protocol;
  struct bcm2711_hdmi_cec_protocol_ops_s op = ops();
  uint8_t rx[2] = { 0x00u, 0x36u };
  uint8_t next[2] = { 0x00u, 0x9fu };
  uint8_t output[BCM2711_HDMI_CEC_MAX_MESSAGE];
  size_t length;

  reset();
  memset(&protocol, 0, sizeof(protocol));
  assert(bcm2711_hdmi_cec_protocol_initialize(&protocol, &op) == 0);
  assert(bcm2711_hdmi_cec_protocol_rx(&protocol, NULL, 2u) == -EINVAL);
  assert(bcm2711_hdmi_cec_protocol_rx(&protocol, rx, 0u) == -EINVAL);
  assert(bcm2711_hdmi_cec_protocol_rx(&protocol, rx, 2u) == 0);
  assert(protocol.rx_pending && protocol.received == 1u);
  assert(bcm2711_hdmi_cec_protocol_rx(&protocol, next, 2u) == -EBUSY);
  length = 1u;
  assert(bcm2711_hdmi_cec_protocol_receive(&protocol, output, &length) ==
         -ENOSPC);
  assert(protocol.rx_pending);
  length = sizeof(output);
  assert(bcm2711_hdmi_cec_protocol_receive(&protocol, output, &length) == 0);
  assert(length == 2u && output[0] == rx[0] && output[1] == rx[1]);
  assert(!protocol.rx_pending && protocol.delivered == 1u);
  assert(bcm2711_hdmi_cec_protocol_rx(&protocol, next, 2u) == 0);
  assert(bcm2711_hdmi_cec_protocol_stop(&protocol) == -EBUSY);
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == -EBUSY);
  length = sizeof(output);
  assert(bcm2711_hdmi_cec_protocol_receive(&protocol, output, &length) == 0);
  assert(bcm2711_hdmi_cec_protocol_stop(&protocol) == 0);
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == 0);
}

static void test_timeout_and_uninitialize_guards(void)
{
  struct bcm2711_hdmi_cec_protocol_s protocol;
  struct bcm2711_hdmi_cec_protocol_ops_s op = ops();
  uint8_t frame[2] = { 0x04u, 0x82u };

  reset();
  memset(&protocol, 0, sizeof(protocol));
  assert(bcm2711_hdmi_cec_protocol_initialize(&protocol, &op) == 0);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 2u, 1u) == 0);
  assert(bcm2711_hdmi_cec_protocol_timeout(&protocol) == -ETIMEDOUT);
  assert(protocol.fault && protocol.active && protocol.failed == 1u);
  assert(bcm2711_hdmi_cec_protocol_timeout(&protocol) == -EUCLEAN);
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 2u, 1u) ==
         -EUCLEAN);
  assert(bcm2711_hdmi_cec_protocol_rx(&protocol, frame, 2u) == -EUCLEAN);
  assert(bcm2711_hdmi_cec_protocol_stop(&protocol) == -EUCLEAN);
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == -EUCLEAN);
  g_interrupt = true;
  assert(bcm2711_hdmi_cec_protocol_recover_close(&protocol) == -EPERM);
  g_interrupt = false;
  assert(bcm2711_hdmi_cec_protocol_recover_close(&protocol) == 0);
  assert(!protocol.fault && !protocol.active && protocol.count == 0u);
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == 0);
}

static struct bcm2711_hdmi_cec_protocol_s *g_callback_protocol;
static int g_callback_result;

static void complete_inside_begin(void *context)
{
  (void)context;
  if (g_callback_protocol != NULL)
    {
      g_callback_result = bcm2711_hdmi_cec_protocol_tx_complete(
        g_callback_protocol, BCM2711_HDMI_CEC_TX_OK);
    }
}

static void test_invalid_tx_completion_race(void)
{
  struct bcm2711_hdmi_cec_protocol_s protocol;
  struct bcm2711_hdmi_cec_protocol_ops_s op = ops();
  uint8_t frame[2] = { 0x04u, 0x82u };

  reset();
  memset(&protocol, 0, sizeof(protocol));
  assert(bcm2711_hdmi_cec_protocol_initialize(&protocol, &op) == 0);
  g_callback_protocol = &protocol;
  g_callback_result = 0;
  g_on_begin = complete_inside_begin;
  assert(bcm2711_hdmi_cec_protocol_transmit(&protocol, frame, 2u, 1u) == 0);
  assert(g_callback_result == -EAGAIN);
  assert(!protocol.fault && protocol.active && protocol.count == 1u);
  assert(bcm2711_hdmi_cec_protocol_tx_complete(
    &protocol, BCM2711_HDMI_CEC_TX_OK) == 0);
  g_on_begin = NULL;
  g_callback_protocol = NULL;
  assert(bcm2711_hdmi_cec_protocol_uninitialize(&protocol) == 0);
}

int main(void)
{
  test_lifecycle_and_parameters();
  test_fifo_and_queue_full();
  test_nack_retry_and_terminal_errors();
  test_begin_failures_and_recovery();
  test_rx_single_slot();
  test_timeout_and_uninitialize_guards();
  test_invalid_tx_completion_race();
  puts("HDMI CEC protocol tests passed.");
  return 0;
}
