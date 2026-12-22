/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/clock/bcm2711_cprman.h"

#define OSC_HZ 54000000u
#define PLLD_CTRL (0x1140u / 4u)
#define PLLD_FRAC (0x1240u / 4u)
#define CM_PLLD (0x10cu / 4u)
#define DSI0_DIV (0x1340u / 4u)
#define DSI1_DIV (0x1640u / 4u)
#define PLLD_PER_DIV (0x1540u / 4u)
#define DSI0E_CTL (0x058u / 4u)
#define DSI0E_DIV (0x05cu / 4u)
#define DSI0P_CTL (0x060u / 4u)
#define DSI0P_DIV (0x064u / 4u)
#define DSI1E_CTL (0x158u / 4u)
#define DSI1E_DIV (0x15cu / 4u)
#define DSI1P_CTL (0x160u / 4u)
#define DSI1P_DIV (0x164u / 4u)
#define PLLD_PARENT_HZ 1080000000u
#define PRST_DISABLE (1u << 17)
#define CHANNEL_DISABLE (1u << 8)
#define CM_ENABLE (1u << 4)
#define CM_BUSY (1u << 7)
#define CM_GATE (1u << 6)

static uint32_t g_regs[BCM2711_CPRMAN_MIN_SIZE / sizeof(uint32_t)];
static unsigned int g_writes;
static unsigned int g_fail_write;
static bool g_saw_load;

static int mock_read(void *context, unsigned int offset, uint32_t *value)
{
  (void)context;
  assert((offset & 3u) == 0u && offset + 4u <= sizeof(g_regs));
  *value = g_regs[offset / 4u];
  return 0;
}

static int mock_write(void *context, unsigned int offset, uint32_t value)
{
  (void)context;
  assert((offset & 3u) == 0u && offset + 4u <= sizeof(g_regs));
  g_writes++;
  if (g_fail_write != 0u && g_writes == g_fail_write)
    {
      return -EIO;
    }
  g_regs[offset / 4u] = value & 0x00ffffffu;
  if (offset == DSI0E_CTL * 4u || offset == DSI0P_CTL * 4u ||
      offset == DSI1E_CTL * 4u || offset == DSI1P_CTL * 4u)
    {
      g_regs[offset / 4u] &= ~CM_BUSY;
      if ((value & CM_ENABLE) != 0u)
        {
          g_regs[offset / 4u] |= CM_BUSY;
        }
    }
  if (offset == CM_PLLD * 4u && (value & 1u) != 0u)
    {
      g_saw_load = true;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  (void)context;
}

static void mock_relax(void *context)
{
  (void)context;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 1u);
}

static void reset_model(struct bcm2711_cprman_s *cprman,
                        struct bcm2711_cprman_gate_ops_s *ops)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_writes = 0;
  g_fail_write = 0;
  g_saw_load = false;
  g_regs[PLLD_CTRL] = PRST_DISABLE | (1u << 12) | 20u;
  g_regs[PLLD_PER_DIV] = 2u;
  g_regs[DSI0_DIV] = CHANNEL_DISABLE;
  g_regs[DSI1_DIV] = CHANNEL_DISABLE;
  *ops = (struct bcm2711_cprman_gate_ops_s)
    {mock_read, mock_write, mock_barrier, mock_relax, NULL};
  memset(cprman, 0, sizeof(*cprman));
  assert(bcm2711_cprman_initialize(cprman, g_regs, sizeof(g_regs),
                                   OSC_HZ) == 0);
  assert(bcm2711_cprman_gate_ops(cprman, ops) == 0);
}

int main(void)
{
  struct bcm2711_cprman_s cprman;
  struct bcm2711_cprman_gate_ops_s ops;
  struct bcm2711_cprman_dsi_clock_s clock0 = { 0 };
  struct bcm2711_cprman_dsi_clock_s clock1 = { 0 };
  struct bcm2711_cprman_clock_group_config_s group_config = {30u, 1000000u};
  struct bcm2711_cprman_clock_group_s group = { 0 };
  uint32_t actual = 0;
  uint32_t phy_actual = 0;
  uint32_t escape_actual = 0;
  uint32_t pixel_actual = 0;

  reset_model(&cprman, &ops);
  assert(bcm2711_cprman_initialize_dsi_clock(
    NULL, &cprman, 0u) == -EINVAL);
  assert(bcm2711_cprman_initialize_dsi_clock(
    &clock0, NULL, 0u) == -EINVAL);
  assert(bcm2711_cprman_initialize_dsi_clock(
    &clock0, &cprman, 2u) == -EINVAL);
  assert(bcm2711_cprman_initialize_dsi_clock(
    &clock0, &cprman, 0u) == 0 && clock0.identity == &clock0 &&
    clock0.ready && !clock0.leased && g_writes == 0u);
  assert(bcm2711_cprman_initialize_dsi_clock(
    &clock0, &cprman, 0u) == -EBUSY);
  assert(bcm2711_cprman_initialize_dsi_clock(
    &clock1, &cprman, 1u) == 0);
  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock0, 0u, 1u, &actual) == -EINVAL);
  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock0, 100u, 50u, &actual) == -EINVAL);
  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock0, 300000000u, 500000000u, NULL) == -EINVAL);
  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock0, 500000000u, 500000000u, &actual) == -ERANGE &&
    cprman.reservation == NULL && g_writes == 0u);
  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock0, 300000000u, 500000000u, &actual) == 0 &&
    actual == 360000000u && cprman.reservation == &clock0 &&
    clock0.parent_hz == PLLD_PARENT_HZ && clock0.actual_hz == actual &&
    g_saw_load &&
    g_regs[DSI0_DIV] == 3u && g_regs[CM_PLLD] == 0u &&
    g_regs[PLLD_CTRL] == (PRST_DISABLE | (1u << 12) | 20u));
  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock0, 300000000u, 500000000u, &actual) == -EBUSY);
  assert(bcm2711_cprman_initialize_clock_group(
    &group, &cprman, &group_config, 1u) == -EINVAL);
  assert(bcm2711_cprman_acquire_fixed_clock(
    &cprman, BCM2711_CPRMAN_CLOCK_PWM, 1000000u, &actual) == -EBUSY);
  assert(bcm2711_cprman_release_dsi_clock(&clock0) == 0 &&
    !clock0.leased && !clock0.fault && cprman.reservation == NULL &&
    g_regs[DSI0_DIV] == CHANNEL_DISABLE && g_regs[CM_PLLD] == 0u);
  assert(bcm2711_cprman_release_dsi_clock(&clock0) == -EINVAL);

  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock1, PLLD_PARENT_HZ, PLLD_PARENT_HZ, &actual) == 0 &&
    actual == PLLD_PARENT_HZ && g_regs[DSI1_DIV] == 1u);
  assert(bcm2711_cprman_release_dsi_clock(&clock1) == 0 &&
    g_regs[DSI1_DIV] == CHANNEL_DISABLE);

  /* A write failure rolls back the divider and CM state. */
  g_writes = 0;
  g_fail_write = 2u;
  actual = 0x12345678u;
  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock0, 300000000u, 500000000u, &actual) == -EIO);
  g_fail_write = 0;
  assert(actual == 0x12345678u && !clock0.leased && !clock0.fault &&
    cprman.reservation == NULL &&
    g_regs[DSI0_DIV] == CHANNEL_DISABLE && g_regs[CM_PLLD] == 0u);

  /* Shared PLLD drift is detected before release can erase evidence. */
  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock0, 300000000u, 500000000u, &actual) == 0);
  g_regs[PLLD_CTRL] = PRST_DISABLE | (1u << 12) | 21u;
  assert(bcm2711_cprman_release_dsi_clock(&clock0) == -EUCLEAN &&
    clock0.leased && clock0.fault && cprman.reservation == &clock0 &&
    g_regs[DSI0_DIV] == 3u);
  g_regs[PLLD_CTRL] = PRST_DISABLE | (1u << 12) | 20u;
  assert(bcm2711_cprman_release_dsi_clock(&clock0) == 0 &&
    !clock0.leased && !clock0.fault &&
    g_regs[DSI0_DIV] == CHANNEL_DISABLE);

  /* Release write failure retains ownership for an explicit retry. */
  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock0, 300000000u, 500000000u, &actual) == 0);
  g_writes = 0;
  g_fail_write = 1u;
  assert(bcm2711_cprman_release_dsi_clock(&clock0) == -EIO &&
    clock0.fault && clock0.leased && cprman.reservation == &clock0);
  g_fail_write = 0;
  assert(bcm2711_cprman_release_dsi_clock(&clock0) == 0 &&
    cprman.reservation == NULL && g_regs[DSI0_DIV] == CHANNEL_DISABLE);

  /* Complete escape/pixel CM transaction restores all three clocks. */
  assert(bcm2711_cprman_acquire_dsi_clocks(
    &clock0, 300000000u, 500000000u, 90000000u, 100000000u,
    &phy_actual, &escape_actual, &pixel_actual) == 0 &&
    phy_actual == 360000000u && pixel_actual == 45000000u &&
    escape_actual >= 90000000u && escape_actual <= 100000000u &&
    (g_regs[DSI0E_CTL] & CM_ENABLE) != 0u &&
    (g_regs[DSI0P_CTL] & CM_ENABLE) != 0u &&
    (g_regs[DSI0E_CTL] & 0xfu) == 6u &&
    (g_regs[DSI0P_CTL] & 0xfu) == 8u);
  assert(bcm2711_cprman_release_dsi_clock(&clock0) == 0 &&
    cprman.reservation == NULL && g_regs[DSI0E_CTL] == 0u &&
    g_regs[DSI0E_DIV] == 0u && g_regs[DSI0P_CTL] == 0u &&
    g_regs[DSI0P_DIV] == 0u && g_regs[DSI0_DIV] == CHANNEL_DISABLE);

  /* An active CM clock prevents admission and rolls back the PHY channel. */
  g_regs[DSI0P_CTL] = CM_ENABLE | CM_GATE | 8u;
  assert(bcm2711_cprman_acquire_dsi_clocks(
    &clock0, 300000000u, 500000000u, 90000000u, 100000000u,
    &phy_actual, &escape_actual, &pixel_actual) == -EBUSY &&
    cprman.reservation == NULL && !clock0.leased && !clock0.fault &&
    g_regs[DSI0_DIV] == CHANNEL_DISABLE);
  g_regs[DSI0P_CTL] = 0u;

  /* Escape clocks are rejected before CM writes when outside the range. */
  assert(bcm2711_cprman_acquire_dsi_clocks(
    &clock0, 300000000u, 500000000u, 230000000u, 230000000u,
    &phy_actual, &escape_actual, &pixel_actual) == -ERANGE &&
    cprman.reservation == NULL && g_regs[DSI0_DIV] == CHANNEL_DISABLE &&
    g_regs[DSI0E_CTL] == 0u && g_regs[DSI0P_CTL] == 0u);

  /* Drift in either CM register retains the whole three-clock lease. */
  assert(bcm2711_cprman_acquire_dsi_clocks(
    &clock0, 300000000u, 500000000u, 90000000u, 100000000u,
    &phy_actual, &escape_actual, &pixel_actual) == 0);
  g_regs[DSI0P_CTL] ^= 1u << 20;
  assert(bcm2711_cprman_release_dsi_clock(&clock0) == -EUCLEAN &&
    clock0.cm_leased && clock0.fault && cprman.reservation == &clock0 &&
    g_regs[DSI0_DIV] == 3u);
  g_regs[DSI0P_CTL] ^= 1u << 20;
  assert(bcm2711_cprman_release_dsi_clock(&clock0) == 0 &&
    !clock0.cm_leased && !clock0.fault && cprman.reservation == NULL &&
    g_regs[DSI0E_CTL] == 0u && g_regs[DSI0P_CTL] == 0u);

  /* DSI1 uses the mirrored CM register set. */
  assert(bcm2711_cprman_acquire_dsi_clocks(
    &clock1, PLLD_PARENT_HZ, PLLD_PARENT_HZ, 90000000u, 100000000u,
    &phy_actual, &escape_actual, &pixel_actual) == 0 &&
    phy_actual == PLLD_PARENT_HZ && pixel_actual == PLLD_PARENT_HZ / 8u &&
    (g_regs[DSI1E_CTL] & CM_ENABLE) != 0u &&
    (g_regs[DSI1P_CTL] & CM_ENABLE) != 0u &&
    g_regs[DSI0E_CTL] == 0u && g_regs[DSI0P_CTL] == 0u);
  assert(bcm2711_cprman_release_dsi_clock(&clock1) == 0 &&
    g_regs[DSI1E_CTL] == 0u && g_regs[DSI1P_CTL] == 0u &&
    g_regs[DSI1_DIV] == CHANNEL_DISABLE);

  /* An already-running channel is never retuned implicitly. */
  g_regs[DSI0_DIV] = 2u;
  assert(bcm2711_cprman_acquire_dsi_clock(
    &clock0, 300000000u, 500000000u, &actual) == -EBUSY &&
    g_regs[DSI0_DIV] == 2u);

  puts("CPRMAN PLLD DSI channel clock tests passed.");
  return 0;
}
