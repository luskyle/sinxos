/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_hdmi_cec_irq.h"

static bool g_interrupt;
static int g_l2_start;
static int g_parent_result;
static unsigned int g_parent_acquire;
static unsigned int g_parent_arm;
static unsigned int g_parent_disarm;
static unsigned int g_parent_release;
static int g_l2_stop;
static unsigned int g_client_start;
static unsigned int g_client_stop;
static bcm2711_hdmi_l2_dispatch_t g_dispatch;
static void *g_dispatch_context;
static uint32_t g_control;
static uint32_t g_rx;
static uint32_t g_l2_pending;
static unsigned int g_reads;
static unsigned int g_writes;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static int read_cec(void *context, uint32_t offset, uint32_t *value)
{
  (void)context;
  g_reads++;
  assert(offset == 0x010u || (offset >= 0x038u && offset <= 0x044u));
  *value = offset == 0x010u ? g_control : g_rx;
  return 0;
}

static int write_cec(void *context, uint32_t offset, uint32_t value)
{
  (void)context;
  g_writes++;
  assert(offset == 0x010u);
  g_control = value;
  return 0;
}

static void barrier(void *context)
{
  (void)context;
}

static void reset(void)
{
  g_interrupt = false;
  g_l2_start = 0;
  g_l2_stop = 0;
  g_parent_result = 0;
  g_parent_acquire = 0u;
  g_parent_arm = 0u;
  g_parent_disarm = 0u;
  g_parent_release = 0u;
  g_client_start = 0u;
  g_client_stop = 0u;
  g_dispatch = NULL;
  g_dispatch_context = NULL;
  g_control = 0u;
  g_rx = 0u;
  g_l2_pending = 0u;
  g_reads = 0u;
  g_writes = 0u;
}

int raspi4b_hdmi_l2_controller_parent_acquire(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  (void)controller;
  g_parent_acquire++;
  return g_parent_result;
}

int raspi4b_hdmi_l2_controller_parent_disarm(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  (void)controller;
  g_parent_disarm++;
  return g_parent_result;
}

int raspi4b_hdmi_l2_controller_parent_arm(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  (void)controller;
  g_parent_arm++;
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
  (void)controller;
  return 0;
}


int raspi4b_hdmi_l2_client_start(struct raspi4b_hdmi_l2_s *session,
                                 unsigned int client,
                                 bcm2711_hdmi_l2_dispatch_t dispatch,
                                 void *context)
{
  (void)session;
  assert(client == RASPI4B_HDMI_L2_CLIENT_CEC);
  g_client_start++;
  g_dispatch = dispatch;
  g_dispatch_context = context;
  return g_l2_start;
}

int raspi4b_hdmi_l2_client_stop(struct raspi4b_hdmi_l2_s *session,
                                unsigned int client)
{
  (void)session;
  assert(client == RASPI4B_HDMI_L2_CLIENT_CEC);
  g_client_stop++;
  return g_l2_stop;
}

static struct raspi4b_hdmi_l2_controller_s l2_controller;

static void make(struct raspi4b_hdmi_cec_irq_s *owner,
                 struct raspi4b_hdmi_s *hdmi,
                 struct raspi4b_hdmi_l2_s *l2)
{
  struct bcm2711_hdmi_cec_ops_s ops = { read_cec, write_cec, barrier, NULL };

  memset(owner, 0, sizeof(*owner));
  memset(hdmi, 0, sizeof(*hdmi));
  memset(l2, 0, sizeof(*l2));
  l2->controller = &l2_controller;
  memset(&l2_controller, 0, sizeof(l2_controller));
  hdmi->cec.identity = &hdmi->cec;
  hdmi->cec.ready = true;
  hdmi->cec.ops = ops;
  hdmi->cec.enabled = true;
  hdmi->clock_acquired = true;
  l2->port = 0u;
  reset();
}

static void normal(void)
{
  struct raspi4b_hdmi_cec_irq_s owner;
  struct raspi4b_hdmi_s hdmi;
  struct raspi4b_hdmi_l2_s l2;
  uint8_t message[16];
  size_t length = sizeof(message);
  uint32_t events = 0u;

  make(&owner, &hdmi, &l2);
  assert(raspi4b_hdmi_cec_irq_initialize(NULL, &hdmi, &l2) == -EINVAL);
  assert(raspi4b_hdmi_cec_irq_initialize(&owner, NULL, &l2) == -EINVAL);
  assert(raspi4b_hdmi_cec_irq_initialize(&owner, &hdmi, NULL) == -EINVAL);
  assert(raspi4b_hdmi_cec_irq_initialize(&owner, &hdmi, &l2) == 0);
  assert(raspi4b_hdmi_cec_irq_start(&owner) == 0);
  assert(g_client_start == 1u && g_dispatch != NULL);
  assert(g_parent_acquire == 1u && g_parent_disarm == 1u && g_parent_arm == 1u);
  g_l2_pending = UINT32_C(0x01);
  g_control = (UINT32_C(1) << 31) | (UINT32_C(1) << 20);
  assert(g_dispatch(g_dispatch_context, g_l2_pending) == 0);
  assert(raspi4b_hdmi_cec_irq_service(&owner, &events) == 0);
  assert(events == BCM2711_HDMI_CEC_EVENT_TX);
  assert((g_control & (UINT32_C(1) << 20)) == 0u);
  g_l2_pending = UINT32_C(0x02);
  g_control = (UINT32_C(1) << 29) | (UINT32_C(1) << 28);
  g_rx = UINT32_C(0x00000088);
  assert(g_dispatch(g_dispatch_context, g_l2_pending) == 0);
  assert(raspi4b_hdmi_cec_irq_service(&owner, &events) == 0);
  assert(events == BCM2711_HDMI_CEC_EVENT_RX);
  assert(raspi4b_hdmi_cec_irq_receive(&owner, message, &length) == 0);
  assert(length == 1u && message[0] == 0x88u);
  assert(raspi4b_hdmi_cec_irq_stop(&owner) == 0);
  assert(g_client_stop == 1u && g_parent_release == 1u);
  owner.irq.pending = 0u;
  assert(raspi4b_hdmi_cec_irq_close(&owner) == 0);

  make(&owner, &hdmi, &l2);
  l2.port = 1u;
  assert(raspi4b_hdmi_cec_irq_initialize(&owner, &hdmi, &l2) == 0);
  assert(raspi4b_hdmi_cec_irq_start(&owner) == 0);
  g_control = (UINT32_C(1) << 31) | (UINT32_C(1) << 20);
  assert(g_dispatch(g_dispatch_context, UINT32_C(0x100)) == 0);
  assert(raspi4b_hdmi_cec_irq_service(&owner, &events) == 0);
  assert(events == BCM2711_HDMI_CEC_EVENT_TX);
  assert(raspi4b_hdmi_cec_irq_stop(&owner) == 0);
  assert(raspi4b_hdmi_cec_irq_close(&owner) == 0);
}

static void failures(void)
{
  struct raspi4b_hdmi_cec_irq_s owner;
  struct raspi4b_hdmi_s hdmi;
  struct raspi4b_hdmi_l2_s l2;
  uint32_t events;

  make(&owner, &hdmi, &l2);
  assert(raspi4b_hdmi_cec_irq_initialize(&owner, &hdmi, &l2) == 0);
  g_l2_start = -EIO;
  g_parent_result = 0;
  assert(raspi4b_hdmi_cec_irq_start(&owner) == -EIO && owner.fault);
  assert(g_parent_acquire == 1u && g_parent_release == 1u);
  g_l2_start = 0;
  g_l2_stop = 0;
  assert(raspi4b_hdmi_cec_irq_recover_close(&owner) == 0 && !owner.fault);
  assert(raspi4b_hdmi_cec_irq_close(&owner) == 0);

  make(&owner, &hdmi, &l2);
  assert(raspi4b_hdmi_cec_irq_initialize(&owner, &hdmi, &l2) == 0);
  g_parent_result = -EIO;
  assert(raspi4b_hdmi_cec_irq_start(&owner) == -EIO);
  assert(owner.fault == owner.l2->controller->controller.fault);
  assert(g_parent_acquire == 1u && !owner.parent_held);
  g_parent_result = 0;
  assert(raspi4b_hdmi_cec_irq_recover_close(&owner) == 0 && !owner.fault);
  assert(g_parent_release == 0u);
  assert(raspi4b_hdmi_cec_irq_close(&owner) == 0);

  make(&owner, &hdmi, &l2);
  assert(raspi4b_hdmi_cec_irq_initialize(&owner, &hdmi, &l2) == 0);
  assert(raspi4b_hdmi_cec_irq_start(&owner) == 0);
  g_l2_pending = UINT32_C(0x01);
  assert(g_dispatch(g_dispatch_context, g_l2_pending) == 0);
  g_interrupt = true;
  assert(raspi4b_hdmi_cec_irq_service(&owner, &events) == -EPERM);
  g_interrupt = false;
  hdmi.clock_acquired = false;
  assert(raspi4b_hdmi_cec_irq_service(&owner, &events) == -EBUSY);
  hdmi.clock_acquired = true;
  assert(raspi4b_hdmi_cec_irq_close(&owner) == -EBUSY);
  g_control = (UINT32_C(1) << 31) | (UINT32_C(1) << 20);
  assert(raspi4b_hdmi_cec_irq_service(&owner, &events) == 0);
  assert(raspi4b_hdmi_cec_irq_stop(&owner) == 0);
  assert(g_client_stop == 1u);
  assert(raspi4b_hdmi_cec_irq_close(&owner) == 0);
}

int main(void)
{
  normal();
  failures();
  puts("Pi 4B HDMI CEC IRQ board tests passed.");
  return 0;
}
