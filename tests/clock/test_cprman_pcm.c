/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/clock/bcm2711_cprman.h"

#define ENABLE (1u << 4)
#define KILL   (1u << 5)
#define GATE   (1u << 6)
#define BUSY   (1u << 7)
#define FRAC   (1u << 9)
#define CTL 0x98u
#define DIV 0x9cu

enum fault_e
{
  NONE,
  BEFORE_EFFECT,
  AFTER_EFFECT,
  DROP,
  PARTIAL
};

struct model_s
{
  uint32_t ctl;
  uint32_t div;
  uint32_t parent_hz;
  unsigned int reads;
  unsigned int writes;
  unsigned int barriers;
  unsigned int pending;
  unsigned int relaxes;
  unsigned int fail_read_at;
  unsigned int fail_write_at;
  enum fault_e mode;
  bool fail_reads;
  bool persistent;
  bool starting;
  bool stuck;
  bool corrupt_next;
};

static struct model_s model;
static struct bcm2711_pcm_clock_s clock;
static unsigned int cases;

void up_udelay(unsigned int us)
{
  (void)us;
  assert(0 && "the PCM clock model supplies its own relax");
}

static int read_reg(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &model && value != NULL &&
         (offset == CTL || offset == DIV));
  model.reads++;
  if (model.fail_reads || model.fail_read_at == model.reads)
    {
      return -EIO;
    }
  *value = offset == CTL ? model.ctl : model.div;
  return 0;
}

static bool write_fault(void)
{
  return model.mode != NONE &&
         (model.fail_write_at == model.writes ||
          (model.persistent && model.writes >= model.fail_write_at));
}

static int write_reg(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &model && (offset == CTL || offset == DIV));
  assert(model.writes == model.barriers);
  model.writes++;
  bool fault = write_fault();
  if (fault && model.mode == BEFORE_EFFECT)
    {
      return -EIO;
    }
  if ((value & 0xff000000u) != 0x5a000000u)
    {
      return 0;
    }
  if (fault && model.mode == DROP)
    {
      return 0;
    }
  value &= 0xffffffu;
  if (model.corrupt_next || (fault && model.mode == PARTIAL))
    {
      value ^= offset == CTL ? 1u : 0x10u;
      model.corrupt_next = false;
    }
  if (offset == DIV)
    {
      assert((model.ctl & (ENABLE | BUSY)) == 0);
      model.div = value;
    }
  else
    {
      if ((model.ctl & BUSY) != 0)
        {
          assert(((model.ctl ^ value) &
                  ~(ENABLE | BUSY | (1u << 8))) == 0);
        }
      uint32_t old = model.ctl;
      model.ctl = (value & ~(BUSY | (1u << 8))) | (old & BUSY);
      if (((old ^ value) & ENABLE) != 0)
        {
          model.pending = 2;
          model.starting = (value & ENABLE) != 0;
        }
    }
  return fault && model.mode == AFTER_EFFECT ? -EIO : 0;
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
  assert(model.relaxes <= 100000);
  if (model.pending != 0 && !model.stuck && --model.pending == 0)
    {
      if (model.starting)
        {
          model.ctl |= BUSY;
        }
      else
        {
          model.ctl &= ~BUSY;
        }
    }
}

static uint32_t parent_hz(void *context)
{
  assert(context == &model);
  return model.parent_hz;
}

static struct bcm2711_pcm_clock_ops_s ops =
  {read_reg, write_reg, barrier, relax, &model, parent_hz, NULL};

static void reset(uint32_t ctl, uint32_t div)
{
  memset(&model, 0, sizeof(model));
  memset(&clock, 0, sizeof(clock));
  model.ctl = ctl;
  model.div = div;
  model.parent_hz = 54000000;
}

int main(void)
{
  uint32_t value;
  uint32_t actual;
  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_divider(0, 1536000, &value, &actual) == -EINVAL);
  assert(bcm2711_pcm_clock_divider(54000000, 0, &value, &actual) == -EINVAL);
  assert(bcm2711_pcm_clock_divider(54000000, 1536000, NULL, &actual) ==
         -EINVAL);
  assert(bcm2711_pcm_clock_divider(54000000, 1536000, &value, NULL) == -EINVAL);
  assert(bcm2711_pcm_clock_divider(54000000, 1536000, &value, &actual) == 0);
  assert(value == 144000 && actual == 1536000);
  assert(bcm2711_pcm_clock_divider(750000000, 1536000, &value, &actual) == 0);
  assert(value == 2000000 && actual == 1536000);
  assert(bcm2711_pcm_clock_divider(54000000, 2304000, &value, &actual) == 0);
  assert(value == 96000 && actual == 2304000);
  assert(bcm2711_pcm_clock_divider(750000000, 2304000, &value, &actual) ==
         -ERANGE);
  assert(bcm2711_pcm_clock_divider(54000000, 27000000, &value, &actual) == 0);
  assert(value == 8192 && actual == 27000000);
  assert(bcm2711_pcm_clock_divider(54000000, 27000001, &value, &actual) ==
         -ERANGE);
  assert(bcm2711_pcm_clock_divider(1, 1, &value, &actual) == -ERANGE);
  assert(bcm2711_pcm_clock_divider(0xfff001, 4096, &value, &actual) == -ERANGE);
  assert(bcm2711_pcm_clock_divider(54000000, 13184, &value, &actual) ==
         -ERANGE);
  assert(!model.writes);

  memset(&clock, 0xaa, sizeof(clock));
  struct bcm2711_pcm_clock_s unchanged = clock;
  assert(bcm2711_pcm_clock_initialize(NULL, &ops, 54000000, 1) == -EINVAL);
  assert(bcm2711_pcm_clock_initialize(&clock, NULL, 54000000, 1) == -EINVAL);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 0, 1) == -EINVAL);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 0) == -EINVAL);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 7) == -EINVAL);
  assert(!memcmp(&clock, &unchanged, sizeof(clock)));

  reset(6 | ENABLE, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == -EBUSY);
  reset(6 | BUSY, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == -EBUSY);
  reset(6 | KILL, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == -EBUSY);
  reset(6, 0);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == -EBUSY);

  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
  assert(!model.writes && !clock.active && !clock.fault && clock.ready);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == -EBUSY);
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, NULL) == -EINVAL);
  assert(bcm2711_pcm_clock_set_rate(&clock, 1537000, &actual) == -ERANGE);
  assert(!model.writes && !clock.fault);
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == 0);
  assert(actual == 1536000 && clock.active && !clock.fault);
  assert(model.ctl == (BUSY | ENABLE | GATE | FRAC | 1) &&
         model.div == 144000);
  assert(model.pending == 0 && (model.ctl & BUSY) != 0);
  assert(model.writes == 3 && model.writes == model.barriers);
  assert(bcm2711_pcm_clock_set_rate(&clock, 2304000, &actual) == -EBUSY);
  assert(bcm2711_pcm_clock_stop(&clock) == 0);
  assert(!clock.active && model.ctl == (GATE | FRAC | 1) &&
         !(model.ctl & BUSY));
  assert(bcm2711_pcm_clock_set_rate(&clock, 2304000, &actual) == 0);
  assert(actual == 2304000 && model.div == 96000 &&
         model.ctl == (BUSY | ENABLE | GATE | FRAC | 1));
  assert(bcm2711_pcm_clock_restore(&clock) == 0);
  assert(!clock.active && !clock.fault && model.ctl == 6 &&
         model.div == 0x3000);
  assert(bcm2711_pcm_clock_uninitialize(&clock) == 0);
  assert(!clock.identity && !clock.ready);
  assert(bcm2711_pcm_clock_uninitialize(&clock) == -ENODEV);

  reset(6, 0x3000);
  model.parent_hz = 750000000;
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 750000000, 6) == 0);
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == 0);
  assert(actual == 1536000 && model.div == 2000000);
  assert(model.ctl == (BUSY | ENABLE | GATE | FRAC | 6));
  assert(bcm2711_pcm_clock_restore(&clock) == 0);
  assert(model.ctl == 6 && model.div == 0x3000);

  /* Every of the three writes is exercised before/after effect, dropped,
   * and partially corrupted. A one-shot failure must restore originals.
   */
  for (unsigned int write = 1; write <= 3; write++)
    {
      for (enum fault_e mode = BEFORE_EFFECT; mode <= PARTIAL; mode++)
        {
          reset(6, 0x3000);
          assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
          model.fail_write_at = write;
          model.mode = mode;
          assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == -EIO);
          assert(!clock.fault && !clock.active && model.ctl == 6 &&
                 model.div == 0x3000 && model.writes == model.barriers);
          cases++;
        }
    }

  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
  model.fail_write_at = 2;
  model.persistent = true;
  model.mode = BEFORE_EFFECT;
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == -EUCLEAN);
  assert(clock.fault &&
         bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == -EUCLEAN);
  assert(bcm2711_pcm_clock_stop(&clock) == -EUCLEAN);
  assert(bcm2711_pcm_clock_restore(&clock) == -EUCLEAN);
  assert(bcm2711_pcm_clock_uninitialize(&clock) == -EUCLEAN);
  model.mode = NONE;
  model.persistent = false;
  assert(bcm2711_pcm_clock_recover(&clock) == 0);
  assert(!clock.fault && model.ctl == 6 && model.div == 0x3000);

  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
  model.ctl ^= 1u << 20;
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == -EUCLEAN);
  assert(clock.fault && model.writes == 0);
  assert(bcm2711_pcm_clock_recover(&clock) == 0);
  assert(model.ctl == 6 && model.div == 0x3000);

  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
  model.parent_hz = 54000001;
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == -EAGAIN);
  assert(clock.fault && model.writes == 0);
  model.parent_hz = 54000000;
  assert(bcm2711_pcm_clock_recover(&clock) == 0 && !clock.fault);

  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == 0);
  model.ctl ^= 1u << 20;
  assert(bcm2711_pcm_clock_stop(&clock) == -EUCLEAN && clock.fault);
  assert(bcm2711_pcm_clock_recover(&clock) == 0);
  assert(model.ctl == 6 && model.div == 0x3000);
  assert(bcm2711_pcm_clock_recover(&clock) == 0);

  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == 0);
  assert(bcm2711_pcm_clock_stop(&clock) == 0);
  model.ctl ^= 1u << 20;
  assert(bcm2711_pcm_clock_restore(&clock) == -EUCLEAN && clock.fault);
  assert(bcm2711_pcm_clock_recover(&clock) == 0);
  assert(model.ctl == 6 && model.div == 0x3000);

  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == 0);
  model.stuck = true;
  assert(bcm2711_pcm_clock_stop(&clock) == -EUCLEAN && clock.fault);
  model.stuck = false;
  assert(bcm2711_pcm_clock_recover(&clock) == 0);
  assert(model.ctl == 6 && model.div == 0x3000 && !clock.fault);

  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == 0);
  model.ctl ^= 1u << 20;
  assert(bcm2711_pcm_clock_restore(&clock) == -EUCLEAN && clock.fault);
  assert(bcm2711_pcm_clock_uninitialize(&clock) == -EUCLEAN);
  assert(bcm2711_pcm_clock_recover(&clock) == 0);
  assert(model.ctl == 6 && model.div == 0x3000);
  assert(bcm2711_pcm_clock_uninitialize(&clock) == 0);

  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
  model.corrupt_next = true;
  assert(bcm2711_pcm_clock_restore(&clock) == -EUCLEAN && clock.fault);
  model.corrupt_next = false;
  assert(bcm2711_pcm_clock_recover(&clock) == 0);
  model.ctl ^= 1u;
  assert(bcm2711_pcm_clock_uninitialize(&clock) == -EUCLEAN);

  reset(6, 0x3000);
  model.fail_reads = true;
  memset(&clock, 0, sizeof(clock));
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == -EIO);
  assert(!clock.identity && model.writes == 0);

  reset(6, 0x3000);
  assert(bcm2711_pcm_clock_initialize(&clock, &ops, 54000000, 1) == 0);
  model.fail_read_at = model.reads + 1;
  assert(bcm2711_pcm_clock_set_rate(&clock, 1536000, &actual) == -EIO);
  assert(clock.fault && model.writes == 0);
  model.fail_read_at = 0;
  assert(bcm2711_pcm_clock_recover(&clock) == 0);
  assert(!clock.fault && model.ctl == 6 && model.div == 0x3000);

  static uint32_t cprman_regs[BCM2711_CPRMAN_MIN_SIZE / 4];
  static struct bcm2711_cprman_s provider;
  memset(cprman_regs, 0, sizeof(cprman_regs));
  memset(&provider, 0, sizeof(provider));
  cprman_regs[0x1140 / 4] = (1u << 12) | 20u;
  cprman_regs[0x1540 / 4] = 2u;
  cprman_regs[CTL / 4] = 6u;
  cprman_regs[DIV / 4] = 144000u;
  assert(bcm2711_cprman_initialize(&provider, cprman_regs,
                                   sizeof(cprman_regs), 54000000) == 0);
  struct bcm2711_cprman_clock_info_s info;
  assert(bcm2711_cprman_get_clock(&provider, 31, &info) == 0);
  assert(!info.enabled && info.source == 6 && info.parent_hz == 540000000 &&
         info.rate_hz == 15360000);
  assert(bcm2711_cprman_enable_clock(&provider, 31, 100000000) == -ENOTSUP);
  assert(cprman_regs[CTL / 4] == 6 && cprman_regs[DIV / 4] == 144000);
  assert(bcm2711_cprman_pcm_parent_hz(&provider, 6, &actual) == 0 &&
         actual == 540000000);
  assert(bcm2711_cprman_pcm_parent_hz(&provider, 1, &actual) == 0 &&
         actual == 54000000);
  assert(bcm2711_cprman_pcm_parent_hz(&provider, 7, &actual) == -EINVAL);
  assert(bcm2711_cprman_pcm_parent_hz(&provider, 6, NULL) == -EINVAL);

  printf("BCM2711 PCM clock tests passed: exact divider, 12 fault cases, "
         "stop/restore/recovery and drift isolation.\n");
  return 0;
}
