/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_phy.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_phy.h"

struct phy_band_s
{
  uint32_t minimum;
  uint32_t maximum;
  struct bcm2711_hdmi_phy_lane_plan_s data;
  struct bcm2711_hdmi_phy_lane_plan_s clock;
};

static const struct phy_band_s g_bands[] =
{
  { 0, 50000000, { 0, 0x0a, 0x12, 0x0 }, { 0, 0x0a, 0x18, 0x0 } },
  { 50000001, 75000000, { 0, 0x09, 0x12, 0x0 }, { 0, 0x0c, 0x18, 0x3 } },
  { 75000001, 165000000, { 0, 0x09, 0x12, 0x0 }, { 0, 0x0c, 0x18, 0x3 } },
  { 165000001, 250000000, { 0, 0x0f, 0x12, 0x1 }, { 0, 0x0c, 0x18, 0x3 } },
  { 250000001, 340000000, { 2, 0x0d, 0x12, 0x1 }, { 0, 0x0c, 0x18, 0x0f } },
  { 340000001, 450000000, { 0, 0x1b, 0x12, 0x0f }, { 0, 0x0a, 0x12, 0x0f } },
  { 450000001, 600000000, { 0, 0x1c, 0x12, 0x0f }, { 0, 0x0b, 0x13, 0x0f } }
};

static const struct phy_band_s *phy_band(uint32_t rate)
{
  unsigned int index;

  for (index = 0; index < sizeof(g_bands) / sizeof(g_bands[0]); index++)
    {
      if (rate >= g_bands[index].minimum && rate <= g_bands[index].maximum)
        {
          return &g_bands[index];
        }
    }
  return &g_bands[sizeof(g_bands) / sizeof(g_bands[0]) - 1u];
}

static uint64_t phy_vco(uint64_t clock, uint8_t *divisor)
{
  uint64_t result = clock;
  uint32_t count = 0u;

  while (result < UINT64_C(3000000000))
    {
      count++;
      result = clock * count * 10u;
    }
  *divisor = (uint8_t)count;
  return result;
}

static uint8_t phy_vco_sel(uint64_t vco)
{
  return vco > UINT64_C(4500000000) ? 1u : 0u;
}

static uint32_t phy_rm_offset(uint64_t vco)
{
  return (uint32_t)(((uint64_t)vco * 2u * (UINT64_C(1) << 22)) /
                    BCM2711_HDMI_PHY_OSC_HZ / 4u);
}

static uint8_t phy_cp_current(uint64_t vco)
{
  return vco < UINT64_C(3700000000) ? 0x1c : 0x18;
}

static uint8_t phy_vco_gain(uint64_t vco)
{
  if (vco < UINT64_C(3350000000)) return 0x0f;
  if (vco < UINT64_C(3700000000)) return 0x0c;
  if (vco < UINT64_C(4050000000)) return 0x06;
  if (vco < UINT64_C(4800000000)) return 0x05;
  if (vco < UINT64_C(5200000000)) return 0x07;
  return 0x02;
}

int bcm2711_hdmi_phy_plan(unsigned int port, uint32_t tmds_hz,
                          struct bcm2711_hdmi_phy_plan_s *plan)
{
  static const uint8_t mapping[2][BCM2711_HDMI_PHY_LANE_COUNT] =
  {
    { BCM2711_HDMI_PHY_LANE_0, BCM2711_HDMI_PHY_LANE_1,
      BCM2711_HDMI_PHY_LANE_2, BCM2711_HDMI_PHY_LANE_CK },
    { BCM2711_HDMI_PHY_LANE_1, BCM2711_HDMI_PHY_LANE_0,
      BCM2711_HDMI_PHY_LANE_CK, BCM2711_HDMI_PHY_LANE_2 }
  };
  const struct phy_band_s *band;
  struct bcm2711_hdmi_phy_plan_s result;
  uint8_t divisor;
  uint64_t vco;
  uint8_t lane;

  if (port >= 2u || tmds_hz == 0u || plan == NULL ||
      (port == 1u && tmds_hz > UINT32_C(340000000)) ||
      (tmds_hz > UINT32_C(600000000)))
    {
      return -EINVAL;
    }
  vco = phy_vco(tmds_hz, &divisor);
  band = phy_band(tmds_hz);
  memset(&result, 0, sizeof(result));
  result.tmds_hz = tmds_hz;
  result.vco_hz = vco;
  result.vco_div = divisor;
  result.vco_sel = phy_vco_sel(vco);
  result.rm_offset = phy_rm_offset(vco);
  result.cp_current = phy_cp_current(vco);
  result.vco_gain = phy_vco_gain(vco);
  result.word_sel = tmds_hz >= UINT32_C(340000000) ? 3u : 0u;
  for (lane = 0; lane < BCM2711_HDMI_PHY_LANE_COUNT; lane++)
    {
      uint8_t physical = mapping[port][lane];

      result.lane[lane] = physical == BCM2711_HDMI_PHY_LANE_CK ?
                          band->clock : band->data;
      result.lane_map[lane] = physical;
    }
  *plan = result;
  return 0;
}
