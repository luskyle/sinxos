/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_cec_irq.h"

#define CEC_CNTRL_1 0x010u
#define CEC_CNTRL_5 0x020u
#define CEC_TX_EOM (UINT32_C(1) << 31)
#define CEC_TX_GOOD (UINT32_C(1) << 30)
#define CEC_RX_EOM (UINT32_C(1) << 29)
#define CEC_RX_GOOD (UINT32_C(1) << 28)
#define CEC_RX_COUNT_SHIFT 24u
#define CEC_CLEAR_RX (UINT32_C(1) << 21)

static uint32_t g_control;
static uint32_t g_rx[4];
static unsigned int g_reads;
static unsigned int g_writes;
static bool g_interrupt;
static bool g_fail_read;
static bool g_fail_write;
static bool g_bad_writeback;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static int read_control(void *context, uint32_t *value)
{
  (void)context;
  g_reads++;
  if (g_fail_read)
    {
      return -EIO;
    }
  *value = g_control;
  return 0;
}

static int write_control(void *context, uint32_t value)
{
  (void)context;
  g_writes++;
  if (g_fail_write)
    {
      return -EIO;
    }
  g_control = value;
  if (g_bad_writeback)
    {
      g_control ^= UINT32_C(1) << 12u;
    }
  return 0;
}

static int read_rx(void *context, unsigned int word, uint32_t *value)
{
  (void)context;
  assert(word < 4u);
  *value = g_rx[word];
  return 0;
}

static void barrier(void *context)
{
  (void)context;
}

static struct bcm2711_hdmi_cec_irq_ops_s ops(void)
{
  return (struct bcm2711_hdmi_cec_irq_ops_s)
  { read_control, write_control, read_rx, barrier, NULL };
}

static void reset(void)
{
  g_control = 0u;
  memset(g_rx, 0, sizeof(g_rx));
  g_reads = 0u;
  g_writes = 0u;
  g_interrupt = false;
  g_fail_read = false;
  g_fail_write = false;
  g_bad_writeback = false;
}

static void normal(void)
{
  struct bcm2711_hdmi_cec_irq_s irq;
  struct bcm2711_hdmi_cec_irq_ops_s op = ops();
  uint8_t message[16];
  size_t length = sizeof(message);
  uint32_t events = 0u;

  memset(&irq, 0, sizeof(irq));
  reset();
  assert(bcm2711_hdmi_cec_irq_initialize(NULL, &op) == -EINVAL);
  assert(bcm2711_hdmi_cec_irq_initialize(&irq, NULL) == -EINVAL);
  assert(bcm2711_hdmi_cec_irq_initialize(&irq, &op) == 0);
  assert(bcm2711_hdmi_cec_irq_initialize(&irq, &op) == -EINVAL);
  assert(bcm2711_hdmi_cec_irq(&irq, 0u) == -EINVAL);
  assert(bcm2711_hdmi_cec_irq(&irq, 4u) == -EINVAL);
  g_control = CEC_TX_EOM | CEC_TX_GOOD;
  assert(bcm2711_hdmi_cec_irq(&irq, BCM2711_HDMI_CEC_EVENT_TX) == 0);
  assert(bcm2711_hdmi_cec_irq_peek(&irq) == BCM2711_HDMI_CEC_EVENT_TX);
  g_interrupt = true;
  assert(bcm2711_hdmi_cec_irq_service(&irq, &events) == -EPERM);
  g_interrupt = false;
  assert(bcm2711_hdmi_cec_irq_service(&irq, &events) == 0);
  assert(events == BCM2711_HDMI_CEC_EVENT_TX && irq.tx_ready &&
         irq.tx_good && !irq.fault);

  reset();
  g_control = CEC_RX_EOM | CEC_RX_GOOD | (3u << CEC_RX_COUNT_SHIFT) |
              (UINT32_C(0x123) << 12u);
  g_rx[0] = UINT32_C(0x44332211);
  assert(bcm2711_hdmi_cec_irq(&irq, BCM2711_HDMI_CEC_EVENT_RX) == 0);
  assert(bcm2711_hdmi_cec_irq_service(&irq, &events) == 0);
  assert(events == BCM2711_HDMI_CEC_EVENT_RX && irq.rx_ready &&
         irq.rx_good && irq.received_valid);
  assert((g_control & CEC_CLEAR_RX) == 0u);
  assert(g_writes >= 2u);
  assert(bcm2711_hdmi_cec_irq_receive(&irq, message, &length) == 0);
  assert(length == 4u && message[0] == 0x11u && message[3] == 0x44u);
  assert(bcm2711_hdmi_cec_irq_receive(&irq, message, &length) == -ENOENT);
  assert(bcm2711_hdmi_cec_irq_uninitialize(&irq) == 0);
}

static void failures(void)
{
  struct bcm2711_hdmi_cec_irq_s irq;
  struct bcm2711_hdmi_cec_irq_ops_s op = ops();
  uint8_t message[16];
  size_t length = sizeof(message);
  uint32_t events;

  memset(&irq, 0, sizeof(irq));
  reset();
  assert(bcm2711_hdmi_cec_irq_initialize(&irq, &op) == 0);
  g_control = CEC_TX_EOM;
  assert(bcm2711_hdmi_cec_irq(&irq, BCM2711_HDMI_CEC_EVENT_TX) == 0);
  assert(bcm2711_hdmi_cec_irq_service(&irq, &events) == 0);
  assert(!irq.tx_good);

  reset();
  memset(&irq, 0, sizeof(irq));
  assert(bcm2711_hdmi_cec_irq_initialize(&irq, &op) == 0);
  g_control = 0u;
  assert(bcm2711_hdmi_cec_irq(&irq, BCM2711_HDMI_CEC_EVENT_RX) == 0);
  assert(bcm2711_hdmi_cec_irq_service(&irq, &events) == -EAGAIN);
  assert(irq.fault);

  reset();
  memset(&irq, 0, sizeof(irq));
  assert(bcm2711_hdmi_cec_irq_initialize(&irq, &op) == 0);
  g_control = CEC_RX_EOM | (3u << CEC_RX_COUNT_SHIFT);
  assert(bcm2711_hdmi_cec_irq(&irq, BCM2711_HDMI_CEC_EVENT_RX) == 0);
  assert(bcm2711_hdmi_cec_irq_service(&irq, &events) == -EBADMSG);
  assert(irq.fault && irq.pending == BCM2711_HDMI_CEC_EVENT_RX);
  assert(bcm2711_hdmi_cec_irq_recover_close(&irq) == 0);
  assert(!irq.fault && irq.pending == 0u);

  reset();
  g_control = CEC_RX_EOM | CEC_RX_GOOD;
  assert(bcm2711_hdmi_cec_irq(&irq, BCM2711_HDMI_CEC_EVENT_RX) == 0);
  g_bad_writeback = true;
  assert(bcm2711_hdmi_cec_irq_service(&irq, &events) == -EUCLEAN);
  assert(irq.fault);
  g_bad_writeback = false;
  assert(bcm2711_hdmi_cec_irq_recover_close(&irq) == 0);

  reset();
  memset(&irq, 0, sizeof(irq));
  assert(bcm2711_hdmi_cec_irq_initialize(&irq, &op) == 0);
  g_control = CEC_RX_EOM | CEC_RX_GOOD | (1u << CEC_RX_COUNT_SHIFT);
  assert(bcm2711_hdmi_cec_irq(&irq, BCM2711_HDMI_CEC_EVENT_RX) == 0);
  length = 2u;
  assert(bcm2711_hdmi_cec_irq_receive(&irq, message, &length) == -ENOENT);
  assert(bcm2711_hdmi_cec_irq_uninitialize(&irq) == -EBUSY);
  assert(bcm2711_hdmi_cec_irq_recover_close(&irq) == -EBUSY);
  assert(bcm2711_hdmi_cec_irq_service(&irq, &events) == 0);
  assert(bcm2711_hdmi_cec_irq_receive(&irq, message, &length) == 0);
  assert(length == 2u);
  irq.observed = 0u;
  irq.received_valid = false;
  assert(bcm2711_hdmi_cec_irq_uninitialize(&irq) == 0);
}

int main(void)
{
  normal();
  failures();
  puts("BCM2711 HDMI CEC IRQ event tests passed.");
  return 0;
}
