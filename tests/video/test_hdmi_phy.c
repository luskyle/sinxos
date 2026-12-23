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

int main(void)
{
  rate_edges();
  lane_mapping();
  exact_selections();
  puts("BCM2711 HDMI PHY plan tests passed.");
  return 0;
}
