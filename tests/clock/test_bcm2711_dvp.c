/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/clock/bcm2711_dvp.h"

struct model_s
{
  uint32_t reg;
  unsigned int reads;
  unsigned int writes;
  unsigned int barriers;
  int fail_read_at;
  int corrupt_read_at;
  bool fail_write;
  bool fail_after_write;
  bool fail_verify;
  bool fail_verify_after_write;
};

static struct model_s g_model;

static int mread(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &g_model && value != NULL && offset == 8u);
  g_model.reads++;
  if ((int)g_model.reads == g_model.fail_read_at)
    {
      return -EIO;
    }
  *value = g_model.reg;
  if (g_model.fail_verify)
    {
      g_model.fail_verify = false;
      return -EIO;
    }
  if ((int)g_model.reads == g_model.corrupt_read_at)
    {
      *value ^= 1u;
    }
  return 0;
}

static int mwrite(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &g_model && offset == 8u);
  g_model.writes++;
  if (g_model.fail_write)
    {
      return -EIO;
    }
  g_model.reg = value;
  if (g_model.fail_verify_after_write)
    {
      g_model.fail_verify = true;
      g_model.fail_verify_after_write = false;
    }
  return g_model.fail_after_write ? -EIO : 0;
}

static void mbarrier(void *context)
{
  assert(context == &g_model);
  g_model.barriers++;
}

static const struct bcm2711_dvp_ops_s g_ops =
{
  mread, mwrite, mbarrier, &g_model
};

static void reset(uint32_t value)
{
  memset(&g_model, 0, sizeof(g_model));
  g_model.reg = value;
  g_model.fail_read_at = -1;
  g_model.corrupt_read_at = -1;
}

static void normal(void)
{
  struct bcm2711_dvp_s dvp;
  struct bcm2711_dvp_lease_s zero, one;
  uint32_t base = UINT32_C(0xa0000000);

  memset(&dvp, 0, sizeof(dvp));
  memset(&zero, 0, sizeof(zero));
  memset(&one, 0, sizeof(one));
  reset(base);
  assert(bcm2711_dvp_initialize(NULL, &g_ops) == -EINVAL);
  assert(bcm2711_dvp_initialize(&dvp, NULL) == -EINVAL);
  assert(g_model.writes == 0 && g_model.barriers == 0);
  assert(bcm2711_dvp_initialize(&dvp, &g_ops) == 0);
  assert(dvp.original == base && dvp.current == base);
  assert(bcm2711_dvp_acquire(&dvp, &zero, 2u) == -EINVAL);
  assert(bcm2711_dvp_acquire(&dvp, &zero, 0u) == 0 && zero.enabled);
  assert(bcm2711_dvp_enable(&zero) == 0 && g_model.writes == 0);
  assert(bcm2711_dvp_disable(&zero) == 0 && g_model.reg == (base | 8u));
  assert(bcm2711_dvp_acquire(&dvp, &one, 0u) == -EBUSY);
  assert(bcm2711_dvp_acquire(&dvp, &one, 1u) == 0 && one.enabled);
  assert(bcm2711_dvp_disable(&one) == 0 && g_model.reg == (base | 0x18u));
  assert(bcm2711_dvp_restore(&zero) == 0 &&
         g_model.reg == (base | 0x10u));
  assert(bcm2711_dvp_restore(&one) == 0 && g_model.reg == base);
  assert(bcm2711_dvp_release(&one) == 0 && !one.active);
  assert(bcm2711_dvp_release(&zero) == 0 && !zero.active);
  assert(bcm2711_dvp_uninitialize(&dvp) == 0);
}

static void release_requires_restore(void)
{
  struct bcm2711_dvp_s dvp;
  struct bcm2711_dvp_lease_s zero;

  memset(&dvp, 0, sizeof(dvp));
  memset(&zero, 0, sizeof(zero));
  reset(0u);
  assert(bcm2711_dvp_initialize(&dvp, &g_ops) == 0);
  assert(bcm2711_dvp_acquire(&dvp, &zero, 0u) == 0);
  assert(bcm2711_dvp_disable(&zero) == 0);
  assert(bcm2711_dvp_release(&zero) == -EBUSY && zero.active);
  assert(bcm2711_dvp_restore(&zero) == 0);
  assert(bcm2711_dvp_release(&zero) == 0);
  assert(bcm2711_dvp_uninitialize(&dvp) == 0);
}

static void failures(void)
{
  struct bcm2711_dvp_s dvp;
  struct bcm2711_dvp_lease_s zero, one;

  memset(&dvp, 0, sizeof(dvp));
  memset(&zero, 0, sizeof(zero));
  memset(&one, 0, sizeof(one));
  reset(0u);
  assert(bcm2711_dvp_initialize(&dvp, &g_ops) == 0);
  assert(bcm2711_dvp_acquire(&dvp, &zero, 0u) == 0);
  g_model.fail_write = true;
  assert(bcm2711_dvp_disable(&zero) == -EIO && dvp.fault && zero.active);
  g_model.fail_write = false;
  assert(bcm2711_dvp_acquire(&dvp, &one, 1u) == -EUCLEAN);
  assert(bcm2711_dvp_recover_release(&zero) == 0 && !dvp.fault);
  assert(bcm2711_dvp_uninitialize(&dvp) == 0);

  memset(&dvp, 0, sizeof(dvp));
  memset(&zero, 0, sizeof(zero));
  reset(0u);
  assert(bcm2711_dvp_initialize(&dvp, &g_ops) == 0);
  assert(bcm2711_dvp_acquire(&dvp, &zero, 0u) == 0);
  g_model.fail_verify_after_write = true;
  assert(bcm2711_dvp_disable(&zero) == -EIO && dvp.fault && zero.active);
  assert(g_model.reg == 8u);
  assert(bcm2711_dvp_recover_release(&zero) == 0 && g_model.reg == 0u);
  assert(bcm2711_dvp_uninitialize(&dvp) == 0);

  memset(&dvp, 0, sizeof(dvp));
  memset(&zero, 0, sizeof(zero));
  memset(&one, 0, sizeof(one));
  reset(0u);
  assert(bcm2711_dvp_initialize(&dvp, &g_ops) == 0);
  assert(bcm2711_dvp_acquire(&dvp, &zero, 0u) == 0);
  assert(bcm2711_dvp_disable(&zero) == 0);
  g_model.reg ^= 2u;
  assert(bcm2711_dvp_recover_release(&zero) == -EUCLEAN && zero.active);
  g_model.reg ^= 2u;
  assert(bcm2711_dvp_recover_release(&zero) == 0);
  memset(&dvp, 0, sizeof(dvp));
  memset(&zero, 0, sizeof(zero));
  reset(0u);
  assert(bcm2711_dvp_initialize(&dvp, &g_ops) == 0);
  assert(bcm2711_dvp_acquire(&dvp, &zero, 0u) == 0);
  g_model.fail_verify_after_write = true;
  assert(bcm2711_dvp_disable(&zero) == -EIO && dvp.fault && zero.active);
  assert(g_model.reg == 8u);
  assert(bcm2711_dvp_recover_release(&zero) == 0 && g_model.reg == 0u);
  assert(bcm2711_dvp_uninitialize(&dvp) == 0);
}

int main(void)
{
  struct bcm2711_dvp_s dvp = {0};
  struct bcm2711_dvp_lease_s lease = {0};

  normal();
  release_requires_restore();
  failures();
  assert(bcm2711_dvp_reset_unavailable(NULL, 0u) == -ENODEV);
  memset(&dvp, 0, sizeof(dvp));
  reset(0u);
  assert(bcm2711_dvp_initialize(&dvp, &g_ops) == 0);
  assert(bcm2711_dvp_reset_unavailable(&dvp, 0u) == -ENOTSUP);
  (void)lease;
  puts("BCM2711 DVP controller tests passed.");
  return 0;
}
