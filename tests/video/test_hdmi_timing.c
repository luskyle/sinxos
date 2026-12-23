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


static const uint32_t timing_offsets[8] =
{
  BCM2711_HDMI_TIMING_SCHEDULER, BCM2711_HDMI_TIMING_HORZA,
  BCM2711_HDMI_TIMING_HORZB, BCM2711_HDMI_TIMING_VERTA0,
  BCM2711_HDMI_TIMING_VERTB0, BCM2711_HDMI_TIMING_VERTA1,
  BCM2711_HDMI_TIMING_VERTB1, BCM2711_HDMI_TIMING_MISC
};

static bool g_interrupt;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

struct timing_model_s
{
  uint32_t regs[8];
  unsigned int reads;
  unsigned int writes;
  bool fail_write;
  bool fail_read;
  bool corrupt_readback;
};

static struct timing_model_s g_timing;

static int timing_read_mock(void *context, uint32_t offset, uint32_t *value)
{
  unsigned int index;

  assert(context == &g_timing);
  for (index = 0; index < 8u; index++)
    {
      if (offset == timing_offsets[index])
        {
          break;
        }
    }
  assert(index < 8u);
  g_timing.reads++;
  if (g_timing.fail_read)
    {
      return -EIO;
    }
  *value = g_timing.regs[index];
  return 0;
}

static int timing_write_mock(void *context, uint32_t offset, uint32_t value)
{
  unsigned int index;

  assert(context == &g_timing);
  for (index = 0; index < 8u; index++)
    {
      if (offset == timing_offsets[index])
        {
          break;
        }
    }
  assert(index < 8u);
  g_timing.writes++;
  if (g_timing.fail_write)
    {
      return -EIO;
    }
  g_timing.regs[index] = g_timing.corrupt_readback ?
                         value ^ 1u : value;
  return 0;
}

static void timing_barrier_mock(void *context)
{
  assert(context == &g_timing);
}

static const struct bcm2711_hdmi_timing_ops_s g_timing_ops =
{
  timing_read_mock, timing_write_mock, timing_barrier_mock, &g_timing
};

static void timing_session_normal(void)
{
  struct bcm2711_hdmi_timing_session_s session;
  struct bcm2711_hdmi_timing_s timing =
  {
    640u, 656u, 752u, 800u,
    480u, 490u, 492u, 525u,
    false, false, false, false
  };
  unsigned int index;
  unsigned int base;

  memset(&g_timing, 0, sizeof(g_timing));
  for (index = 0; index < 8u; index++)
    {
      base = index == 0u ? 0x10u : index == 7u ? 0xa5u : index * 0x1111u;
      g_timing.regs[index] = base;
    }
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_timing_session_initialize(&session, &g_timing_ops,
                                                0u) == 0);
  assert(bcm2711_hdmi_timing_session_apply(&session, &timing) == 0);
  assert(g_timing.regs[0] == (0x10u | 0x8020u));
  assert(g_timing.regs[7] == 0xa0u);
  assert(g_timing.regs[1] == UINT32_C(0x00100280));
  assert(g_timing.regs[2] == UINT32_C(0x00300060));
  assert(g_timing.regs[3] == UINT32_C(0x020a01e0));
  assert(g_timing.regs[4] == UINT32_C(0x01900021));
  assert(g_timing.regs[5] == UINT32_C(0x020a01e0));
  assert(g_timing.regs[6] == UINT32_C(0x01900021));
  assert(g_timing.regs[7] == 0xa0u);
  assert(bcm2711_hdmi_timing_session_stop(&session) == 0);
  for (index = 0; index < 8u; index++)
    {
      base = index == 0u ? 0x10u : index == 7u ? 0xa5u : index * 0x1111u;
      assert(g_timing.regs[index] == base);
    }
  assert(bcm2711_hdmi_timing_session_uninitialize(&session) == 0);
}

static void timing_session_failure(void)
{
  struct bcm2711_hdmi_timing_session_s session;
  struct bcm2711_hdmi_timing_s timing =
  {
    640u, 656u, 752u, 800u,
    480u, 490u, 492u, 525u,
    false, false, false, false
  };

  memset(&g_timing, 0, sizeof(g_timing));
  g_timing.regs[0] = 0x10u;
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_timing_session_initialize(&session, &g_timing_ops,
                                                0u) == 0);
  g_timing.fail_read = true;
  assert(bcm2711_hdmi_timing_session_apply(&session, &timing) == -EIO);
  assert(session.fault && !session.snapshot_valid);
  g_timing.fail_read = false;
  unsigned int writes_before = g_timing.writes;
  assert(bcm2711_hdmi_timing_session_recover_close(&session) == 0);
  assert(g_timing.writes == writes_before && !session.fault);
  assert(bcm2711_hdmi_timing_session_uninitialize(&session) == 0);

  memset(&g_timing, 0, sizeof(g_timing));
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_timing_session_initialize(&session, &g_timing_ops,
                                                0u) == 0);
  g_timing.fail_write = true;
  assert(bcm2711_hdmi_timing_session_apply(&session, &timing) == -EIO);
  g_timing.fail_write = false;
  assert(session.fault && session.snapshot_valid);
  assert(bcm2711_hdmi_timing_session_recover_close(&session) == 0);
  assert(bcm2711_hdmi_timing_session_uninitialize(&session) == 0);
}


struct scheduler_model_s
{
  uint32_t scheduler;
  uint32_t vid_ctl;
  bool active;
  bool fail_active;
  bool fail_vid_read;
  unsigned int reads;
  unsigned int fail_read_at;
  unsigned int writes;
  unsigned int fail_write_at;
  unsigned int scheduler_writes;
  unsigned int vid_writes;
};

static struct scheduler_model_s g_scheduler;

static int scheduler_read_mock(void *context, uint32_t offset, uint32_t *value)
{
  unsigned int port = (unsigned int)(uintptr_t)context;

  g_scheduler.reads++;
  if (g_scheduler.fail_read_at != 0u &&
      g_scheduler.reads == g_scheduler.fail_read_at)
    {
      return -EIO;
    }
  if (offset == BCM2711_HDMI_TIMING_SCHEDULER)
    {
      *value = g_scheduler.scheduler;
    }
  else if (offset == (port == 0u ? BCM2711_HDMI_TIMING_VID_CTL_HDMI0 :
                       BCM2711_HDMI_TIMING_VID_CTL_HDMI1))
    {
      *value = g_scheduler.vid_ctl;
    }
  else
    {
      assert(false);
    }
  return 0;
}

static int scheduler_write_mock(void *context, uint32_t offset, uint32_t value)
{
  unsigned int port = (unsigned int)(uintptr_t)context;

  g_scheduler.writes++;
  if (g_scheduler.fail_write_at != 0u &&
      g_scheduler.writes == g_scheduler.fail_write_at)
    {
      return -EIO;
    }
  if (offset == BCM2711_HDMI_TIMING_SCHEDULER)
    {
      g_scheduler.scheduler_writes++;
      g_scheduler.scheduler = value;
      g_scheduler.active = !g_scheduler.fail_active &&
                           (value & BCM2711_HDMI_SCHEDULER_MODE_HDMI) != 0u;
      if (g_scheduler.active)
        {
          g_scheduler.scheduler |= BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE;
        }
      else
        {
          g_scheduler.scheduler &= ~BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE;
        }
    }
  else if (offset == (port == 0u ? BCM2711_HDMI_TIMING_VID_CTL_HDMI0 :
                       BCM2711_HDMI_TIMING_VID_CTL_HDMI1))
    {
      g_scheduler.vid_writes++;
      g_scheduler.vid_ctl = value;
    }
  else
    {
      assert(false);
    }
  return 0;
}

static void scheduler_barrier_mock(void *context)
{
  (void)context;
}

static void scheduler_normal(void)
{
  struct bcm2711_hdmi_scheduler_s scheduler;
  struct bcm2711_hdmi_timing_ops_s ops;

  memset(&g_scheduler, 0, sizeof(g_scheduler));
  g_scheduler.vid_ctl = UINT32_C(0x10);
  ops = (struct bcm2711_hdmi_timing_ops_s)
    { scheduler_read_mock, scheduler_write_mock, scheduler_barrier_mock,
      (void *)0 };
  memset(&scheduler, 0, sizeof(scheduler));
  assert(bcm2711_hdmi_scheduler_initialize(NULL, &ops, 0u) == -EINVAL);
  assert(bcm2711_hdmi_scheduler_initialize(&scheduler, &ops, 0u) == 0);
  assert(bcm2711_hdmi_scheduler_start(&scheduler, false, false) == 0);
  assert(g_scheduler.active && scheduler.enabled &&
         g_scheduler.scheduler == UINT32_C(0x8023) &&
         g_scheduler.vid_ctl == UINT32_C(0xf8800000) &&
         g_scheduler.vid_writes == 2u);
  assert(bcm2711_hdmi_scheduler_start(&scheduler, false, false) == -EBUSY);
  assert(bcm2711_hdmi_scheduler_stop(&scheduler) == 0);
  assert(!g_scheduler.active && !scheduler.enabled &&
         g_scheduler.scheduler == 0u &&
         g_scheduler.vid_ctl == UINT32_C(0x10) &&
         g_scheduler.scheduler_writes == 3u && g_scheduler.vid_writes == 3u);
  assert(bcm2711_hdmi_scheduler_uninitialize(&scheduler) == 0);
}

static void scheduler_port_and_polarity(void)
{
  struct bcm2711_hdmi_scheduler_s scheduler;
  struct bcm2711_hdmi_timing_ops_s ops;

  memset(&g_scheduler, 0, sizeof(g_scheduler));
  g_scheduler.scheduler = UINT32_C(0x40);
  g_scheduler.vid_ctl = UINT32_C(0x12345678);
  ops = (struct bcm2711_hdmi_timing_ops_s)
    { scheduler_read_mock, scheduler_write_mock, scheduler_barrier_mock,
      (void *)(uintptr_t)1u };
  memset(&scheduler, 0, sizeof(scheduler));
  assert(bcm2711_hdmi_scheduler_initialize(&scheduler, &ops, 1u) == 0);
  assert(bcm2711_hdmi_scheduler_start(&scheduler, true, true) == 0);
  assert(g_scheduler.scheduler == UINT32_C(0x8063) &&
         g_scheduler.vid_ctl == UINT32_C(0xe0800000));
  assert(bcm2711_hdmi_scheduler_stop(&scheduler) == 0);
  assert(g_scheduler.scheduler == UINT32_C(0x40) &&
         g_scheduler.vid_ctl == UINT32_C(0x12345678));
  assert(bcm2711_hdmi_scheduler_uninitialize(&scheduler) == 0);
}

static void scheduler_rejection(void)
{
  struct bcm2711_hdmi_scheduler_s scheduler;
  struct bcm2711_hdmi_timing_ops_s ops =
  {
    scheduler_read_mock, scheduler_write_mock, scheduler_barrier_mock,
    (void *)0
  };
  unsigned int writes;

  assert(bcm2711_hdmi_scheduler_start(NULL, false, false) == -ENODEV);
  assert(bcm2711_hdmi_scheduler_stop(NULL) == -ENODEV);
  assert(bcm2711_hdmi_scheduler_initialize(&scheduler, &ops, 2u) == -EINVAL);

  memset(&g_scheduler, 0, sizeof(g_scheduler));
  g_scheduler.scheduler = BCM2711_HDMI_SCHEDULER_MODE_HDMI;
  memset(&scheduler, 0, sizeof(scheduler));
  assert(bcm2711_hdmi_scheduler_initialize(&scheduler, &ops, 0u) == 0);
  writes = g_scheduler.writes;
  assert(bcm2711_hdmi_scheduler_start(&scheduler, false, false) == -EBUSY);
  assert(g_scheduler.writes == writes && !scheduler.fault);
  g_scheduler.scheduler = BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE;
  assert(bcm2711_hdmi_scheduler_start(&scheduler, false, false) == -EBUSY);
  assert(g_scheduler.writes == writes && !scheduler.fault);
  g_scheduler.scheduler = 0u;
  g_interrupt = true;
  assert(bcm2711_hdmi_scheduler_start(&scheduler, false, false) == -EPERM);
  assert(g_scheduler.writes == writes && !scheduler.fault);
  g_interrupt = false;
  assert(bcm2711_hdmi_scheduler_stop(&scheduler) == -EINVAL);
  assert(bcm2711_hdmi_scheduler_uninitialize(&scheduler) == 0);
}

static void scheduler_failure(void)
{
  struct bcm2711_hdmi_scheduler_s scheduler;
  struct bcm2711_hdmi_timing_ops_s ops =
  {
    scheduler_read_mock, scheduler_write_mock, scheduler_barrier_mock,
    (void *)0
  };
  unsigned int scheduler_writes;

  memset(&g_scheduler, 0, sizeof(g_scheduler));
  memset(&scheduler, 0, sizeof(scheduler));
  assert(bcm2711_hdmi_scheduler_initialize(&scheduler, &ops, 0u) == 0);
  g_scheduler.fail_active = true;
  assert(bcm2711_hdmi_scheduler_start(&scheduler, false, false) ==
         -ETIMEDOUT);
  assert(scheduler.fault && !scheduler.enabled);
  g_scheduler.fail_active = false;
  assert(bcm2711_hdmi_scheduler_recover_close(&scheduler) == 0);
  assert(g_scheduler.scheduler == 0u && g_scheduler.vid_ctl == 0u);
  assert(bcm2711_hdmi_scheduler_uninitialize(&scheduler) == 0);

  memset(&g_scheduler, 0, sizeof(g_scheduler));
  g_scheduler.vid_ctl = UINT32_C(0x11);
  memset(&scheduler, 0, sizeof(scheduler));
  assert(bcm2711_hdmi_scheduler_initialize(&scheduler, &ops, 0u) == 0);
  g_scheduler.fail_write_at = 1u;
  assert(bcm2711_hdmi_scheduler_start(&scheduler, false, false) == -EIO);
  assert(scheduler.fault && scheduler.snapshot_valid &&
         scheduler.vid_ctl_owned && !scheduler.mode_owned);
  g_scheduler.fail_write_at = 0u;
  scheduler_writes = g_scheduler.scheduler_writes;
  assert(bcm2711_hdmi_scheduler_recover_close(&scheduler) == 0);
  assert(g_scheduler.scheduler_writes == scheduler_writes &&
         g_scheduler.vid_ctl == UINT32_C(0x11));
  assert(bcm2711_hdmi_scheduler_uninitialize(&scheduler) == 0);

  memset(&g_scheduler, 0, sizeof(g_scheduler));
  g_scheduler.vid_ctl = UINT32_C(0x22);
  memset(&scheduler, 0, sizeof(scheduler));
  assert(bcm2711_hdmi_scheduler_initialize(&scheduler, &ops, 0u) == 0);
  g_scheduler.fail_write_at = 3u;
  assert(bcm2711_hdmi_scheduler_start(&scheduler, false, false) == -EIO);
  assert(scheduler.fault && scheduler.mode_owned);
  g_scheduler.fail_write_at = 0u;
  assert(bcm2711_hdmi_scheduler_recover_close(&scheduler) == 0);
  assert(g_scheduler.scheduler == 0u && g_scheduler.vid_ctl == UINT32_C(0x22));
  assert(bcm2711_hdmi_scheduler_uninitialize(&scheduler) == 0);

  memset(&g_scheduler, 0, sizeof(g_scheduler));
  g_scheduler.vid_ctl = UINT32_C(0x33);
  memset(&scheduler, 0, sizeof(scheduler));
  assert(bcm2711_hdmi_scheduler_initialize(&scheduler, &ops, 0u) == 0);
  g_scheduler.fail_read_at = 2u;
  assert(bcm2711_hdmi_scheduler_start(&scheduler, false, false) == -EIO);
  assert(scheduler.fault && !scheduler.snapshot_valid);
  g_scheduler.fail_read_at = 0u;
  scheduler_writes = g_scheduler.writes;
  scheduler.vid_ctl_owned = true;
  scheduler.mode_owned = true;
  assert(bcm2711_hdmi_scheduler_recover_close(&scheduler) == 0);
  assert(g_scheduler.writes == scheduler_writes &&
         g_scheduler.vid_ctl == UINT32_C(0x33) &&
         !scheduler.vid_ctl_owned && !scheduler.mode_owned);
  assert(bcm2711_hdmi_scheduler_uninitialize(&scheduler) == 0);

  memset(&g_scheduler, 0, sizeof(g_scheduler));
  memset(&scheduler, 0, sizeof(scheduler));
  assert(bcm2711_hdmi_scheduler_initialize(&scheduler, &ops, 0u) == 0);
  assert(bcm2711_hdmi_scheduler_start(&scheduler, false, false) == 0);
  g_scheduler.fail_write_at = g_scheduler.writes + 1u;
  assert(bcm2711_hdmi_scheduler_stop(&scheduler) == -EIO);
  assert(scheduler.fault && scheduler.enabled && scheduler.snapshot_valid);
  g_scheduler.fail_write_at = 0u;
  assert(bcm2711_hdmi_scheduler_recover_close(&scheduler) == 0);
  assert(!scheduler.enabled && !scheduler.fault &&
         g_scheduler.scheduler == 0u && g_scheduler.vid_ctl == 0u);
  assert(bcm2711_hdmi_scheduler_uninitialize(&scheduler) == 0);
}

int main(void)
{
  standard_640x480();
  polarity_double_and_interlace();
  interlaced_odd_back_porch();
  field_limits_and_rejection();
  timing_session_normal();
  timing_session_failure();
  scheduler_normal();
  scheduler_port_and_polarity();
  scheduler_rejection();
  scheduler_failure();
  puts("BCM2711 HDMI timing plan tests passed.");
  return 0;
}
