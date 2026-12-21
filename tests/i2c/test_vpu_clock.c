/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_i2c_vpu_clock.h"

static struct bcm2711_cprman_clock_info_s g_info;
static int g_clock_error;
static unsigned int g_clock_calls;

int bcm2711_cprman_get_clock(const struct bcm2711_cprman_s *cprman,
                             unsigned int clock_id,
                             struct bcm2711_cprman_clock_info_s *info)
{
  assert(cprman != NULL && cprman->identity == cprman && info != NULL);
  assert(clock_id == BCM2711_CPRMAN_CLOCK_VPU);
  g_clock_calls++;
  if (g_clock_error < 0)
    {
      return g_clock_error;
    }
  *info = g_info;
  return 0;
}

static void reset(void)
{
  g_info = (struct bcm2711_cprman_clock_info_s)
    {
      .enabled = true,
      .source = 5,
      .parent_hz = 500000000u,
      .rate_hz = 300000000u
    };
  g_clock_error = 0;
  g_clock_calls = 0;
}

int main(void)
{
  static uint32_t registers[BCM2711_CPRMAN_MIN_SIZE / sizeof(uint32_t)];
  struct bcm2711_cprman_s cprman =
    {
      .base = registers,
      .size = sizeof(registers),
      .oscillator_hz = 54000000u
    };
  struct raspi4b_i2c_vpu_clock_s adapter = { 0 };
  struct raspi4b_i2c_resources_s resources =
    { .clock_id = BCM2711_CPRMAN_CLOCK_VPU };
  struct raspi4b_i2c_clock_range_s range = { 0 };
  struct raspi4b_i2c_vpu_clock_s untouched = { 0 };

  cprman.identity = &cprman;
  reset();
  assert(raspi4b_i2c_vpu_clock_initialize(NULL, &cprman, 1, 2) == -EINVAL);
  assert(raspi4b_i2c_vpu_clock_initialize(&adapter, NULL, 1, 2) == -EINVAL);
  untouched = adapter;
  assert(raspi4b_i2c_vpu_clock_initialize(&adapter, &cprman, 0, 2) ==
         -EINVAL);
  assert(memcmp(&adapter, &untouched, sizeof(adapter)) == 0);
  assert(raspi4b_i2c_vpu_clock_initialize(&adapter, &cprman, 3, 2) ==
         -EINVAL);
  cprman.identity = NULL;
  assert(raspi4b_i2c_vpu_clock_initialize(&adapter, &cprman, 1, 2) ==
         -EINVAL);
  cprman.identity = &cprman;
  cprman.base = NULL;
  assert(raspi4b_i2c_vpu_clock_initialize(&adapter, &cprman, 1, 2) ==
         -EINVAL);
  cprman.base = registers;

  assert(raspi4b_i2c_vpu_clock_initialize(
           &adapter, &cprman, 250000000u, 500000000u) == 0);
  assert(adapter.identity == &adapter && adapter.acquired == false &&
         adapter.observed_hz == 0 && adapter.platform.acquire != NULL &&
         adapter.platform.release != NULL &&
         adapter.platform.context == &adapter);
  assert(raspi4b_i2c_vpu_clock_initialize(
           &adapter, &cprman, 250000000u, 500000000u) == -EBUSY);

  assert(adapter.platform.acquire(adapter.platform.context, NULL, &range) ==
         -EINVAL);
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  NULL) == -EINVAL);
  resources.clock_id = 30;
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &range) == -EINVAL);
  assert(g_clock_calls == 0);
  resources.clock_id = BCM2711_CPRMAN_CLOCK_VPU;

  cprman.fault = true;
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &range) == -EIO);
  assert(adapter.fault && !adapter.acquired && g_clock_calls == 0);
  cprman.fault = false;
  adapter.fault = false;

  g_clock_error = -EAGAIN;
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &range) == -EAGAIN);
  assert(adapter.fault && !adapter.acquired);
  g_clock_error = 0;

  struct bcm2711_cprman_clock_info_s bad[] =
    {
      { .enabled = false, .source = 5, .parent_hz = 500000000u,
        .rate_hz = 300000000u },
      { .enabled = true, .source = 0, .parent_hz = 500000000u,
        .rate_hz = 300000000u },
      { .enabled = true, .source = 5, .parent_hz = 0,
        .rate_hz = 300000000u },
      { .enabled = true, .source = 5, .parent_hz = 500000000u,
        .rate_hz = 0 },
      { .enabled = true, .source = 5, .parent_hz = 500000000u,
        .rate_hz = (uint64_t)UINT32_MAX + 1u },
      { .enabled = true, .source = 5, .parent_hz = 500000000u,
        .rate_hz = 249999999u },
      { .enabled = true, .source = 5, .parent_hz = 500000000u,
        .rate_hz = 500000001u }
    };
  for (unsigned int i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    {
      reset();
      g_info = bad[i];
      assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                      &range) == -ERANGE);
      assert(adapter.fault && !adapter.acquired &&
             adapter.observed_hz == 0);
    }

  reset();
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &range) == 0);
  assert(adapter.acquired && !adapter.fault &&
         adapter.observed_hz == 300000000u &&
         range.minimum_hz == 250000000u &&
         range.maximum_hz == 500000000u && g_clock_calls == 1);
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &range) == -EBUSY);
  assert(g_clock_calls == 1);

  g_clock_error = -EIO;
  assert(adapter.platform.release(adapter.platform.context) == -EIO);
  assert(adapter.acquired && adapter.fault && g_clock_calls == 2);
  g_clock_error = 0;
  reset();
  assert(adapter.platform.release(adapter.platform.context) == 0);
  assert(!adapter.acquired && !adapter.fault &&
         adapter.observed_hz == 300000000u);
  assert(adapter.platform.release(adapter.platform.context) == -EINVAL);

  reset();
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &range) == 0);
  g_info.rate_hz = 200000000u;
  assert(adapter.platform.release(adapter.platform.context) == -EUCLEAN);
  assert(adapter.acquired && adapter.fault);
  g_info.rate_hz = 450000000u;
  assert(adapter.platform.release(adapter.platform.context) == 0);
  assert(!adapter.acquired && !adapter.fault &&
         adapter.observed_hz == 450000000u);

  memset(&adapter, 0, sizeof(adapter));
  reset();
  g_info.rate_hz = 400000000u;
  assert(raspi4b_i2c_vpu_clock_initialize(
           &adapter, &cprman, 400000000u, 400000000u) == 0);
  assert(adapter.platform.acquire(adapter.platform.context, &resources,
                                  &range) == 0);
  assert(range.minimum_hz == 400000000u &&
         range.maximum_hz == 400000000u);
  assert(adapter.platform.release(adapter.platform.context) == 0);

  puts("Pi 4B I2C VPU clock-range adapter tests passed.");
  return 0;
}
