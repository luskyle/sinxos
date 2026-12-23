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

enum bcm2711_hdmi_phy_window_e
{
  BCM2711_HDMI_PHY_WINDOW_PHY = 0,
  BCM2711_HDMI_PHY_WINDOW_RM
};

enum bcm2711_hdmi_phy_register_e
{
  BCM2711_HDMI_PHY_REG_RESET = 0,
  BCM2711_HDMI_PHY_REG_POWERDOWN,
  BCM2711_HDMI_PHY_REG_CTL_0,
  BCM2711_HDMI_PHY_REG_CTL_1,
  BCM2711_HDMI_PHY_REG_CTL_2,
  BCM2711_HDMI_PHY_REG_CTL_3,
  BCM2711_HDMI_PHY_REG_PLL_CTL_0,
  BCM2711_HDMI_PHY_REG_PLL_CTL_1,
  BCM2711_HDMI_PHY_REG_CLK_DIV,
  BCM2711_HDMI_PHY_REG_PLL_CFG,
  BCM2711_HDMI_PHY_REG_WORD_SEL,
  BCM2711_HDMI_PHY_REG_CHANNEL_SWAP,
  BCM2711_HDMI_PHY_REG_CAL_1,
  BCM2711_HDMI_PHY_REG_CAL_2,
  BCM2711_HDMI_PHY_REG_CAL_4,
  BCM2711_HDMI_PHY_REG_RM_CONTROL,
  BCM2711_HDMI_PHY_REG_RM_OFFSET,
  BCM2711_HDMI_PHY_REG_RM_FORMAT,
  BCM2711_HDMI_PHY_REG_COUNT
};

struct bcm2711_hdmi_phy_ops_s
{
  int (*read32)(void *context, unsigned int window, uint32_t offset,
                uint32_t *value);
  int (*write32)(void *context, unsigned int window, uint32_t offset,
                 uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_hdmi_phy_session_s
{
  struct bcm2711_hdmi_phy_session_s *identity;
  struct bcm2711_hdmi_phy_ops_s ops;
  uint32_t saved[BCM2711_HDMI_PHY_REG_COUNT];
  unsigned int port;
  int last_error;
  bool ready;
  bool snapshot_valid;
  bool applied;
  bool fault;
};

/* No MMIO is performed during initialization. */
int bcm2711_hdmi_phy_session_initialize(
  struct bcm2711_hdmi_phy_session_s *session,
  const struct bcm2711_hdmi_phy_ops_s *ops, unsigned int port);

/* Snapshot the complete VC5 PHY/RM register set, program the upstream
 * vc5_hdmi_phy_init sequence for the requested TMDS rate and verify every
 * persistent write by readback. Failure retains FAULT for recovery_close. */
int bcm2711_hdmi_phy_session_apply(
  struct bcm2711_hdmi_phy_session_s *session, uint32_t tmds_hz);

/* Quarantine TX/PLL, restore the exact snapshot and verify every write. */
int bcm2711_hdmi_phy_session_stop(
  struct bcm2711_hdmi_phy_session_s *session);
int bcm2711_hdmi_phy_session_recover_close(
  struct bcm2711_hdmi_phy_session_s *session);
int bcm2711_hdmi_phy_session_uninitialize(
  struct bcm2711_hdmi_phy_session_s *session);
