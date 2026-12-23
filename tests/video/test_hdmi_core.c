/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi.h"

static uintptr_t g_base[BCM2711_HDMI_WINDOW_COUNT];
static size_t g_size[BCM2711_HDMI_WINDOW_COUNT];
static uint32_t g_rev;
static uint32_t g_hotplug;
static unsigned int g_reads;
static unsigned int g_fail_read;
static int g_failure;
static uint32_t g_hd_control;
static uint32_t g_clock_stop;
static unsigned int g_writes;
static unsigned int g_barriers;
static unsigned int g_fail_write;
static unsigned int g_corrupt_read;
static bool g_corrupt_after_write;

static int mock_read(void *context, unsigned int window, uintptr_t base,
                     uint32_t offset, uint32_t *value)
{
  assert(context == (void *)0x4321 && window == BCM2711_HDMI_WINDOW_HDMI &&
         base == g_base[window] && value != NULL &&
         (offset == 0u || offset == 0x1a8u));
  g_reads++;
  if (g_fail_read != 0u && g_reads == g_fail_read)
    {
      return g_failure;
    }
  *value = offset == 0u ? g_rev : g_hotplug;
  return 0;
}

static struct bcm2711_hdmi_ops_s make_ops(void)
{
  struct bcm2711_hdmi_ops_s ops =
  {
    mock_read, NULL, NULL, (void *)0x4321
  };
  return ops;
}

static int mock_rw_read(void *context, unsigned int window, uintptr_t base,
                        uint32_t offset, uint32_t *value)
{
  assert(context == (void *)0x4321 && base == g_base[window] &&
         value != NULL);
  if (window == BCM2711_HDMI_WINDOW_HD && offset == 0u)
    {
      *value = g_hd_control;
    }
  else if (window == BCM2711_HDMI_WINDOW_DVP && offset == 0xbcu)
    {
      *value = g_clock_stop;
    }
  else
    {
      assert(false);
    }
  if (g_corrupt_after_write)
    {
      g_corrupt_after_write = false;
      *value ^= 1u;
    }
  return 0;
}

static int mock_write(void *context, unsigned int window, uintptr_t base,
                      uint32_t offset, uint32_t value)
{
  assert(context == (void *)0x4321 && base == g_base[window]);
  g_writes++;
  if (g_fail_write != 0u && g_writes == g_fail_write)
    {
      return -EIO;
    }
  if (window == BCM2711_HDMI_WINDOW_HD && offset == 0u)
    {
      g_hd_control = value;
    }
  else if (window == BCM2711_HDMI_WINDOW_DVP && offset == 0xbcu)
    {
      g_clock_stop = value;
    }
  else
    {
      assert(false);
    }
  if (g_corrupt_read != 0u && g_writes == g_corrupt_read)
    {
      g_corrupt_after_write = true;
    }
  return 0;
}

static void mock_barrier(void *context)
{
  assert(context == (void *)0x4321);
  g_barriers++;
}

static struct bcm2711_hdmi_ops_s make_rw_ops(void)
{
  struct bcm2711_hdmi_ops_s ops =
  {
    mock_rw_read, mock_write, mock_barrier, (void *)0x4321
  };
  return ops;
}

static void reset_model(void)
{
  unsigned int index;

  for (index = 0; index < BCM2711_HDMI_WINDOW_COUNT; index++)
    {
      g_base[index] = UINT32_C(0xfef00000) + index * UINT32_C(0x1000);
      g_size[index] = UINT32_C(0x1000);
    }
  g_base[BCM2711_HDMI_WINDOW_HDMI] = UINT32_C(0xfef00700);
  g_rev = UINT32_C(0x12345678);
  g_hotplug = 0u;
  g_reads = 0u;
  g_fail_read = 0u;
  g_failure = -EIO;
  g_hd_control = UINT32_C(0xdeadbeef);
  g_clock_stop = UINT32_C(4);
  g_writes = 0u;
  g_barriers = 0u;
  g_fail_write = 0u;
  g_corrupt_read = 0u;
  g_corrupt_after_write = false;
}

static void observe(struct bcm2711_hdmi_status_s *status, uint32_t hotplug)
{
  struct bcm2711_hdmi_s hdmi;
  struct bcm2711_hdmi_ops_s ops = make_ops();

  reset_model();
  g_hotplug = hotplug;
  memset(&hdmi, 0, sizeof(hdmi));
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 1u, g_base, g_size) == 0);
  assert(bcm2711_hdmi_observe(&hdmi, status) == 0);
  assert(g_reads == 2u);
  assert(bcm2711_hdmi_uninitialize(&hdmi) == 0);
}

static void test_initialization(void)
{
  struct bcm2711_hdmi_ops_s ops = make_ops();
  struct bcm2711_hdmi_ops_s bad = ops;
  struct bcm2711_hdmi_s hdmi;
  uintptr_t bases[BCM2711_HDMI_WINDOW_COUNT];
  size_t sizes[BCM2711_HDMI_WINDOW_COUNT];

  reset_model();
  memcpy(bases, g_base, sizeof(bases));
  memcpy(sizes, g_size, sizeof(sizes));
  memset(&hdmi, 0, sizeof(hdmi));
  assert(bcm2711_hdmi_initialize(NULL, &ops, 0u, bases, sizes) == -EINVAL);
  assert(bcm2711_hdmi_initialize(&hdmi, NULL, 0u, bases, sizes) == -EINVAL);
  bad.read32 = NULL;
  assert(bcm2711_hdmi_initialize(&hdmi, &bad, 0u, bases, sizes) == -EINVAL);
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 2u, bases, sizes) == -EINVAL);
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, NULL, sizes) == -EINVAL);
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, bases, NULL) == -EINVAL);
  bases[4] = 0u;
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, bases, sizes) == -EINVAL);
  bases[4] = UINT32_C(0xfef04002);
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, bases, sizes) == -EINVAL);
  bases[4] = g_base[4];
  sizes[4] = 0u;
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, bases, sizes) == -EINVAL);
  sizes[4] = SIZE_MAX;
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, bases, sizes) == -EINVAL);
  sizes[4] = g_size[4];
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, bases, sizes) == 0);
  assert(hdmi.ready && hdmi.identity == &hdmi && g_reads == 0u);
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, bases, sizes) == -EBUSY);
  assert(bcm2711_hdmi_uninitialize(&hdmi) == 0);
  assert(bcm2711_hdmi_uninitialize(&hdmi) == -ENODEV);
}

static void test_observe(void)
{
  struct bcm2711_hdmi_status_s status;
  struct bcm2711_hdmi_status_s before;
  struct bcm2711_hdmi_ops_s ops = make_ops();
  struct bcm2711_hdmi_s hdmi;

  observe(&status, UINT32_C(3));
  assert(status.observed && status.core_revision == UINT32_C(0x12345678) &&
         status.hotplug == 3u && status.connected);
  observe(&status, UINT32_C(2));
  assert(!status.connected && status.hotplug == 2u);

  reset_model();
  memset(&hdmi, 0, sizeof(hdmi));
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, g_base, g_size) == 0);
  assert(bcm2711_hdmi_observe(&hdmi, NULL) == -EINVAL);
  assert(bcm2711_hdmi_observe(NULL, &status) == -EINVAL);
  memset(&before, 0x5a, sizeof(before));
  status = before;
  g_rev = UINT32_MAX;
  assert(bcm2711_hdmi_observe(&hdmi, &status) == -EIO);
  assert(memcmp(&before, &status, sizeof(status)) == 0 && g_reads == 1u);
  reset_model();
  memset(&hdmi, 0, sizeof(hdmi));
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, g_base, g_size) == 0);
  g_hotplug = UINT32_MAX;
  assert(bcm2711_hdmi_observe(&hdmi, &status) == -EIO);
  assert(memcmp(&before, &status, sizeof(status)) == 0 && g_reads == 2u);

  reset_model();
  memset(&hdmi, 0, sizeof(hdmi));
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, g_base, g_size) == 0);
  g_fail_read = 1u;
  g_failure = 1;
  assert(bcm2711_hdmi_observe(&hdmi, &status) == -EIO);
  assert(g_reads == 1u);
  reset_model();
  memset(&hdmi, 0, sizeof(hdmi));
  assert(bcm2711_hdmi_initialize(&hdmi, &ops, 0u, g_base, g_size) == 0);
  g_fail_read = 2u;
  assert(bcm2711_hdmi_observe(&hdmi, &status) == -EIO);
  assert(g_reads == 2u);
}

static void initialize_rw(struct bcm2711_hdmi_s *hdmi,
                          const struct bcm2711_hdmi_ops_s *ops)
{
  reset_model();
  memset(hdmi, 0, sizeof(*hdmi));
  assert(bcm2711_hdmi_initialize(hdmi, ops, 0u, g_base, g_size) == 0);
}

static void test_reset_and_recovery(void)
{
  struct bcm2711_hdmi_ops_s read_only = make_ops();
  struct bcm2711_hdmi_ops_s ops = make_rw_ops();
  struct bcm2711_hdmi_s hdmi;

  reset_model();
  memset(&hdmi, 0, sizeof(hdmi));
  assert(bcm2711_hdmi_initialize(&hdmi, &read_only, 0u,
                                 g_base, g_size) == 0);
  assert(bcm2711_hdmi_reset(&hdmi) == -ENOTSUP && !hdmi.fault);
  assert(bcm2711_hdmi_recover_close(&hdmi) == 0);

  initialize_rw(&hdmi, &ops);
  assert(bcm2711_hdmi_reset(&hdmi) == 0);
  assert(g_hd_control == 0u && g_clock_stop == 6u &&
         g_writes == 2u && g_barriers == 2u &&
         hdmi.reset_applied && !hdmi.fault);
  assert(hdmi.reset_applied);
  assert(bcm2711_hdmi_uninitialize(&hdmi) == 0);

  initialize_rw(&hdmi, &ops);
  g_fail_write = 1u;
  assert(bcm2711_hdmi_reset(&hdmi) == -EIO);
  assert(hdmi.fault && !hdmi.reset_applied);
  assert(bcm2711_hdmi_uninitialize(&hdmi) == -EUCLEAN);
  g_fail_write = 0u;
  assert(bcm2711_hdmi_recover_close(&hdmi) == 0);
  assert(!hdmi.fault && hdmi.reset_applied && g_hd_control == 0u &&
         g_clock_stop == 6u);

  initialize_rw(&hdmi, &ops);
  g_fail_write = 2u;
  assert(bcm2711_hdmi_reset(&hdmi) == -EIO);
  assert(hdmi.fault);
  g_fail_write = 0u;
  assert(bcm2711_hdmi_recover_close(&hdmi) == 0);

  initialize_rw(&hdmi, &ops);
  g_corrupt_read = 2u;
  assert(bcm2711_hdmi_reset(&hdmi) == -EUCLEAN);
  assert(hdmi.fault);
  g_corrupt_read = 0u;
  g_corrupt_after_write = false;
  assert(bcm2711_hdmi_recover_close(&hdmi) == 0);
  assert(g_hd_control == 0u && g_clock_stop == 6u);
}

static void test_clock_plan(void)
{
  struct bcm2711_hdmi_clock_plan_s plan;

  memset(&plan, 0x5a, sizeof(plan));
  assert(bcm2711_hdmi_clock_plan(2u, UINT32_C(25000000), &plan) ==
         -EINVAL);
  assert(bcm2711_hdmi_clock_plan(0u, 0u, &plan) == -EINVAL);
  assert(bcm2711_hdmi_clock_plan(0u, UINT32_C(25000000), NULL) ==
         -EINVAL);
  assert(bcm2711_hdmi_clock_plan(0u, UINT32_C(25000000), &plan) == 0);
  assert(plan.pixel_hz == UINT32_C(25000000) &&
         plan.hsm_hz == UINT32_C(120000000) &&
         plan.bvb_hz == UINT32_C(75000000));
  assert(bcm2711_hdmi_clock_plan(0u, UINT32_C(120000000), &plan) == 0);
  assert(plan.hsm_hz == UINT32_C(121200000) &&
         plan.bvb_hz == UINT32_C(75000000));
  assert(bcm2711_hdmi_clock_plan(0u, UINT32_C(148500000), &plan) == 0);
  assert(plan.hsm_hz == UINT32_C(149985000) &&
         plan.bvb_hz == UINT32_C(75000000));
  assert(bcm2711_hdmi_clock_plan(0u, UINT32_C(148500001), &plan) == 0);
  assert(plan.bvb_hz == UINT32_C(150000000));
  assert(bcm2711_hdmi_clock_plan(0u, UINT32_C(297000000), &plan) == 0);
  assert(plan.bvb_hz == UINT32_C(150000000));
  assert(bcm2711_hdmi_clock_plan(0u, UINT32_C(297000001), &plan) == 0);
  assert(plan.bvb_hz == UINT32_C(300000000));
  assert(bcm2711_hdmi_clock_plan(1u, UINT32_C(340000000), &plan) == 0);
  assert(bcm2711_hdmi_clock_plan(1u, UINT32_C(340000001), &plan) ==
         -ERANGE);
  assert(bcm2711_hdmi_clock_plan(0u, UINT32_C(600000000), &plan) == 0);
  assert(plan.hsm_hz == UINT32_C(606000000));
  assert(bcm2711_hdmi_clock_plan(0u, UINT32_C(600000001), &plan) ==
         -ERANGE);
}

int main(void)
{
  reset_model();
  test_initialization();
  test_observe();
  test_reset_and_recovery();
  test_clock_plan();
  puts("BCM2711 HDMI observation core tests passed.");
  return 0;
}
