/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "bsp/arm64/raspi4b/src/raspi4b_i2s_clock.h"

#define ENABLE (1u << 4)
#define BUSY (1u << 7)
#define CTL 0x98u
#define DIV 0x9cu

struct model_s
{
  uint32_t ctl, div;
  unsigned int writes, barriers, pending, fail_write, relaxes;
  bool persistent;
};

static struct model_s model;
static struct raspi4b_i2s_clock_s adapter;

void up_udelay(unsigned int us)
{
  (void)us;
  assert(0 && "the adapter test model supplies its own relax");
}

static int read_reg(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &model && value != NULL);
  *value = offset == CTL ? model.ctl : model.div;
  return 0;
}

static int write_reg(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &model);
  assert(model.writes == model.barriers);
  model.writes++;
  if (model.fail_write &&
      (model.writes == model.fail_write ||
       (model.persistent && model.writes >= model.fail_write)))
    {
      return -EIO;
    }
  assert((value & 0xff000000u) == 0x5a000000u);
  value &= 0xffffffu;
  if (offset == DIV)
    {
      assert((model.ctl & (ENABLE | BUSY)) == 0);
      model.div = value;
    }
  else
    {
      uint32_t old = model.ctl;
      model.ctl = value & ~(BUSY | (1u << 8));
      if (((old ^ value) & ENABLE) != 0)
        {
          model.pending = 2;
        }
    }
  return 0;
}

static void barrier(void *context)
{
  assert(context == &model && model.writes == model.barriers + 1);
  model.barriers++;
}

static void relax(void *context)
{
  assert(context == &model);
  model.relaxes++;
  if (model.pending && --model.pending == 0)
    {
      if (model.ctl & ENABLE)
        {
          model.ctl |= BUSY;
        }
      else
        {
          model.ctl &= ~BUSY;
        }
    }
}

static struct bcm2711_pcm_clock_ops_s ops =
  {read_reg, write_reg, barrier, relax, &model, NULL, NULL};

static void reset(void)
{
  memset(&model, 0, sizeof(model));
  memset(&adapter, 0, sizeof(adapter));
  model.ctl = 6;
  model.div = 0x3000;
}

int main(void)
{
  struct raspi4b_i2s_resources_s resources = {.clock_id = 31};
  struct raspi4b_i2s_resources_s wrong = {.clock_id = 30};
  struct raspi4b_i2s_platform_s platform = { 0 };
  uint32_t actual = 0;
  reset();
  assert(raspi4b_i2s_clock_platform(NULL, &platform) == -EINVAL);
  assert(raspi4b_i2s_clock_platform(&adapter, NULL) == -EINVAL);
  assert(raspi4b_i2s_clock_platform(&adapter, &platform) == 0);
  assert(platform.acquire == raspi4b_i2s_clock_acquire &&
         platform.set_rate == raspi4b_i2s_clock_set_rate &&
         platform.release == raspi4b_i2s_clock_release &&
         platform.context == &adapter);
  for (unsigned int i = 0; i < 4; i++)
    {
      struct bcm2711_pcm_clock_ops_s bad = ops;
      if (i == 0)
        bad.read = NULL;
      if (i == 1)
        bad.write = NULL;
      if (i == 2)
        bad.barrier = NULL;
      if (i == 3)
        bad.relax = NULL;
      assert(raspi4b_i2s_clock_configure(&adapter, 54000000, 1, &bad) ==
             -EINVAL);
      assert(!adapter.configured);
    }
  assert(raspi4b_i2s_clock_configure(NULL, 54000000, 1, &ops) == -EINVAL);
  assert(raspi4b_i2s_clock_configure(&adapter, 54000000, 1, NULL) ==
         -EINVAL);
  assert(raspi4b_i2s_clock_configure(&adapter, 0, 1, &ops) == -EINVAL);
  assert(raspi4b_i2s_clock_configure(&adapter, 54000000, 7, &ops) ==
         -EINVAL);
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == -ENODEV);
  assert(raspi4b_i2s_clock_set_rate(&adapter, 1536000, &actual) == -ENODEV);
  assert(raspi4b_i2s_clock_release(&adapter) == 0);

  assert(raspi4b_i2s_clock_configure(&adapter, 54000000, 1, &ops) == 0);
  assert(raspi4b_i2s_clock_configure(&adapter, 54000000, 1, &ops) == 0);
  assert(raspi4b_i2s_clock_acquire(NULL, &resources) == -EINVAL);
  assert(raspi4b_i2s_clock_acquire(&adapter, NULL) == -EINVAL);
  assert(raspi4b_i2s_clock_acquire(&adapter, &wrong) == -ENODEV);
  resources.clock_id = 0;
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == -ENODEV);
  resources.clock_id = 31;
  assert(!adapter.held && !model.writes);
  assert(platform.acquire(platform.context, &resources) == 0 &&
         adapter.held && adapter.pcm.identity == &adapter.pcm);
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == -EBUSY);
  assert(raspi4b_i2s_clock_configure(&adapter, 54000000, 1, &ops) ==
         -EBUSY);
  assert(platform.set_rate(platform.context, 1536000, NULL) == -EINVAL);
  assert(platform.set_rate(platform.context, 1536000, &actual) == 0);
  assert(actual == 1536000 && model.div == 144000 &&
         (model.ctl & (ENABLE | BUSY)) == (ENABLE | BUSY));
  assert(platform.release(platform.context) == 0 && !adapter.held &&
         adapter.pcm.identity == NULL && model.ctl == 6 &&
         model.div == 0x3000);

  static uint32_t cprman_regs[BCM2711_CPRMAN_MIN_SIZE / 4];
  static struct bcm2711_cprman_s provider;
  reset();
  memset(cprman_regs, 0, sizeof(cprman_regs));
  memset(&provider, 0, sizeof(provider));
  assert(bcm2711_cprman_initialize(&provider, cprman_regs,
                                   sizeof(cprman_regs), 54000000) == 0);
  assert(raspi4b_i2s_clock_configure_observed(&adapter, 54000000, 1, &ops,
                                               &provider) == 0);
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == 0);
  assert(raspi4b_i2s_clock_set_rate(&adapter, 1536000, &actual) == 0);
  assert(raspi4b_i2s_clock_release(&adapter) == 0);
  reset();
  assert(raspi4b_i2s_clock_configure_observed(&adapter, 54000001, 1, &ops,
                                               &provider) == 0);
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == -EAGAIN);
  assert(!adapter.held && adapter.pcm.identity == NULL && model.writes == 0);
  assert(raspi4b_i2s_clock_configure_observed(&adapter, 54000000, 1, NULL,
                                               &provider) == -EINVAL);
  reset();
  assert(raspi4b_i2s_clock_configure_observed(&adapter, 54000000, 1, &ops,
                                               NULL) == -EINVAL);
  reset();
  cprman_regs[0x1140 / 4] = (1u << 12) | 20u;
  cprman_regs[0x1540 / 4] = 2u;
  assert(raspi4b_i2s_clock_configure_observed(&adapter, 540000000, 6, &ops,
                                               &provider) == 0);
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == 0);
  assert(raspi4b_i2s_clock_set_rate(&adapter, 1536000, &actual) == 0 &&
         actual == 1536000);
  assert(raspi4b_i2s_clock_release(&adapter) == 0);
  assert(model.writes == model.barriers);

  /* An acquired but never-programmed clock must still be restored and
   * retired through release without writing a new divider.
   */
  reset();
  assert(raspi4b_i2s_clock_configure(&adapter, 54000000, 1, &ops) == 0);
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == 0);
  assert(raspi4b_i2s_clock_release(&adapter) == 0 && !adapter.held &&
         model.writes == model.barriers && model.ctl == 6 &&
         model.div == 0x3000);

  /* The same object is reusable after a fully confirmed release. */
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == 0);
  assert(raspi4b_i2s_clock_set_rate(&adapter, 2304000, &actual) == 0 &&
         actual == 2304000 && model.div == 96000);
  assert(raspi4b_i2s_clock_release(&adapter) == 0 && model.ctl == 6);

  reset();
  assert(raspi4b_i2s_clock_configure(&adapter, 750000000, 6, &ops) == 0);
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == 0);
  assert(raspi4b_i2s_clock_set_rate(&adapter, 1536000, &actual) == 0 &&
         actual == 1536000 && model.div == 2000000);
  assert(raspi4b_i2s_clock_release(&adapter) == 0);

  reset();
  assert(raspi4b_i2s_clock_configure(&adapter, 54000000, 1, &ops) == 0);
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == 0);
  model.fail_write = 2;
  assert(raspi4b_i2s_clock_set_rate(&adapter, 1536000, &actual) == -EIO);
  assert(!adapter.pcm.fault && model.ctl == 6 && model.div == 0x3000);
  model.fail_write = 0;
  assert(raspi4b_i2s_clock_release(&adapter) == 0 && !adapter.held);

  reset();
  assert(raspi4b_i2s_clock_configure(&adapter, 54000000, 1, &ops) == 0);
  assert(raspi4b_i2s_clock_acquire(&adapter, &resources) == 0);
  model.fail_write = 2;
  model.persistent = true;
  assert(raspi4b_i2s_clock_set_rate(&adapter, 1536000, &actual) == -EUCLEAN);
  assert(adapter.pcm.fault);
  assert(raspi4b_i2s_clock_release(&adapter) == -EUCLEAN && adapter.held &&
         adapter.cleanup_error < 0);
  model.fail_write = 0;
  model.persistent = false;
  assert(raspi4b_i2s_clock_release(&adapter) == 0 && !adapter.held &&
         adapter.pcm.identity == NULL && model.ctl == 6 &&
         model.div == 0x3000);

  puts("I2S PCM clock adapter passed: bind, exact rate, serialized release, "
       "clean retry and fault retention.");
  return 0;
}
