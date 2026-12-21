/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/clock/bcm2711_cprman.h"

#define OSC_HZ 54000000u
#define PWM_CTL (0x0a0u / 4u)
#define PWM_DIV (0x0a4u / 4u)
#define EN  (1u << 4)
#define BUSY (1u << 7)

static uint32_t g_regs[BCM2711_CPRMAN_MIN_SIZE / sizeof(uint32_t)];
static unsigned int g_writes;
static unsigned int g_fail_write;
static unsigned int g_delay;
static unsigned int g_busy;

static uint32_t read_masked(const struct bcm2711_cprman_s *cprman,
                            unsigned int offset)
{
  assert((offset & 3u) == 0 && offset + 4u <= sizeof(g_regs));
  (void)cprman;
  if (offset == PWM_CTL * 4u && g_busy != 0)
    {
      g_busy--;
      return g_regs[offset / 4u] | BUSY;
    }
  return g_regs[offset / 4u] & 0x3fffffffu;
}

static int mock_read(void *context, unsigned int offset, uint32_t *value)
{
  (void)context;
  *value = read_masked(NULL, offset);
  return 0;
}

static int mock_write(void *context, unsigned int offset, uint32_t value)
{
  (void)context;
  assert((offset & 3u) == 0 && offset + 4u <= sizeof(g_regs));
  g_writes++;
  if (g_fail_write != 0 && g_writes == g_fail_write)
    {
      return -EIO;
    }
  uint32_t old = g_regs[offset / 4u];
  g_regs[offset / 4u] = value & 0x00ffffffu;
  if (offset == PWM_CTL * 4u)
    {
      g_busy = ((old ^ value) & EN) != 0 ? 2u : 0u;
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
  g_delay++;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 1);
  g_delay++;
}

int main(void)
{
  struct bcm2711_cprman_s cprman = { 0 };
  struct bcm2711_cprman_gate_ops_s ops =
    { mock_read, mock_write, mock_barrier, mock_relax, NULL };
  uint32_t rate = 0;
  memset(g_regs, 0, sizeof(g_regs));
  assert(bcm2711_cprman_initialize(&cprman, g_regs, sizeof(g_regs),
                                    OSC_HZ) == 0);
  assert(bcm2711_cprman_gate_ops(&cprman, &ops) == 0);

  assert(bcm2711_cprman_acquire_fixed_clock(NULL, 30, 27000000u, &rate) ==
         -EINVAL);
  assert(bcm2711_cprman_acquire_fixed_clock(&cprman, 30, 27000000u, NULL) ==
         -EINVAL);
  assert(bcm2711_cprman_acquire_fixed_clock(&cprman, 30, 0, &rate) ==
         -EINVAL);
  assert(bcm2711_cprman_acquire_fixed_clock(&cprman,
          BCM2711_CPRMAN_CLOCK_VPU, 1000000u, &rate) == -EINVAL);
  assert(bcm2711_cprman_acquire_fixed_clock(&cprman,
          BCM2711_CPRMAN_CLOCK_PCM, 1000000u, &rate) == -EINVAL);
  assert(g_writes == 0);

  assert(bcm2711_cprman_acquire_fixed_clock(&cprman,
          BCM2711_CPRMAN_CLOCK_PWM, 27000000u, &rate) == 0);
  assert(rate == 27000000u && cprman.leased && !cprman.fault);
  assert(g_regs[PWM_CTL] == (EN | (1u << 6) | 1u));
  assert(g_regs[PWM_DIV] == 8192u && g_writes == 3);
  assert(bcm2711_cprman_acquire_fixed_clock(&cprman,
          BCM2711_CPRMAN_CLOCK_GP0, 1000000u, &rate) == -EBUSY);
  assert(bcm2711_cprman_enable_clock(&cprman, BCM2711_CPRMAN_CLOCK_GP0,
                                     1000000u) == -EBUSY);
  assert(bcm2711_cprman_gate_ops(&cprman, &ops) == -EBUSY);
  assert(bcm2711_cprman_release_clock(&cprman) == 0);
  assert(!cprman.leased && !cprman.fault &&
         g_regs[PWM_CTL] == 0 && g_regs[PWM_DIV] == 0);
  assert(bcm2711_cprman_release_clock(&cprman) == -EINVAL);
  assert(bcm2711_cprman_release_clock(NULL) == -EINVAL);

  g_regs[PWM_CTL] = 0x10u | 6u | 1u;
  g_regs[PWM_DIV] = 8192u;
  g_writes = 0;
  assert(bcm2711_cprman_acquire_fixed_clock(&cprman,
          BCM2711_CPRMAN_CLOCK_PWM, 27000000u, &rate) == -EBUSY);
  assert(g_writes == 0);
  g_regs[PWM_CTL] = 0x10u;
  assert(bcm2711_cprman_acquire_fixed_clock(&cprman,
          BCM2711_CPRMAN_CLOCK_PWM, 27000000u, &rate) == -EBUSY);
  g_regs[PWM_CTL] = 0;
  g_regs[PWM_DIV] = 0;

  /* A write failure during enable triggers immediate recovery. */
  g_writes = 0;
  g_fail_write = 3;
  assert(bcm2711_cprman_acquire_fixed_clock(&cprman,
          BCM2711_CPRMAN_CLOCK_PWM, 27000000u, &rate) == -EIO);
  g_fail_write = 0;
  assert(!cprman.leased && !cprman.fault &&
         g_regs[PWM_CTL] == 0 && g_regs[PWM_DIV] == 0);

  /* Undocumented control drift is not overwritten by release. */
  assert(bcm2711_cprman_acquire_fixed_clock(&cprman,
          BCM2711_CPRMAN_CLOCK_PWM, 27000000u, &rate) == 0);
  g_regs[PWM_CTL] |= 1u << 20;
  assert(bcm2711_cprman_release_clock(&cprman) == -EUCLEAN);
  assert(cprman.leased && cprman.fault && g_regs[PWM_CTL] != 0);
  g_regs[PWM_CTL] &= ~(1u << 20);
  assert(bcm2711_cprman_release_clock(&cprman) == 0);
  assert(!cprman.leased && !cprman.fault &&
         g_regs[PWM_CTL] == 0 && g_regs[PWM_DIV] == 0);

  puts("CPRMAN fixed-parent clock lease tests passed.");
  return 0;
}
