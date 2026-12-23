/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_l2.h"

struct model_s
{
  uint32_t status;
  uint32_t mask;
  unsigned int reads;
  unsigned int writes;
  unsigned int barriers;
  int fail_read_at;
  int corrupt_read_at;
  bool fail_write;
  bool fail_after_write;
  bool fail_next_read;
  bool fail_verify_after_write;
};

static struct model_s g_model;

static int mread(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &g_model && value != NULL);
  g_model.reads++;
  if (g_model.fail_next_read)
    {
      g_model.fail_next_read = false;
      return -EIO;
    }
  if ((int)g_model.reads == g_model.fail_read_at)
    {
      return -EIO;
    }
  if (offset == BCM2711_HDMI_L2_STATUS)
    {
      *value = g_model.status;
    }
  else if (offset == BCM2711_HDMI_L2_MASK_STATUS)
    {
      *value = g_model.mask;
    }
  else
    {
      assert(false);
    }
  if ((int)g_model.reads == g_model.corrupt_read_at)
    {
      *value ^= 1u;
    }
  return 0;
}

static int mwrite(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &g_model);
  g_model.writes++;
  if (g_model.fail_write)
    {
      return -EIO;
    }
  if (offset == BCM2711_HDMI_L2_CLEAR)
    {
      g_model.status &= ~value;
    }
  else if (offset == BCM2711_HDMI_L2_MASK_SET)
    {
      g_model.mask |= value;
    }
  else if (offset == BCM2711_HDMI_L2_MASK_CLEAR)
    {
      g_model.mask &= ~value;
    }
  else
    {
      assert(false);
    }
  if (g_model.fail_verify_after_write)
    {
      g_model.fail_next_read = true;
      g_model.fail_verify_after_write = false;
    }
  if (g_model.fail_after_write)
    {
      return -EIO;
    }
  return 0;
}

static void mbarrier(void *context)
{
  assert(context == &g_model);
  g_model.barriers++;
}

static const struct bcm2711_hdmi_l2_ops_s g_ops =
{
  mread, mwrite, mbarrier, &g_model
};

static void reset(uint32_t mask, uint32_t status)
{
  memset(&g_model, 0, sizeof(g_model));
  g_model.mask = mask;
  g_model.status = status;
  g_model.fail_read_at = -1;
  g_model.fail_next_read = false;
  g_model.fail_verify_after_write = false;
  g_model.corrupt_read_at = -1;
}

static void normal(void)
{
  struct bcm2711_hdmi_l2_s l2;
  struct bcm2711_hdmi_l2_session_s zero;
  struct bcm2711_hdmi_l2_session_s one;

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  memset(&one, 0, sizeof(one));
  reset(0x0000ffffu, 0x000003bfu);
  assert(bcm2711_hdmi_l2_initialize(NULL, &g_ops) == -EINVAL);
  assert(g_model.writes == 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(l2.original_mask == 0xffffu && l2.current_mask == 0xffffu);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 2u) == -EINVAL);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &one, 0u) == -EBUSY);
  assert(bcm2711_hdmi_l2_clear(&zero) == 0);
  assert((g_model.status & 0x3fu) == 0u &&
         (g_model.status & ~0x3fu) == 0x380u);
  assert(bcm2711_hdmi_l2_unmask(&zero) == 0 &&
         g_model.mask == 0xffc0u && !zero.masked);
  assert(bcm2711_hdmi_l2_clear(&zero) == -EPERM);
  assert(bcm2711_hdmi_l2_mask(&zero) == 0 &&
         g_model.mask == 0xffffu && zero.masked);
  g_model.status |= 0x3fu;
  assert(bcm2711_hdmi_l2_stop(&zero) == 0 && (g_model.status & 0x3fu) == 0u);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0x0000ffffu, 0xfc0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &one, 1u) == 0);
  assert(bcm2711_hdmi_l2_clear(&one) == 0);
  assert((g_model.status & 0xfc0u) == 0u &&
         (g_model.status & 0x3fu) == 0u);
  assert(bcm2711_hdmi_l2_unmask(&one) == 0);
  assert(bcm2711_hdmi_l2_mask(&one) == 0);
  assert(bcm2711_hdmi_l2_stop(&one) == 0 && !one.active);
  assert(g_model.mask == 0xffffu);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_stop(&zero) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);
}

static void isolation_and_drift(void)
{
  struct bcm2711_hdmi_l2_s l2;
  struct bcm2711_hdmi_l2_session_s zero;
  struct bcm2711_hdmi_l2_session_s one;

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  memset(&one, 0, sizeof(one));
  reset(0xffffu, 0xffffffffu);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert((l2.current_mask & 0x3fu) == 0x3fu);
  g_model.mask &= ~0x1000u;
  assert(bcm2711_hdmi_l2_mask(&zero) == -EUCLEAN && l2.fault);
  g_model.mask |= 0x1000u;
  assert(bcm2711_hdmi_l2_recover_close(&zero) == 0 && !l2.fault);
  assert(g_model.mask == 0xffffu);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffu, 0xffffffffu);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  g_model.fail_after_write = true;
  assert(bcm2711_hdmi_l2_clear(&zero) == -EIO && l2.fault);
  g_model.fail_after_write = false;
  assert(bcm2711_hdmi_l2_recover_close(&zero) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  assert(bcm2711_hdmi_l2_unmask(&zero) == 0);
  g_model.fail_verify_after_write = true;
  assert(bcm2711_hdmi_l2_mask(&zero) == -EIO && l2.fault);
  assert(bcm2711_hdmi_l2_recover_close(&zero) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xffffu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == 0);
  g_model.mask &= ~0x1000u;
  assert(bcm2711_hdmi_l2_mask(&zero) == -EUCLEAN && l2.fault);
  g_model.mask |= 0x1000u;
  assert(bcm2711_hdmi_l2_recover_close(&zero) == 0);
  assert(bcm2711_hdmi_l2_uninitialize(&l2) == 0);
}

static void bad_initial_state_and_interrupt(void)
{
  struct bcm2711_hdmi_l2_s l2;
  struct bcm2711_hdmi_l2_session_s zero;

  memset(&l2, 0, sizeof(l2));
  memset(&zero, 0, sizeof(zero));
  reset(0xfffeu, 0u);
  assert(bcm2711_hdmi_l2_initialize(&l2, &g_ops) == 0);
  assert(bcm2711_hdmi_l2_acquire(&l2, &zero, 0u) == -EBUSY);
  assert(bcm2711_hdmi_l2_acquire(&l2, NULL, 0u) == -EINVAL);
}

int main(void)
{
  normal();
  isolation_and_drift();
  bad_initial_state_and_interrupt();
  puts("BCM2711 HDMI L2 tests passed.");
  return 0;
}
