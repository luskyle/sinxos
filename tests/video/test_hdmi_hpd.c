/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_hpd.h"

static bool g_interrupt;
static unsigned int g_observations;
static uint32_t g_hotplug;
static bool g_connected;
static bool g_fail_observe;
static bool g_bad_read;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static int observe(void *context, uint32_t *hotplug, bool *connected)
{
  (void)context;
  g_observations++;
  if (g_fail_observe)
    {
      return -EIO;
    }
  *hotplug = g_bad_read ? UINT32_MAX : g_hotplug;
  *connected = g_connected;
  return 0;
}

static const struct bcm2711_hdmi_hpd_ops_s g_ops = { observe, NULL };

static void reset(void)
{
  g_interrupt = false;
  g_observations = 0u;
  g_hotplug = 0u;
  g_connected = false;
  g_fail_observe = false;
  g_bad_read = false;
}

static void normal(void)
{
  struct bcm2711_hdmi_hpd_s hpd;
  bool connected;
  uint32_t hotplug;

  memset(&hpd, 0, sizeof(hpd));
  reset();
  assert(bcm2711_hdmi_hpd_initialize(NULL, &g_ops) == -EINVAL);
  assert(bcm2711_hdmi_hpd_initialize(&hpd, NULL) == -EINVAL);
  assert(bcm2711_hdmi_hpd_initialize(&hpd, &g_ops) == 0);
  assert(bcm2711_hdmi_hpd_irq(&hpd, 0u) == -EINVAL);
  assert(bcm2711_hdmi_hpd_irq(&hpd, 4u) == -EINVAL);
  assert(bcm2711_hdmi_hpd_irq(&hpd, BCM2711_HDMI_HPD_EVENT_CONNECTED) == 0);
  assert(bcm2711_hdmi_hpd_peek(&hpd) == BCM2711_HDMI_HPD_EVENT_CONNECTED);
  assert(bcm2711_hdmi_hpd_uninitialize(&hpd) == -EBUSY);
  g_hotplug = 1u;
  g_connected = true;
  assert(bcm2711_hdmi_hpd_observe(&hpd, &connected, &hotplug) == 0);
  assert(connected && hotplug == 1u && hpd.status_valid &&
         bcm2711_hdmi_hpd_peek(&hpd) == BCM2711_HDMI_HPD_EVENT_CONNECTED);
  g_interrupt = true;
  assert(bcm2711_hdmi_hpd_service(&hpd, &connected, &hotplug) == -EPERM);
  g_interrupt = false;
  g_hotplug = 3u;
  g_connected = true;
  assert(bcm2711_hdmi_hpd_service(&hpd, &connected, &hotplug) == 0);
  assert(connected && hotplug == 3u && hpd.status_valid &&
         hpd.connected && hpd.hotplug == 3u);
  assert(bcm2711_hdmi_hpd_peek(&hpd) == 0);
  assert(bcm2711_hdmi_hpd_service(&hpd, &connected, &hotplug) == -ENOENT);
  assert(bcm2711_hdmi_hpd_irq(&hpd, BCM2711_HDMI_HPD_EVENT_REMOVED) == 0);
  g_hotplug = 0u;
  g_connected = false;
  assert(bcm2711_hdmi_hpd_service_line(&hpd, 1u, &connected, &hotplug) == 0);
  assert(!connected && hotplug == 0u);
  assert(bcm2711_hdmi_hpd_uninitialize(&hpd) == 0);
}

static void failure_retry(void)
{
  struct bcm2711_hdmi_hpd_s hpd;
  bool connected = true;
  uint32_t hotplug = 7u;

  memset(&hpd, 0, sizeof(hpd));
  reset();
  assert(bcm2711_hdmi_hpd_initialize(&hpd, &g_ops) == 0);
  assert(bcm2711_hdmi_hpd_irq(&hpd, 3u) == 0);
  g_fail_observe = true;
  assert(bcm2711_hdmi_hpd_service(&hpd, &connected, &hotplug) == -EIO);
  assert(hpd.fault && bcm2711_hdmi_hpd_peek(&hpd) == 3);
  g_fail_observe = false;
  assert(bcm2711_hdmi_hpd_recover_close(&hpd) == 0);
  assert(!hpd.fault && bcm2711_hdmi_hpd_peek(&hpd) == 0);
  assert(bcm2711_hdmi_hpd_uninitialize(&hpd) == 0);

  memset(&hpd, 0, sizeof(hpd));
  reset();
  assert(bcm2711_hdmi_hpd_initialize(&hpd, &g_ops) == 0);
  assert(bcm2711_hdmi_hpd_irq(&hpd, 1u) == 0);
  g_bad_read = true;
  assert(bcm2711_hdmi_hpd_service(&hpd, &connected, &hotplug) == -EUCLEAN);
  assert(hpd.fault && bcm2711_hdmi_hpd_peek(&hpd) == 1);
  assert(bcm2711_hdmi_hpd_uninitialize(&hpd) == -EUCLEAN);
  assert(bcm2711_hdmi_hpd_recover_close(&hpd) == 0);
  assert(bcm2711_hdmi_hpd_uninitialize(&hpd) == 0);
}

int main(void)
{
  normal();
  failure_retry();
  puts("BCM2711 HDMI HPD event tests passed.");
  return 0;
}
