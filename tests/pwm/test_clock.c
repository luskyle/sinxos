/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_pwm_clock.h"

#define OSC_HZ 54000000u
#define PWM_CTL (0x0a0u / 4u)
#define PWM_DIV (0x0a4u / 4u)
#define EN  (1u << 4)
#define BUSY (1u << 7)

static uint32_t regs[BCM2711_CPRMAN_MIN_SIZE / sizeof(uint32_t)];
static unsigned int busy;

static int read_reg(void *context, unsigned int offset, uint32_t *value)
{
  (void)context;
  assert((offset & 3u) == 0 && offset + 4u <= sizeof(regs));
  *value = regs[offset / 4u] & 0x3fffffffu;
  if (offset == PWM_CTL * 4u && busy != 0)
    {
      *value |= BUSY;
      busy--;
    }
  return 0;
}

static int write_reg(void *context, unsigned int offset, uint32_t value)
{
  (void)context;
  assert((offset & 3u) == 0 && offset + 4u <= sizeof(regs));
  uint32_t old = regs[offset / 4u];
  regs[offset / 4u] = value & 0x00ffffffu;
  if (offset == PWM_CTL * 4u)
    {
      busy = ((old ^ value) & EN) != 0 ? 2u : 0u;
    }
  return 0;
}

static void barrier(void *context)
{
  (void)context;
}

static void relax(void *context)
{
  (void)context;
}

void up_udelay(unsigned int microseconds)
{
  (void)microseconds;
}

int main(void)
{
  struct bcm2711_cprman_s cprman = { 0 };
  struct bcm2711_cprman_gate_ops_s ops =
    { read_reg, write_reg, barrier, relax, NULL };
  struct raspi4b_pwm_resources_s resources =
    { .clock_id = BCM2711_CPRMAN_CLOCK_PWM };
  struct raspi4b_pwm_clock_s adapter;
  uint32_t parent = 0;

  memset(&adapter, 0, sizeof(adapter));
  memset(regs, 0, sizeof(regs));
  assert(bcm2711_cprman_initialize(&cprman, regs, sizeof(regs), OSC_HZ) == 0);
  assert(bcm2711_cprman_gate_ops(&cprman, &ops) == 0);
  assert(raspi4b_pwm_clock_initialize(NULL, &cprman, 27000000u) == -EINVAL);
  assert(raspi4b_pwm_clock_initialize(&adapter, NULL, 27000000u) ==
         -EINVAL);
  assert(raspi4b_pwm_clock_initialize(&adapter, &cprman, 0) == -EINVAL);
  assert(raspi4b_pwm_clock_initialize(&adapter, &cprman, 27000000u) == 0);
  assert(adapter.platform.acquire != NULL && adapter.platform.release != NULL &&
         adapter.platform.context == &adapter);
  assert(raspi4b_pwm_clock_initialize(&adapter, &cprman, 27000000u) ==
         -EBUSY);

  resources.clock_id = BCM2711_CPRMAN_CLOCK_GP0;
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &parent) == -EINVAL);
  assert(adapter.platform.acquire(adapter.platform.context, NULL, &parent) ==
         -EINVAL);
  resources.clock_id = BCM2711_CPRMAN_CLOCK_PWM;
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  NULL) == -EINVAL);

  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &parent) == 0);
  assert(parent == 27000000u && adapter.acquired &&
         adapter.acquired_hz == parent && cprman.leased);
  assert(regs[PWM_CTL] == (EN | (1u << 6) | 1u) && regs[PWM_DIV] == 8192u);
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &parent) == -EBUSY);
  assert(adapter.platform.release(adapter.platform.context) == 0);
  assert(!adapter.acquired && adapter.acquired_hz == 0 && !cprman.leased);
  assert(regs[PWM_CTL] == 0 && regs[PWM_DIV] == 0);
  assert(adapter.platform.release(adapter.platform.context) == -EINVAL);

  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &parent) == 0);
  regs[PWM_CTL] |= 1u << 20;
  assert(adapter.platform.release(adapter.platform.context) == -EUCLEAN);
  assert(adapter.acquired && cprman.leased && cprman.fault);
  regs[PWM_CTL] &= ~(1u << 20);
  assert(adapter.platform.release(adapter.platform.context) == 0);
  assert(!adapter.acquired && !cprman.leased && !cprman.fault &&
         regs[PWM_CTL] == 0 && regs[PWM_DIV] == 0);

  puts("Pi 4B PWM CPRMAN clock adapter tests passed.");
  return 0;
}
