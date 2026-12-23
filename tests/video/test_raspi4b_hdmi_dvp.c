/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_hdmi_dvp.h"

static uint32_t g_misc;
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_barriers;
static int g_fail_read_at;
static int g_corrupt_read_at;
static bool g_fail_write;
static bool g_fail_verify;
static bool g_interrupt;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

uint32_t getreg32(unsigned long address)
{
  assert(address == RASPI4B_HDMI_DVP_BASE + BCM2711_DVP_MISC_CONFIG);
  g_reads++;
  if ((int)g_reads == g_fail_read_at)
    {
      return UINT32_MAX;
    }
  if (g_fail_verify)
    {
      g_fail_verify = false;
      return UINT32_MAX;
    }
  return ((int)g_reads == g_corrupt_read_at) ? g_misc ^ 1u : g_misc;
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address == RASPI4B_HDMI_DVP_BASE + BCM2711_DVP_MISC_CONFIG);
  g_writes++;
  if (!g_fail_write)
    {
      g_misc = value;
    }
}

void ARM64_DSB(void)
{
  g_barriers++;
}

static void reset(uint32_t value)
{
  g_misc = value;
  g_reads = 0u;
  g_writes = 0u;
  g_barriers = 0u;
  g_fail_read_at = -1;
  g_corrupt_read_at = -1;
  g_fail_write = false;
  g_fail_verify = false;
  g_interrupt = false;
}

static void normal(void)
{
  struct raspi4b_hdmi_dvp_controller_s controller = {0};
  struct raspi4b_hdmi_dvp_s zero = {0};
  struct raspi4b_hdmi_dvp_s one = {0};

  reset(0x18u);
  assert(raspi4b_hdmi_dvp_controller_initialize(NULL) == -EINVAL);
  assert(g_reads == 0u && g_writes == 0u);
  assert(raspi4b_hdmi_dvp_controller_initialize(&controller) == 0);
  assert(controller.ready && controller.controller.original == 0x18u);
  assert(raspi4b_hdmi_dvp_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_dvp_initialize(&one, &controller, 1u) == 0);
  assert(raspi4b_hdmi_dvp_start(&zero) == 0);
  assert(g_misc == 0x10u && g_writes == 1u);
  assert(raspi4b_hdmi_dvp_start(&zero) == -EBUSY);
  assert(raspi4b_hdmi_dvp_start(&one) == 0);
  assert(g_misc == 0u && g_writes == 2u);
  assert(raspi4b_hdmi_dvp_stop(&one) == 0);
  assert(raspi4b_hdmi_dvp_stop(&zero) == 0);
  assert(g_misc == 0x18u);
  assert(raspi4b_hdmi_dvp_close(&zero) == 0);
  assert(raspi4b_hdmi_dvp_close(&one) == 0);
  assert(raspi4b_hdmi_dvp_controller_close(&controller) == 0);
}

static void failures(void)
{
  struct raspi4b_hdmi_dvp_controller_s controller = {0};
  struct raspi4b_hdmi_dvp_s zero = {0};
  struct raspi4b_hdmi_dvp_s one = {0};

  reset(0x18u);
  assert(raspi4b_hdmi_dvp_controller_initialize(&controller) == 0);
  assert(raspi4b_hdmi_dvp_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_dvp_initialize(&one, &controller, 1u) == 0);
  assert(raspi4b_hdmi_dvp_start(&zero) == 0);
  g_fail_write = true;
  assert(raspi4b_hdmi_dvp_start(&one) == -EUCLEAN && one.fault);
  assert(raspi4b_hdmi_dvp_start(&one) == -EUCLEAN);
  g_fail_write = false;
  assert(raspi4b_hdmi_dvp_recover_close(&one) == 0 && !one.fault);
  assert(raspi4b_hdmi_dvp_stop(&zero) == 0);
  assert(raspi4b_hdmi_dvp_close(&zero) == 0 && raspi4b_hdmi_dvp_close(&one) == 0);
  assert(raspi4b_hdmi_dvp_controller_close(&controller) == 0);

  reset(0x18u);
  assert(raspi4b_hdmi_dvp_controller_initialize(&controller) == 0);
  assert(raspi4b_hdmi_dvp_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_dvp_start(&zero) == 0);
  g_fail_verify = true;
  assert(raspi4b_hdmi_dvp_stop(&zero) == -EIO && zero.fault);
  assert(raspi4b_hdmi_dvp_recover_close(&zero) == 0 && g_misc == 0x18u);
  memset(&zero, 0, sizeof(zero));
  assert(raspi4b_hdmi_dvp_controller_close(&controller) == 0);

  reset(0x18u);
  assert(raspi4b_hdmi_dvp_controller_initialize(&controller) == 0);
  assert(raspi4b_hdmi_dvp_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_dvp_start(&zero) == 0);
  g_corrupt_read_at = (int)g_reads + 1;
  assert(raspi4b_hdmi_dvp_stop(&zero) == -EUCLEAN && zero.fault);
  g_corrupt_read_at = -1;
  assert(raspi4b_hdmi_dvp_recover_close(&zero) == 0);
  memset(&zero, 0, sizeof(zero));
  assert(raspi4b_hdmi_dvp_controller_close(&controller) == 0);
}

static void reset_unavailable(void)
{
  struct raspi4b_hdmi_dvp_controller_s controller = {0};
  struct raspi4b_hdmi_dvp_s zero = {0};

  reset(0x18u);
  assert(raspi4b_hdmi_dvp_controller_initialize(&controller) == 0);
  assert(raspi4b_hdmi_dvp_initialize(&zero, &controller, 0u) == 0);
  assert(raspi4b_hdmi_dvp_reset(NULL) == -ENODEV);
  assert(raspi4b_hdmi_dvp_reset(&zero) == -ENOTSUP);
  g_interrupt = true;
  assert(raspi4b_hdmi_dvp_start(&zero) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_dvp_controller_close(&controller) == 0);
}

int main(void)
{
  normal();
  failures();
  reset_unavailable();
  puts("Pi 4B HDMI DVP controller tests passed.");
  return 0;
}
