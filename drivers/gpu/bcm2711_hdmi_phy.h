/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_phy.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_HDMI_PHY_OSC_HZ UINT32_C(54000000)
#define BCM2711_HDMI_PHY_LANE_COUNT 4u

enum bcm2711_hdmi_phy_lane_e
{
  BCM2711_HDMI_PHY_LANE_0 = 0,
  BCM2711_HDMI_PHY_LANE_1 = 1,
  BCM2711_HDMI_PHY_LANE_2 = 2,
  BCM2711_HDMI_PHY_LANE_CK = 3
};

struct bcm2711_hdmi_phy_lane_plan_s
{
  uint8_t preemphasis;
  uint8_t main_driver;
  uint8_t res_sel;
  uint8_t term_res_sel;
};

struct bcm2711_hdmi_phy_plan_s
{
  uint32_t tmds_hz;
  uint64_t vco_hz;
  uint32_t rm_offset;
  uint8_t vco_div;
  uint8_t vco_sel;
  uint8_t word_sel;
  uint8_t cp_current;
  uint8_t vco_gain;
  struct bcm2711_hdmi_phy_lane_plan_s lane[BCM2711_HDMI_PHY_LANE_COUNT];
  uint8_t lane_map[BCM2711_HDMI_PHY_LANE_COUNT];
};

/* Derive the BCM2711 VC5 HDMI PHY PLL/RM/amplitude plan for one TMDS rate.
 * HDMI0 accepts up to 600 MHz and HDMI1 up to 340 MHz. No MMIO or clock
 * operation is performed. Rate bands and lane mapping follow Linux v6.6
 * vc5_hdmi_phy_init and the bcm2711_hdmi0/1 variants. */
int bcm2711_hdmi_phy_plan(unsigned int port, uint32_t tmds_hz,
                          struct bcm2711_hdmi_phy_plan_s *plan);
