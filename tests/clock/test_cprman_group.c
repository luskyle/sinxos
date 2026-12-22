/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/clock/bcm2711_cprman.h"

#define OSC_HZ 54000000u
#define PWM_CTL (0x0a0u / 4u)
#define PWM_DIV (0x0a4u / 4u)
#define GP0_CTL (0x070u / 4u)
#define GP0_DIV (0x074u / 4u)
#define GP1_CTL (0x078u / 4u)
#define GP1_DIV (0x07cu / 4u)
#define EN (1u << 4)
#define BUSY (1u << 7)

static uint32_t g_regs[BCM2711_CPRMAN_MIN_SIZE / sizeof(uint32_t)];
static unsigned int g_busy[BCM2711_CPRMAN_MIN_SIZE / sizeof(uint32_t)];
static unsigned int g_writes;
static unsigned int g_fail_write;

static int mock_read(void *context, unsigned int offset, uint32_t *value)
{
  unsigned int index = offset / 4u;

  (void)context;
  assert((offset & 3u) == 0 && offset + 4u <= sizeof(g_regs));
  *value = g_regs[index] & 0x3fffffffu;
  if (g_busy[index] != 0)
    {
      g_busy[index]--;
      *value |= BUSY;
    }
  return 0;
}

static int mock_write(void *context, unsigned int offset, uint32_t value)
{
  unsigned int index = offset / 4u;
  uint32_t old;

  (void)context;
  assert((offset & 3u) == 0 && offset + 4u <= sizeof(g_regs));
  g_writes++;
  if (g_fail_write != 0 && g_writes == g_fail_write)
    {
      return -EIO;
    }
  old = g_regs[index];
  g_regs[index] = value & 0x00ffffffu;
  if ((old ^ value) & EN)
    {
      g_busy[index] = 2u;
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

int main(void)
{
  static const struct bcm2711_cprman_clock_group_config_s config[3] =
  {
    {BCM2711_CPRMAN_CLOCK_PWM, 27000000u},
    {BCM2711_CPRMAN_CLOCK_GP0, 54000000u},
    {BCM2711_CPRMAN_CLOCK_GP1, 54000000u},
  };
  static const struct bcm2711_cprman_clock_group_config_s duplicate[2] =
  {
    {BCM2711_CPRMAN_CLOCK_PWM, 27000000u},
    {BCM2711_CPRMAN_CLOCK_PWM, 27000000u},
  };
  struct bcm2711_cprman_s cprman = { 0 };
  struct bcm2711_cprman_clock_group_s group = { 0 };
  struct bcm2711_cprman_clock_group_s second = { 0 };
  struct bcm2711_cprman_gate_ops_s ops =
    {mock_read, mock_write, mock_barrier, mock_relax, NULL};
  uint32_t rates[BCM2711_CPRMAN_GROUP_MAX] = {0};
  uint32_t single = 0;

  memset(g_regs, 0, sizeof(g_regs));
  memset(g_busy, 0, sizeof(g_busy));
  assert(bcm2711_cprman_initialize(&cprman, g_regs, sizeof(g_regs),
                                   OSC_HZ) == 0);
  assert(bcm2711_cprman_gate_ops(&cprman, &ops) == 0);

  assert(bcm2711_cprman_initialize_clock_group(
    NULL, &cprman, config, 3u) == -EINVAL);
  assert(bcm2711_cprman_initialize_clock_group(
    &group, NULL, config, 3u) == -EINVAL);
  assert(bcm2711_cprman_initialize_clock_group(
    &group, &cprman, NULL, 3u) == -EINVAL);
  assert(bcm2711_cprman_initialize_clock_group(
    &group, &cprman, config, 0u) == -EINVAL);
  assert(bcm2711_cprman_initialize_clock_group(
    &group, &cprman, config, BCM2711_CPRMAN_GROUP_MAX + 1u) == -EINVAL);
  assert(bcm2711_cprman_initialize_clock_group(
    &group, &cprman, duplicate, 2u) == -EINVAL);
  assert(bcm2711_cprman_initialize_clock_group(
    &group, &cprman, config, 3u) == 0 && group.identity == &group &&
    g_writes == 0u);
  assert(bcm2711_cprman_initialize_clock_group(
    &group, &cprman, config, 3u) == -EBUSY);
  assert(bcm2711_cprman_acquire_clock_group(&group, NULL) == -EINVAL);

  assert(bcm2711_cprman_acquire_clock_group(&group, rates) == 0);
  assert(cprman.reservation == &group && !cprman.leased && !group.fault &&
         rates[0] == 27000000u && rates[1] == 27000000u &&
         rates[2] == 27000000u &&
         (g_regs[PWM_CTL] & EN) != 0 && (g_regs[GP0_CTL] & EN) != 0 &&
         (g_regs[GP1_CTL] & EN) != 0);
  assert(bcm2711_cprman_acquire_fixed_clock(&cprman,
          BCM2711_CPRMAN_CLOCK_DPI, 1000000u, &single) == -EBUSY);
  assert(bcm2711_cprman_enable_clock(&cprman,
          BCM2711_CPRMAN_CLOCK_DPI, 1000000u) == -EBUSY);
  assert(bcm2711_cprman_gate_ops(&cprman, &ops) == -EBUSY);
  assert(bcm2711_cprman_acquire_clock_group(&group, rates) == -EBUSY);
  assert(bcm2711_cprman_initialize_clock_group(
    &second, &cprman, config, 3u) == -EINVAL);
  assert(bcm2711_cprman_release_clock_group(&group) == 0);
  assert(cprman.reservation == NULL && g_regs[PWM_CTL] == 0 &&
         g_regs[GP0_CTL] == 0 && g_regs[GP1_CTL] == 0);
  assert(bcm2711_cprman_release_clock_group(&group) == -EINVAL);

  /* A mid-group write failure rolls back every prior clock. */
  g_writes = 0;
  g_fail_write = 4u;
  memset(rates, 0xaa, sizeof(rates));
  assert(bcm2711_cprman_acquire_clock_group(&group, rates) == -EIO);
  g_fail_write = 0;
  assert(cprman.reservation == NULL && !group.fault &&
         g_regs[PWM_CTL] == 0 && g_regs[GP0_CTL] == 0 &&
         g_regs[GP1_CTL] == 0 && rates[0] == 0xaaaaaaaau);

  /* Drift during reverse release retains the whole group and reservation. */
  assert(bcm2711_cprman_acquire_clock_group(&group, rates) == 0);
  g_regs[GP0_CTL] |= 1u << 20;
  assert(bcm2711_cprman_release_clock_group(&group) == -EUCLEAN);
  assert(group.fault && cprman.reservation == &group &&
         (g_regs[GP0_CTL] & EN) != 0 && (g_regs[PWM_CTL] & EN) != 0 &&
         g_regs[GP1_CTL] == 0);
  assert(bcm2711_cprman_acquire_clock_group(&group, rates) == -EUCLEAN);
  g_regs[GP0_CTL] &= ~(1u << 20);
  assert(bcm2711_cprman_release_clock_group(&group) == 0);
  assert(!group.fault && cprman.reservation == NULL &&
         g_regs[GP0_CTL] == 0 && g_regs[PWM_CTL] == 0);

  puts("CPRMAN multi-clock group tests passed.");
  return 0;
}
