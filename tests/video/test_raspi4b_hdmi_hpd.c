/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "raspi4b_hdmi_hpd.h"

static bool g_interrupt;
static int g_observe_result;
static uint32_t g_hotplug;
static bool g_connected;
static unsigned int g_observe_calls;
static int g_l2_unmask_result;
static uint32_t g_l2_bits;
static int g_l2_dispatch_result;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

int raspi4b_hdmi_observe(struct raspi4b_hdmi_s *session,
                         struct bcm2711_hdmi_status_s *status)
{
  (void)session;
  g_observe_calls++;
  if (g_observe_result < 0)
    {
      return g_observe_result;
    }
  status->hotplug = g_hotplug;
  status->connected = g_connected;
  return 0;
}

int raspi4b_hdmi_l2_set_dispatch(struct raspi4b_hdmi_l2_s *session,
                                 bcm2711_hdmi_l2_dispatch_t dispatch,
                                 void *context)
{
  (void)session;
  (void)context;
  return dispatch == NULL ? -EINVAL : g_l2_dispatch_result;
}

int bcm2711_hdmi_l2_unmask_bits(struct bcm2711_hdmi_l2_session_s *session,
                                uint32_t bits)
{
  (void)session;
  g_l2_bits |= bits;
  return g_l2_unmask_result;
}

int bcm2711_hdmi_l2_mask_bits(struct bcm2711_hdmi_l2_session_s *session,
                              uint32_t bits)
{
  (void)session;
  g_l2_bits &= ~bits;
  return g_l2_unmask_result;
}

static void reset(void)
{
  g_interrupt = false;
  g_observe_result = 0;
  g_hotplug = 0u;
  g_connected = false;
  g_observe_calls = 0u;
  g_l2_unmask_result = 0;
  g_l2_bits = 0u;
  g_l2_dispatch_result = 0;
}

static void make(struct raspi4b_hdmi_hpd_s *owner,
                 struct raspi4b_hdmi_s *hdmi,
                 struct raspi4b_hdmi_l2_s *l2)
{
  memset(owner, 0, sizeof(*owner));
  memset(hdmi, 0, sizeof(*hdmi));
  memset(l2, 0, sizeof(*l2));
  reset();
}

static void normal(void)
{
  struct raspi4b_hdmi_hpd_s owner;
  struct raspi4b_hdmi_s hdmi;
  struct raspi4b_hdmi_l2_s l2;
  bool connected;
  uint32_t hotplug;

  make(&owner, &hdmi, &l2);
  assert(raspi4b_hdmi_hpd_initialize(&owner, &hdmi, &l2) == 0);
  assert(raspi4b_hdmi_hpd_start(&owner) == 0);
  assert(g_l2_bits == RASPI4B_HDMI_HPD_BITS && g_observe_calls == 0u);
  assert(raspi4b_hdmi_hpd_irq(&owner, BCM2711_HDMI_HPD_EVENT_CONNECTED) == 0);
  g_hotplug = 5u;
  g_connected = true;
  assert(raspi4b_hdmi_hpd_service(&owner, &connected, &hotplug) == 0);
  assert(connected && hotplug == 5u && g_observe_calls == 1u);
  assert(raspi4b_hdmi_hpd_stop(&owner) == 0 && g_l2_bits == 0u);
  assert(raspi4b_hdmi_hpd_close(&owner) == 0);
}

static void failures(void)
{
  struct raspi4b_hdmi_hpd_s owner;
  struct raspi4b_hdmi_s hdmi;
  struct raspi4b_hdmi_l2_s l2;
  bool connected = false;
  uint32_t hotplug = 0u;

  make(&owner, &hdmi, &l2);
  assert(raspi4b_hdmi_hpd_initialize(&owner, &hdmi, &l2) == 0);
  g_l2_unmask_result = -EIO;
  assert(raspi4b_hdmi_hpd_start(&owner) == -EIO && owner.fault);
  g_l2_unmask_result = 0;
  assert(raspi4b_hdmi_hpd_recover_close(&owner) == 0 && !owner.fault);
  assert(raspi4b_hdmi_hpd_close(&owner) == 0);

  make(&owner, &hdmi, &l2);
  assert(raspi4b_hdmi_hpd_initialize(&owner, &hdmi, &l2) == 0);
  assert(raspi4b_hdmi_hpd_start(&owner) == 0);
  assert(raspi4b_hdmi_hpd_irq(&owner, BCM2711_HDMI_HPD_EVENT_REMOVED) == 0);
  g_observe_result = -EIO;
  assert(raspi4b_hdmi_hpd_service(&owner, &connected, &hotplug) == -EIO);
  assert(owner.fault && owner.hpd.pending != 0u);
  g_observe_result = 0;
  assert(raspi4b_hdmi_hpd_recover_close(&owner) == 0 && !owner.fault);
  assert(raspi4b_hdmi_hpd_close(&owner) == 0);
}

int main(void)
{
  normal();
  failures();
  puts("Pi 4B HDMI HPD board tests passed.");
  return 0;
}
