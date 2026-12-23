/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_phy.h"

static void rate_edges(void)
{
  static const uint32_t rates[] =
  {
    25000000u, 50000000u, 50000001u, 75000000u,
    75000001u, 165000000u, 165000001u, 250000000u,
    250000001u, 340000000u, 340000001u, 450000000u,
    450000001u, 600000000u
  };
  struct bcm2711_hdmi_phy_plan_s plan;
  size_t index;

  for (index = 0; index < sizeof(rates) / sizeof(rates[0]); index++)
    {
      assert(bcm2711_hdmi_phy_plan(0u, rates[index], &plan) == 0);
      assert(plan.tmds_hz == rates[index]);
      assert(plan.vco_hz >= UINT64_C(3000000000));
      assert(plan.vco_div >= 1u && plan.vco_div <= 16u);
      assert(plan.lane[BCM2711_HDMI_PHY_LANE_0].res_sel == 0x12u ||
             plan.lane[BCM2711_HDMI_PHY_LANE_CK].res_sel == 0x12u);
    }
}

static void lane_mapping(void)
{
  struct bcm2711_hdmi_phy_plan_s plan;
  struct bcm2711_hdmi_phy_plan_s before;

  memset(&before, 0x5a, sizeof(before));
  plan = before;
  assert(bcm2711_hdmi_phy_plan(2u, 25000000u, &plan) == -EINVAL);
  assert(bcm2711_hdmi_phy_plan(0u, 0u, &plan) == -EINVAL);
  assert(bcm2711_hdmi_phy_plan(0u, 25000000u, NULL) == -EINVAL);
  assert(memcmp(&before, &plan, sizeof(plan)) == 0);
  assert(bcm2711_hdmi_phy_plan(1u, 340000001u, &plan) == -EINVAL);
  assert(memcmp(&before, &plan, sizeof(plan)) == 0);

  assert(bcm2711_hdmi_phy_plan(0u, 50000000u, &plan) == 0);
  assert(plan.lane[BCM2711_HDMI_PHY_LANE_0].main_driver == 0x0au &&
         plan.lane[BCM2711_HDMI_PHY_LANE_CK].res_sel == 0x18u);
  assert(plan.lane_map[0] == BCM2711_HDMI_PHY_LANE_0 &&
         plan.lane_map[3] == BCM2711_HDMI_PHY_LANE_CK);
  assert(bcm2711_hdmi_phy_plan(1u, 50000000u, &plan) == 0);
  assert(plan.lane_map[0] == BCM2711_HDMI_PHY_LANE_1 &&
         plan.lane_map[1] == BCM2711_HDMI_PHY_LANE_0 &&
         plan.lane_map[2] == BCM2711_HDMI_PHY_LANE_CK &&
         plan.lane_map[3] == BCM2711_HDMI_PHY_LANE_2);
}

static void exact_selections(void)
{
  struct bcm2711_hdmi_phy_plan_s plan;

  assert(bcm2711_hdmi_phy_plan(0u, 340000000u, &plan) == 0);
  assert(plan.word_sel == 3u && plan.vco_div == 1u && plan.vco_sel == 0u);
  assert(bcm2711_hdmi_phy_plan(0u, 340000001u, &plan) == 0);
  assert(plan.word_sel == 3u && plan.lane[0].main_driver == 0x1bu);
  assert(bcm2711_hdmi_phy_plan(0u, 369999999u, &plan) == 0 &&
         plan.cp_current == 0x1c);
  assert(bcm2711_hdmi_phy_plan(0u, 370000000u, &plan) == 0 &&
         plan.cp_current == 0x18);
  assert(bcm2711_hdmi_phy_plan(0u, 600000000u, &plan) == 0);
  assert(plan.lane[0].main_driver == 0x1cu && plan.vco_sel == 1u);
  assert(bcm2711_hdmi_phy_plan(0u, 600000001u, &plan) == -EINVAL);
}


static bool g_interrupt;
static uint32_t g_phy_regs[BCM2711_HDMI_PHY_REG_COUNT];
static unsigned int g_reads;
static unsigned int g_writes;
static bool g_fail_read;
static bool g_fail_write;
static bool g_fail_after_write;
static bool g_corrupt_read;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static const struct bcm2711_hdmi_phy_ops_s g_session_ops;

static int session_read32(void *context, unsigned int window,
                          uint32_t offset, uint32_t *value)
{
  unsigned int index;

  (void)context;
  g_reads++;
  if (g_fail_read)
    {
      return -EIO;
    }
  for (index = 0; index < BCM2711_HDMI_PHY_REG_COUNT; index++)
    {
      unsigned int expected_window;
      uint32_t expected_offset;

      expected_window = index < 15u ?
                        BCM2711_HDMI_PHY_WINDOW_PHY :
                        BCM2711_HDMI_PHY_WINDOW_RM;
      expected_offset = index < 15u ?
                        (index == 0u ? 0x000u : index == 1u ? 0x004u :
                         index == 2u ? 0x008u : index == 3u ? 0x00cu :
                         index == 4u ? 0x010u : index == 5u ? 0x014u :
                         index == 6u ? 0x01cu : index == 7u ? 0x020u :
                         index == 8u ? 0x028u : index == 9u ? 0x034u :
                         index == 10u ? 0x044u : index == 11u ? 0x04cu :
                         index == 12u ? 0x050u : index == 13u ? 0x054u :
                         0x05cu) :
                        (index == 15u ? 0x000u : index == 16u ? 0x018u :
                         0x01cu);
      if (window == expected_window && offset == expected_offset)
        {
          break;
        }
    }
  assert(index < BCM2711_HDMI_PHY_REG_COUNT);
  *value = g_phy_regs[index];
  if (g_corrupt_read)
    {
      *value ^= 1u;
    }
  return 0;
}

static int session_write32(void *context, unsigned int window,
                           uint32_t offset, uint32_t value)
{
  unsigned int index;

  (void)context;
  g_writes++;
  if (g_fail_write)
    {
      return -EIO;
    }
  for (index = 0; index < BCM2711_HDMI_PHY_REG_COUNT; index++)
    {
      unsigned int expected_window = index < 15u ?
        BCM2711_HDMI_PHY_WINDOW_PHY : BCM2711_HDMI_PHY_WINDOW_RM;
      uint32_t expected_offset = index < 15u ?
        (index == 0u ? 0x000u : index == 1u ? 0x004u :
         index == 2u ? 0x008u : index == 3u ? 0x00cu :
         index == 4u ? 0x010u : index == 5u ? 0x014u :
         index == 6u ? 0x01cu : index == 7u ? 0x020u :
         index == 8u ? 0x028u : index == 9u ? 0x034u :
         index == 10u ? 0x044u : index == 11u ? 0x04cu :
         index == 12u ? 0x050u : index == 13u ? 0x054u :
         0x05cu) :
        (index == 15u ? 0x000u : index == 16u ? 0x018u : 0x01cu);
      if (window == expected_window && offset == expected_offset)
        {
          break;
        }
    }
  assert(index < BCM2711_HDMI_PHY_REG_COUNT);
  g_phy_regs[index] = value;
  if (g_fail_after_write)
    {
      g_fail_after_write = false;
      return -EIO;
    }
  return 0;
}

static void session_barrier(void *context)
{
  (void)context;
}

static const struct bcm2711_hdmi_phy_ops_s g_session_ops =
{
  session_read32, session_write32, session_barrier, NULL
};

static void session_reset(void)
{
  unsigned int index;

  memset(g_phy_regs, 0, sizeof(g_phy_regs));
  for (index = 0; index < BCM2711_HDMI_PHY_REG_COUNT; index++)
    {
      g_phy_regs[index] = 0x1000u + index;
    }
  g_reads = 0u;
  g_writes = 0u;
  g_fail_read = false;
  g_fail_write = false;
  g_fail_after_write = false;
  g_fail_after_write = false;
  g_corrupt_read = false;
  g_interrupt = false;
}

static void session_normal(void)
{
  struct bcm2711_hdmi_phy_session_s session;

  session_reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_phy_session_initialize(NULL, &g_session_ops, 0u) ==
         -EINVAL);
  assert(bcm2711_hdmi_phy_session_initialize(&session, &g_session_ops, 0u) ==
         0);
  assert(bcm2711_hdmi_phy_session_apply(&session, 25000000u) == 0);
  assert(g_phy_regs[BCM2711_HDMI_PHY_REG_RESET] ==
         ((UINT32_C(1) << 5) | (UINT32_C(1) << 4)));
  assert(g_phy_regs[BCM2711_HDMI_PHY_REG_WORD_SEL] == 0u);
  assert(g_phy_regs[BCM2711_HDMI_PHY_REG_CHANNEL_SWAP] ==
         UINT32_C(0x3210));
  assert(bcm2711_hdmi_phy_session_stop(&session) == 0);
  assert(g_phy_regs[BCM2711_HDMI_PHY_REG_RESET] == 0x1000u);
  assert(g_phy_regs[BCM2711_HDMI_PHY_REG_POWERDOWN] == 0x1001u);
  assert(g_phy_regs[BCM2711_HDMI_PHY_REG_CTL_0] == 0x1002u);
  assert(g_phy_regs[BCM2711_HDMI_PHY_REG_RM_CONTROL] == 0x100fu);
  assert(bcm2711_hdmi_phy_session_uninitialize(&session) == 0);
  assert(g_reads >= BCM2711_HDMI_PHY_REG_COUNT);
  assert(g_writes > 0u);

  session_reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_phy_session_initialize(&session, &g_session_ops, 0u) ==
         0);
  g_interrupt = true;
  assert(bcm2711_hdmi_phy_session_apply(&session, 25000000u) == -EPERM);
  assert(bcm2711_hdmi_phy_session_stop(&session) == -EPERM);
  assert(bcm2711_hdmi_phy_session_recover_close(&session) == -EPERM);
  g_interrupt = false;
  assert(bcm2711_hdmi_phy_session_uninitialize(&session) == 0);
}

static void session_reset_sequence(void)
{
  struct bcm2711_hdmi_phy_session_s session;

  session_reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_phy_session_initialize(&session, &g_session_ops, 0u) ==
         0);
  g_fail_after_write = true;
  assert(bcm2711_hdmi_phy_session_apply(&session, 25000000u) == -EIO);
  assert(g_phy_regs[BCM2711_HDMI_PHY_REG_RESET] == 0x0fu);
  g_fail_after_write = false;
  assert(bcm2711_hdmi_phy_session_recover_close(&session) == 0);
  assert(bcm2711_hdmi_phy_session_uninitialize(&session) == 0);
}

static void session_failure(void)
{
  struct bcm2711_hdmi_phy_session_s session;

  session_reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_phy_session_initialize(&session, &g_session_ops, 0u) ==
         0);
  g_fail_read = true;
  assert(bcm2711_hdmi_phy_session_apply(&session, 25000000u) == -EIO);
  assert(session.fault && !session.snapshot_valid);
  g_fail_read = false;
  assert(bcm2711_hdmi_phy_session_recover_close(&session) == 0);
  assert(bcm2711_hdmi_phy_session_uninitialize(&session) == 0);

  session_reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_phy_session_initialize(&session, &g_session_ops, 0u) ==
         0);
  g_fail_write = true;
  assert(bcm2711_hdmi_phy_session_apply(&session, 25000000u) == -EIO);
  assert(session.fault && session.snapshot_valid);
  g_fail_write = false;
  assert(bcm2711_hdmi_phy_session_recover_close(&session) == 0);
  assert(bcm2711_hdmi_phy_session_uninitialize(&session) == 0);

  session_reset();
  memset(&session, 0, sizeof(session));
  assert(bcm2711_hdmi_phy_session_initialize(&session, &g_session_ops, 0u) ==
         0);
  g_corrupt_read = true;
  assert(bcm2711_hdmi_phy_session_apply(&session, 25000000u) == -EUCLEAN);
  assert(session.fault);
  g_corrupt_read = false;
  assert(bcm2711_hdmi_phy_session_recover_close(&session) == 0);
  assert(bcm2711_hdmi_phy_session_uninitialize(&session) == 0);
}

int main(void)
{
  rate_edges();
  lane_mapping();
  exact_selections();
  session_normal();
  session_reset_sequence();
  session_failure();
  puts("BCM2711 HDMI PHY plan tests passed.");
  return 0;
}
