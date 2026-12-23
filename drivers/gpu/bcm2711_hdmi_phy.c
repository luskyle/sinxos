/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_phy.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "sinxos/arch/irq.h"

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

#define PHY_RESET_PLL_RESETB       (UINT32_C(1) << 5)
#define PHY_RESET_PLLDIV_RESETB    (UINT32_C(1) << 4)
#define PHY_RESET_TX_ALL           0x0fu
#define PHY_POWERDOWN_RNDGEN       (UINT32_C(1) << 4)
#define PHY_POWERDOWN_RESET        (UINT32_C(1) << 10)

struct phy_register_spec_s
{
  unsigned int window;
  uint32_t offset;
};

static const struct phy_register_spec_s g_phy_register[BCM2711_HDMI_PHY_REG_COUNT] =
{
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x000u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x004u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x008u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x00cu },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x010u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x014u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x01cu },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x020u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x028u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x034u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x044u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x04cu },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x050u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x054u },
  { BCM2711_HDMI_PHY_WINDOW_PHY, 0x05cu },
  { BCM2711_HDMI_PHY_WINDOW_RM,  0x000u },
  { BCM2711_HDMI_PHY_WINDOW_RM,  0x018u },
  { BCM2711_HDMI_PHY_WINDOW_RM,  0x01cu }
};

static bool phy_session_linked(const struct bcm2711_hdmi_phy_session_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->ops.read32 != NULL && session->ops.write32 != NULL &&
         session->ops.barrier != NULL && session->port < 2u;
}

static int phy_register_read(struct bcm2711_hdmi_phy_session_s *session,
                             unsigned int index, uint32_t *value)
{
  const struct phy_register_spec_s *spec = &g_phy_register[index];
  int ret = session->ops.read32(session->ops.context, spec->window,
                                spec->offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0 && *value == UINT32_MAX)
    {
      ret = -EIO;
    }
  session->ops.barrier(session->ops.context);
  return ret;
}

static int phy_register_write_verify(
  struct bcm2711_hdmi_phy_session_s *session, unsigned int index,
  uint32_t value)
{
  const struct phy_register_spec_s *spec = &g_phy_register[index];
  uint32_t actual;
  int ret = session->ops.write32(session->ops.context, spec->window,
                                 spec->offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  session->ops.barrier(session->ops.context);
  if (ret == 0)
    {
      ret = phy_register_read(session, index, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int phy_session_fault(struct bcm2711_hdmi_phy_session_s *session,
                             int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

static int phy_register_write(struct bcm2711_hdmi_phy_session_s *session,
                              unsigned int index, uint32_t value)
{
  int ret = phy_register_write_verify(session, index, value);
  return ret < 0 ? phy_session_fault(session, ret) : 0;
}

static int phy_restore_snapshot(struct bcm2711_hdmi_phy_session_s *session)
{
  unsigned int index;
  int ret;

  ret = phy_register_write_verify(session, BCM2711_HDMI_PHY_REG_RESET,
                                  PHY_RESET_TX_ALL);
  if (ret == 0)
    {
      ret = phy_register_write_verify(session,
                                      BCM2711_HDMI_PHY_REG_POWERDOWN,
                                      PHY_POWERDOWN_RESET);
    }
  if (ret < 0)
    {
      return ret;
    }
  for (index = 1u; index < BCM2711_HDMI_PHY_REG_COUNT; index++)
    {
      ret = phy_register_write_verify(session, index,
                                      session->saved[index]);
      if (ret < 0)
        {
          return ret;
        }
    }
  return phy_register_write_verify(session, BCM2711_HDMI_PHY_REG_RESET,
                                   session->saved[BCM2711_HDMI_PHY_REG_RESET]);
}

int bcm2711_hdmi_phy_session_initialize(
  struct bcm2711_hdmi_phy_session_s *session,
  const struct bcm2711_hdmi_phy_ops_s *ops, unsigned int port)
{
  if (session == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || ops->barrier == NULL || port >= 2u ||
      session->identity != NULL)
    {
      return -EINVAL;
    }
  memset(session, 0, sizeof(*session));
  session->ops = *ops;
  session->port = port;
  session->identity = session;
  session->ready = true;
  return 0;
}

int bcm2711_hdmi_phy_session_apply(
  struct bcm2711_hdmi_phy_session_s *session, uint32_t tmds_hz)
{
  struct bcm2711_hdmi_phy_plan_s plan;
  uint32_t saved;
  uint32_t value;
  unsigned int index;
  int ret;
  unsigned int lane;

  if (!phy_session_linked(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->applied)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  ret = bcm2711_hdmi_phy_plan(session->port, tmds_hz, &plan);
  if (ret < 0)
    {
      return ret;
    }
  session->snapshot_valid = false;
  for (index = 0; index < BCM2711_HDMI_PHY_REG_COUNT; index++)
    {
      ret = phy_register_read(session, index, &session->saved[index]);
      if (ret < 0)
        {
          return phy_session_fault(session, ret);
        }
    }
  session->snapshot_valid = true;

  ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_RESET,
                           PHY_RESET_TX_ALL);
  if (ret == 0)
    {
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_POWERDOWN,
                               PHY_POWERDOWN_RESET);
    }
  if (ret == 0)
    {
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_POWERDOWN,
                               PHY_POWERDOWN_RNDGEN);
    }
  if (ret == 0)
    {
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_RESET, 0u);
    }
  if (ret == 0)
    {
      saved = session->saved[BCM2711_HDMI_PHY_REG_RM_CONTROL];
      ret = phy_register_write(session,
                               BCM2711_HDMI_PHY_REG_RM_CONTROL,
                               saved | (UINT32_C(1) << 19) |
                               (UINT32_C(1) << 17) | (UINT32_C(1) << 4));
    }
  if (ret == 0)
    {
      saved = session->saved[BCM2711_HDMI_PHY_REG_CAL_1] &
              ~UINT32_C(0x0fffffff);
      ret = phy_register_write(session,
                               BCM2711_HDMI_PHY_REG_CAL_1, saved);
    }
  if (ret == 0)
    {
      saved = session->saved[BCM2711_HDMI_PHY_REG_CAL_2] &
              ~UINT32_C(0x0fffffff);
      ret = phy_register_write(session,
                               BCM2711_HDMI_PHY_REG_CAL_2, saved);
    }
  if (ret == 0)
    {
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_RM_OFFSET,
                               (UINT32_C(1) << 31) |
                               (plan.rm_offset & UINT32_C(0x7fffffff)));
    }
  if (ret == 0)
    {
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_CLK_DIV,
                               (uint32_t)plan.vco_div << 8);
    }
  if (ret == 0)
    {
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_CAL_4,
                               UINT32_C(0xe147) |
                               (UINT32_C(0xe14) << 16));
    }
  if (ret == 0)
    {
      value = (UINT32_C(1) << 5) | (UINT32_C(1) << 6) |
              (UINT32_C(1) << 13) | ((uint32_t)plan.vco_sel << 9);
      ret = phy_register_write(session,
                               BCM2711_HDMI_PHY_REG_PLL_CTL_0, value);
    }
  if (ret == 0)
    {
      saved = session->saved[BCM2711_HDMI_PHY_REG_PLL_CTL_1];
      value = saved | (UINT32_C(1) << 13) | (UINT32_C(3) << 11) |
              (UINT32_C(1) << 14) | (UINT32_C(0x8a) << 16);
      ret = phy_register_write(session,
                               BCM2711_HDMI_PHY_REG_PLL_CTL_1, value);
    }
  if (ret == 0)
    {
      saved = session->saved[BCM2711_HDMI_PHY_REG_RM_FORMAT];
      ret = phy_register_write(session,
                               BCM2711_HDMI_PHY_REG_RM_FORMAT,
                               saved | (UINT32_C(2) << 24));
    }
  if (ret == 0)
    {
      saved = session->saved[BCM2711_HDMI_PHY_REG_PLL_CFG];
      ret = phy_register_write(session,
                               BCM2711_HDMI_PHY_REG_PLL_CFG,
                               saved | UINT32_C(1));
    }
  if (ret == 0)
    {
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_WORD_SEL,
                               plan.word_sel);
    }
  if (ret == 0)
    {
      value = plan.cp_current | (UINT32_C(1) << 8) |
              (UINT32_C(1) << 10) | (UINT32_C(3) << 6) |
              (UINT32_C(4) << 17) | (UINT32_C(6) << 12);
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_CTL_3,
                               value);
    }
  if (ret == 0)
    {
      value = ((uint32_t)plan.lane[0].preemphasis << 13) |
              ((uint32_t)plan.lane[0].main_driver << 8) |
              ((uint32_t)plan.lane[1].preemphasis << 21) |
              ((uint32_t)plan.lane[1].main_driver << 16) |
              ((uint32_t)plan.lane[2].preemphasis << 29) |
              ((uint32_t)plan.lane[2].main_driver << 24) |
              ((uint32_t)plan.lane[3].preemphasis << 5) |
              ((uint32_t)plan.lane[3].main_driver << 0);
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_CTL_0,
                               value);
    }
  if (ret == 0)
    {
      saved = session->saved[BCM2711_HDMI_PHY_REG_CTL_1];
      value = saved | ((uint32_t)plan.lane[0].res_sel << 5) |
              ((uint32_t)plan.lane[1].res_sel << 10) |
              ((uint32_t)plan.lane[2].res_sel << 15) |
              ((uint32_t)plan.lane[3].res_sel << 0);
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_CTL_1,
                               value);
    }
  if (ret == 0)
    {
      value = ((uint32_t)plan.lane[0].term_res_sel << 4) |
              ((uint32_t)plan.lane[1].term_res_sel << 8) |
              ((uint32_t)plan.lane[2].term_res_sel << 12) |
              ((uint32_t)plan.lane[3].term_res_sel << 0) |
              ((uint32_t)plan.vco_gain << 16);
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_CTL_2,
                               value);
    }
  if (ret == 0)
    {
      value = 0u;
      for (lane = 0; lane < BCM2711_HDMI_PHY_LANE_COUNT; lane++)
        {
          value |= (uint32_t)plan.lane_map[lane] << (lane * 4u);
        }
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_CHANNEL_SWAP,
                               value);
    }
  if (ret == 0)
    {
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_RESET,
                               ~(PHY_RESET_PLL_RESETB |
                                 PHY_RESET_PLLDIV_RESETB));
    }
  if (ret == 0)
    {
      ret = phy_register_write(session, BCM2711_HDMI_PHY_REG_RESET,
                               PHY_RESET_PLL_RESETB |
                               PHY_RESET_PLLDIV_RESETB);
    }
  if (ret < 0)
    {
      return ret;
    }
  session->applied = true;
  session->last_error = 0;
  return 0;
}

int bcm2711_hdmi_phy_session_stop(
  struct bcm2711_hdmi_phy_session_s *session)
{
  int ret;

  if (!phy_session_linked(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->applied)
    {
      return -EINVAL;
    }
  ret = phy_restore_snapshot(session);
  if (ret < 0)
    {
      return phy_session_fault(session, ret);
    }
  session->applied = false;
  session->last_error = 0;
  return 0;
}

int bcm2711_hdmi_phy_session_recover_close(
  struct bcm2711_hdmi_phy_session_s *session)
{
  int ret;

  if (!phy_session_linked(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session->fault)
    {
      return session->applied ? -EBUSY : 0;
    }
  if (!session->snapshot_valid)
    {
      session->applied = false;
      session->fault = false;
      session->last_error = 0;
      return 0;
    }
  ret = phy_restore_snapshot(session);
  if (ret < 0)
    {
      return phy_session_fault(session, ret);
    }
  session->applied = false;
  session->fault = false;
  session->last_error = 0;
  return 0;
}

int bcm2711_hdmi_phy_session_uninitialize(
  struct bcm2711_hdmi_phy_session_s *session)
{
  if (!phy_session_linked(session))
    {
      return -ENODEV;
    }
  if (session->fault || session->applied)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
