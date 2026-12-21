/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_uart_clock.h"
#include "bsp/arm64/raspi4b/src/raspi4b_vpu_range.h"

static struct bcm2711_cprman_s g_cprman;
static struct raspi4b_uart_clock_s g_clock;
static struct raspi4b_uart_resources_s g_resources;
static unsigned int g_observe_calls;
static unsigned int g_acquire_calls;
static unsigned int g_release_calls;
static int g_observe_error_at;
static int g_observe_error;
static int g_acquire_error;
static bool g_acquire_leaves_lease;
static int g_release_error;
static uint32_t g_observed;
static uint32_t g_actual;
static uint32_t g_acquired_id;
static uint32_t g_acquired_max;
static uint32_t g_observed_min;
static uint32_t g_observed_max;

int raspi4b_vpu_range_observe(struct bcm2711_cprman_s *cprman,
                              uint32_t minimum_hz, uint32_t maximum_hz,
                              uint32_t *observed_hz)
{
  assert(cprman == &g_cprman && observed_hz != NULL && minimum_hz != 0 &&
         minimum_hz <= maximum_hz);
  g_observe_calls++;
  g_observed_min = minimum_hz;
  g_observed_max = maximum_hz;
  if (g_observe_error_at != 0 &&
      g_observe_calls == (unsigned int)g_observe_error_at)
    {
      return g_observe_error;
    }
  *observed_hz = g_observed;
  return 0;
}

int bcm2711_cprman_acquire_fixed_clock(struct bcm2711_cprman_s *cprman,
                                       unsigned int clock_id,
                                       uint32_t max_rate_hz,
                                       uint32_t *actual_hz)
{
  assert(cprman == &g_cprman && actual_hz != NULL);
  g_acquire_calls++;
  g_acquired_id = clock_id;
  g_acquired_max = max_rate_hz;
  if (g_acquire_error < 0)
    {
      if (g_acquire_leaves_lease)
        {
          cprman->leased = true;
          cprman->fault = true;
        }
      return g_acquire_error;
    }
  cprman->leased = true;
  cprman->fault = false;
  *actual_hz = g_actual;
  return 0;
}

int bcm2711_cprman_release_clock(struct bcm2711_cprman_s *cprman)
{
  assert(cprman == &g_cprman && cprman->leased);
  g_release_calls++;
  if (g_release_error < 0)
    {
      cprman->leased = true;
      cprman->fault = true;
      return g_release_error;
    }
  cprman->leased = false;
  cprman->fault = false;
  return 0;
}

static void reset(void)
{
  memset(&g_cprman, 0, sizeof(g_cprman));
  memset(&g_clock, 0, sizeof(g_clock));
  g_cprman.identity = &g_cprman;
  g_cprman.base = (volatile uint32_t *)0x101000u;
  g_cprman.size = BCM2711_CPRMAN_MIN_SIZE;
  g_cprman.oscillator_hz = 54000000u;
  g_resources = (struct raspi4b_uart_resources_s)
    {
      .uart = 2u,
      .clock_id = BCM2711_CPRMAN_CLOCK_UART,
      .apb_clock_id = BCM2711_CPRMAN_CLOCK_VPU
    };
  g_observe_calls = 0;
  g_acquire_calls = 0;
  g_release_calls = 0;
  g_observe_error_at = 0;
  g_observe_error = -EIO;
  g_acquire_error = 0;
  g_acquire_leaves_lease = false;
  g_release_error = 0;
  g_observed = 300000000u;
  g_actual = 48000000u;
  g_acquired_id = 0;
  g_acquired_max = 0;
  g_observed_min = 0;
  g_observed_max = 0;
}

static void initialize(void)
{
  reset();
  assert(raspi4b_uart_clock_initialize(&g_clock, &g_cprman,
                                       48000000u, 250000000u,
                                       500000000u) == 0);
}

int main(void)
{
  uint32_t clock_hz = 0;

  reset();
  assert(raspi4b_uart_clock_initialize(NULL, &g_cprman,
                                       48000000u, 1u, 2u) == -EINVAL);
  assert(raspi4b_uart_clock_initialize(&g_clock, NULL,
                                       48000000u, 1u, 2u) == -EINVAL);
  assert(raspi4b_uart_clock_initialize(&g_clock, &g_cprman,
                                       0, 1u, 2u) == -EINVAL);
  assert(raspi4b_uart_clock_initialize(&g_clock, &g_cprman,
                                       48000000u, 0, 2u) == -EINVAL);
  assert(raspi4b_uart_clock_initialize(&g_clock, &g_cprman,
                                       48000000u, 3u, 2u) == -EINVAL);
  initialize();
  assert(raspi4b_uart_clock_initialize(&g_clock, &g_cprman,
                                       48000000u, 1u, 2u) == -EBUSY);

  assert(g_clock.platform.acquire(g_clock.platform.context, NULL,
                                  &clock_hz) == -EINVAL);
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  NULL) == -EINVAL);
  g_resources.clock_id = 20u;
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EINVAL);
  g_resources.clock_id = 19u;
  g_resources.apb_clock_id = 19u;
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EINVAL);
  g_resources.apb_clock_id = 20u;
  assert(g_observe_calls == 0 && g_acquire_calls == 0);

  initialize();
  g_observe_error_at = 1;
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EIO);
  assert(!g_clock.acquired && !g_clock.fault && g_observe_calls == 1);
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  assert(g_observe_calls == 1 && g_release_calls == 0);

  initialize();
  g_cprman.fault = true;
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EIO);
  assert(!g_clock.acquired && !g_clock.fault && g_observe_calls == 0);
  initialize();
  g_cprman.leased = true;
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EBUSY);
  assert(!g_clock.acquired && !g_clock.fault && g_observe_calls == 0);
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);

  initialize();
  g_actual = 0;
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -ERANGE);
  assert(!g_clock.acquired && g_clock.fault && g_release_calls == 1);
  g_actual = 48000000u;
  g_release_calls = 0;
  g_observe_calls = 0;
  initialize();
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == 0);
  assert(clock_hz == 48000000u && g_clock.acquired &&
         !g_clock.fault && g_clock.acquired_uart_hz == clock_hz &&
         g_clock.observed_apb_hz == 300000000u);
  assert(g_observe_calls == 2 && g_acquire_calls == 1 &&
         g_acquired_id == 19u && g_acquired_max == 48000000u &&
         g_observed_min == 250000000u && g_observed_max == 500000000u);
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EBUSY);
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  assert(!g_clock.acquired && !g_clock.fault && g_clock.acquired_uart_hz == 0);
  assert(g_observe_calls == 4 && g_release_calls == 1 &&
         !g_cprman.leased && !g_cprman.fault);
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);

  initialize();
  g_acquire_error = -EIO;
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EIO);
  assert(!g_clock.acquired && !g_clock.fault);
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  initialize();
  g_acquire_error = -EIO;
  g_acquire_leaves_lease = true;
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EIO);
  assert(g_clock.acquired && g_clock.fault && g_cprman.leased);
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  assert(!g_clock.acquired && !g_clock.fault && !g_cprman.leased);
  assert(g_release_calls == 1);

  initialize();
  g_observe_error_at = 2;
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EIO);
  assert(!g_clock.acquired && g_clock.fault && g_release_calls == 1);
  g_observe_error_at = 0;
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  assert(!g_clock.acquired && !g_clock.fault);

  initialize();
  g_observe_error_at = 2;
  g_release_error = -EIO;
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EIO);
  assert(g_clock.acquired && g_clock.fault && g_cprman.leased);
  g_observe_error_at = 0;
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == -EIO);
  assert(g_clock.acquired && g_clock.fault && g_cprman.leased);
  g_release_error = 0;
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  assert(!g_clock.acquired && !g_clock.fault && !g_cprman.leased);

  initialize();
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == 0);
  g_observe_calls = 0;
  g_observe_error_at = 1;
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == -EIO);
  assert(g_clock.acquired && g_clock.fault && g_cprman.leased &&
         g_release_calls == 0);
  g_observe_error_at = 0;
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  assert(!g_clock.acquired && !g_clock.fault && g_release_calls == 1);

  initialize();
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == 0);
  g_observe_calls = 0;
  g_observe_error_at = 2;
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == -EIO);
  assert(!g_clock.acquired && g_clock.fault && g_release_calls == 1);
  g_observe_error_at = 0;
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  assert(!g_clock.acquired && !g_clock.fault);

  initialize();
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == 0);
  g_release_error = -EIO;
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == -EIO);
  assert(g_clock.acquired && g_clock.fault && g_cprman.leased);
  g_release_error = 0;
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  assert(!g_clock.acquired && !g_clock.fault && !g_cprman.leased);

  struct raspi4b_uart_resources_s second = g_resources;
  second.uart = 3u;
  initialize();
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == 0);
  assert(g_clock.platform.acquire(g_clock.platform.context, &second,
                                  &clock_hz) == 0);
  assert(g_clock.acquired_mask == 0x03u && g_clock.acquired &&
         g_clock.acquired_uart_hz == 48000000u &&
         g_acquire_calls == 1 && g_observe_calls == 4 &&
         g_cprman.leased && g_clock.cprman_held);
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == -EBUSY);
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  assert(g_clock.acquired_mask == 0x02u && g_clock.acquired &&
         g_clock.cprman_held && g_release_calls == 0 &&
         g_observe_calls == 6);
  assert(g_clock.platform.release(g_clock.platform.context, &second) == 0);
  assert(g_clock.acquired_mask == 0 && !g_clock.acquired &&
         !g_clock.cprman_held && !g_cprman.leased &&
         g_release_calls == 1 && g_observe_calls == 8);

  initialize();
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == 0);
  g_observe_error_at = 3;
  assert(g_clock.platform.acquire(g_clock.platform.context, &second,
                                  &clock_hz) == -EIO);
  assert(g_clock.fault && g_clock.acquired_mask == 0x01u &&
         g_cprman.leased && g_acquire_calls == 1);
  assert(g_clock.platform.release(g_clock.platform.context, &second) ==
         -EUCLEAN);
  g_observe_error_at = 0;
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  assert(!g_clock.fault && g_clock.acquired_mask == 0 &&
         !g_cprman.leased && g_release_calls == 1);

  initialize();
  assert(g_clock.platform.acquire(g_clock.platform.context, &g_resources,
                                  &clock_hz) == 0);
  assert(g_clock.platform.acquire(g_clock.platform.context, &second,
                                  &clock_hz) == 0);
  assert(g_clock.platform.release(g_clock.platform.context, &g_resources) == 0);
  g_observe_error_at = 8;
  assert(g_clock.platform.release(g_clock.platform.context, &second) == -EIO);
  assert(g_clock.fault && g_clock.acquired_mask == 0 &&
         !g_clock.acquired && !g_clock.cprman_held &&
         !g_cprman.leased && g_clock.reconcile_uart == 3u &&
         g_release_calls == 1);
  g_observe_error_at = 0;
  assert(g_clock.platform.release(g_clock.platform.context, &second) == 0);
  assert(!g_clock.fault && g_clock.reconcile_uart == 0 &&
         g_release_calls == 1);

  puts("Pi 4B PL011 CPRMAN clock adapter tests passed.");
  return 0;
}
