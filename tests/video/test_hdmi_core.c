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
  struct bcm2711_hdmi_ops_s ops = { mock_read, (void *)0x4321 };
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

int main(void)
{
  reset_model();
  test_initialization();
  test_observe();
  puts("BCM2711 HDMI observation core tests passed.");
  return 0;
}
