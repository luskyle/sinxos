/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_timing.h"

static void standard_640x480(void)
{
  struct bcm2711_hdmi_timing_s timing =
  {
    640u, 656u, 752u, 800u,
    480u, 490u, 492u, 525u,
    false, false, false, false
  };
  struct bcm2711_hdmi_timing_plan_s plan;
  uint32_t expected_vid = UINT32_C(0xf8800000);

  memset(&plan, 0x5a, sizeof(plan));
  assert(bcm2711_hdmi_timing_plan(0u, &timing, &plan) == 0);
  assert(plan.horza == UINT32_C(0x00100280));
  assert(plan.horzb == UINT32_C(0x00300060));
  assert(plan.verta == UINT32_C(0x020a01e0));
  assert(plan.vertb_even == UINT32_C(0x01900021));
  assert(plan.vertb_odd == plan.vertb_even);
  assert(plan.misc_control == 0u);
  assert(plan.vid_control == expected_vid);
  assert(plan.scheduler_prepare == UINT32_C(0x8020));
  assert(plan.scheduler_mode == UINT32_C(1));
}

static void polarity_double_and_interlace(void)
{
  struct bcm2711_hdmi_timing_s timing =
  {
    1280u, 1390u, 1430u, 1650u,
    720u, 725u, 730u, 750u,
    true, true, true, true
  };
  struct bcm2711_hdmi_timing_plan_s plan;

  assert(bcm2711_hdmi_timing_plan(1u, &timing, &plan) == 0);
  assert(plan.horza == UINT32_C(0x00dcca00));
  assert(plan.horzb == UINT32_C(0x01b80050));
  assert(plan.verta == UINT32_C(0x050502d0));
  assert(plan.vertb_even == UINT32_C(0x06720014));
  assert(plan.vertb_odd == UINT32_C(0x06720015));
  assert(plan.vertb_odd == plan.vertb_even + 1u);
  assert(plan.misc_control == 1u);
  assert(plan.vid_control == UINT32_C(0xe0800000));
}

static void interlaced_odd_back_porch(void)
{
  struct bcm2711_hdmi_timing_s timing =
  {
    640u, 656u, 752u, 800u,
    480u, 490u, 492u, 525u,
    false, false, true, false
  };
  struct bcm2711_hdmi_timing_plan_s plan;

  assert(bcm2711_hdmi_timing_plan(0u, &timing, &plan) == 0);
  assert(plan.vertb_even == UINT32_C(0x01900021));
  assert(plan.vertb_odd == UINT32_C(0x01900022));
  assert(plan.vertb_odd != plan.vertb_even);
}

static void field_limits_and_rejection(void)
{
  struct bcm2711_hdmi_timing_s timing =
  {
    640u, 656u, 752u, 800u,
    480u, 490u, 492u, 525u,
    true, true, false, false
  };
  struct bcm2711_hdmi_timing_plan_s plan;
  struct bcm2711_hdmi_timing_plan_s before;
  int ret;

  memset(&before, 0x3c, sizeof(before));
  plan = before;
  assert(bcm2711_hdmi_timing_plan(2u, &timing, &plan) == -EINVAL);
  assert(bcm2711_hdmi_timing_plan(0u, NULL, &plan) == -EINVAL);
  assert(bcm2711_hdmi_timing_plan(0u, &timing, NULL) == -EINVAL);
  assert(memcmp(&before, &plan, sizeof(plan)) == 0);

  timing.vsync_end = timing.vsync_start;
  assert(bcm2711_hdmi_timing_plan(0u, &timing, &plan) == -EINVAL);
  timing = (struct bcm2711_hdmi_timing_s)
    { 640u, 656u, 752u, 800u, 480u, 490u, 492u, 525u,
      true, true, false, false };
  timing.hsync_end = timing.hsync_start;
  assert(bcm2711_hdmi_timing_plan(0u, &timing, &plan) == -EINVAL);

  timing.htotal = UINT32_C(0x2001);
  timing.hsync_end = timing.hsync_start + 1u;
  ret = bcm2711_hdmi_timing_plan(0u, &timing, &plan);
  assert(ret == -ERANGE);
  assert(memcmp(&before, &plan, sizeof(plan)) == 0);

  timing = (struct bcm2711_hdmi_timing_s)
    { UINT32_C(0x4000), UINT32_C(0x4001), UINT32_C(0x4002),
      UINT32_C(0x4003), 1u, 2u, 3u, 4u,
      true, true, false, false };
  assert(bcm2711_hdmi_timing_plan(0u, &timing, &plan) == -ERANGE);
}

int main(void)
{
  standard_640x480();
  polarity_double_and_interlace();
  interlaced_odd_back_porch();
  field_limits_and_rejection();
  puts("BCM2711 HDMI timing plan tests passed.");
  return 0;
}
