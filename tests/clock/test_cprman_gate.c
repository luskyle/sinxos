/****************************************************************************
 * tests/clock/test_cprman_gate.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/clock/bcm2711_cprman.h"

#define ENABLE (1u << 4)
#define GATE   (1u << 6)
#define BUSY   (1u << 7)
#define FRAC   (1u << 9)

enum fault_e
{
  NONE, READ_ERROR, WRITE_BEFORE, WRITE_AFTER, DROP, PARTIAL
};

struct model_s
{
  uint32_t regs[BCM2711_CPRMAN_MIN_SIZE / 4];
  unsigned int ctl;
  unsigned int div;
  unsigned int accesses;
  unsigned int writes;
  unsigned int barriers;
  unsigned int pending;
  unsigned int relaxes;
  unsigned int fault_at;
  unsigned int hit;
  enum fault_e mode;
  bool persistent;
  bool starting;
  bool stuck;
  bool dirty;
  bool dirty_on_div;
  bool fail_running;
  bool parent_change;
  bool preflight_change;
};

static struct model_s model;
static struct bcm2711_cprman_s provider;
static unsigned int cases;

void up_udelay(unsigned int us)
{
  (void)us;
  assert(0 && "the MMIO device model supplies its own clock");
}

static bool trigger(bool write)
{
  model.accesses++;
  if (model.mode == NONE || model.accesses < model.fault_at ||
      (!model.persistent && model.accesses != model.fault_at) ||
      (write == (model.mode == READ_ERROR)))
    {
      return false;
    }
  model.hit++;
  return true;
}

static int read_reg(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &model && (offset == model.ctl || offset == model.div));
  if (trigger(false))
    {
      return -EIO;
    }
  if (model.fail_running && (model.regs[model.ctl / 4] & BUSY) != 0)
    {
      model.fail_running = false;
      model.stuck = true;
      return -EIO;
    }
  if (model.preflight_change && model.accesses == 3)
    {
      model.regs[model.ctl / 4] ^= 1;
    }
  *value = model.regs[offset / 4];
  return 0;
}

static int write_reg(void *context, unsigned int offset, uint32_t value)
{
  bool fault;
  assert(context == &model && (offset == model.ctl || offset == model.div));
  assert(model.writes == model.barriers);
  model.writes++;
  fault = trigger(true);
  if (fault && model.mode == WRITE_BEFORE)
    {
      return -EIO;
    }
  /* Real hardware ignores a write without the password. */
  if ((value & 0xff000000u) != 0x5a000000u ||
      (fault && model.mode == DROP))
    {
      return 0;
    }
  value &= 0xffffffu;
  if (fault && model.mode == PARTIAL)
    {
      value ^= offset == model.ctl ? 1u : 0x10u;
    }
  if (offset == model.div)
    {
      assert((model.regs[model.ctl / 4] & (ENABLE | BUSY)) == 0);
      model.regs[offset / 4] = value;
      if (model.dirty_on_div)
        {
          model.regs[model.ctl / 4] ^= 1u << 20;
          model.dirty_on_div = false;
        }
    }
  else
    {
      uint32_t old = model.regs[offset / 4];
      if ((old & BUSY) != 0)
        {
          /* A running gate may only be stopped, not reconfigured. */
          assert(((old ^ value) & ~(ENABLE | BUSY | (1u << 8))) == 0);
        }
      model.regs[offset / 4] =
        (value & ~(BUSY | (1u << 8))) | (old & BUSY);
      if (((old ^ value) & ENABLE) != 0)
        {
          model.pending = 2;
          model.starting = (value & ENABLE) != 0;
        }
      if (model.dirty)
        {
          model.regs[offset / 4] ^= 1u << 20;
          model.dirty = false;
        }
      if (model.parent_change && (value & ENABLE) != 0)
        {
          model.regs[0x1540 / 4] = 3;
          model.parent_change = false;
        }
    }
  return fault && model.mode == WRITE_AFTER ? -EIO : 0;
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
  assert(model.relaxes <= 30000); /* Includes one rollback attempt. */
  if (model.pending != 0 && !model.stuck && --model.pending == 0)
    {
      if (model.starting)
        {
          model.regs[model.ctl / 4] |= BUSY;
        }
      else
        {
          model.regs[model.ctl / 4] &= ~BUSY;
        }
    }
}

static struct bcm2711_cprman_gate_ops_s ops =
{
  .read = read_reg,
  .write = write_reg,
  .barrier = barrier,
  .relax = relax,
  .context = &model
};

static void reset(unsigned int ctl)
{
  memset(&model, 0, sizeof(model));
  memset(&provider, 0, sizeof(provider));
  model.ctl = ctl;
  model.div = ctl + 4;
  model.regs[ctl / 4] = 6;
  model.regs[(ctl + 4) / 4] = 0x3000;
  /* 1.08 GHz PLLD / 2 = 540 MHz, independent of the consumer divider. */
  model.regs[0x1140 / 4] = (1u << 12) | 20u;
  model.regs[0x1540 / 4] = 2;
  assert(bcm2711_cprman_initialize(&provider, model.regs,
                                  sizeof(model.regs), 54000000) == 0);
  assert(bcm2711_cprman_gate_ops(&provider, &ops) == 0);
}

static void restored(void)
{
  assert(!provider.fault);
  assert(model.regs[model.ctl / 4] == 6);
  assert(model.regs[model.div / 4] == 0x3000);
  assert(model.writes == model.barriers);
}

static void fault_sweep(void)
{
  unsigned int count;
  unsigned int at;
  unsigned int mode;
  unsigned int persistent;
  reset(0x1c0);
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == 0);
  assert(!provider.fault && model.relaxes == 2 && model.writes == 3);
  count = model.accesses;
  for (mode = READ_ERROR; mode <= PARTIAL; mode++)
    {
      for (persistent = 0; persistent < 2; persistent++)
        {
          for (at = 1; at <= count; at++)
            {
              int ret;
              unsigned int writes;
              reset(0x1c0);
              model.mode = mode;
              model.persistent = persistent;
              model.fault_at = at;
              ret = bcm2711_cprman_enable_clock(&provider, 28, 100000000);
              if (!model.hit)
                {
                  assert(ret == 0);
                  continue;
                }
              assert(ret < 0);
              if (provider.fault)
                {
                  writes = model.writes;
                  assert(bcm2711_cprman_enable_clock(&provider, 28,
                                                    100000000) == -EIO);
                  assert(bcm2711_cprman_initialize(&provider, model.regs,
                             sizeof(model.regs), 54000000) == -EBUSY);
                  assert(bcm2711_cprman_gate_ops(&provider, &ops) == -EBUSY);
                  assert(model.writes == writes);
                  model.mode = NONE;
                  assert(bcm2711_cprman_recover(&provider) == 0);
                }
              restored();
              cases++;
            }
        }
    }
}

static void boundaries(void)
{
  static const struct { unsigned int id; unsigned int ctl; } clocks[] =
  {
    {17, 0xe8}, {19, 0xf0}, {21, 0x38}, {22, 0x30}, {23, 0x28},
    {24, 0xf8}, {25, 0x88}, {26, 0x1a8}, {27, 0xe0}, {28, 0x1c0},
    {30, 0xa0}, {38, 0x70}, {39, 0x78}, {40, 0x80}, {42, 0xb0},
    {44, 0x68}, {45, 0x40}, {46, 0x48}, {51, 0x1d0}
  };
  struct bcm2711_cprman_clock_info_s info;
  struct bcm2711_cprman_s copied;
  unsigned int i;
  for (i = 0; i < sizeof(clocks) / sizeof(clocks[0]); i++)
    {
      reset(clocks[i].ctl);
      model.regs[model.ctl / 4] = 1; /* Fixed oscillator for all mux families. */
      assert(bcm2711_cprman_enable_clock(&provider, clocks[i].id,
                                        20000000) == 0);
      assert(bcm2711_cprman_get_clock(&provider, clocks[i].id, &info) == 0);
      assert(info.enabled && info.rate_hz > 0 && info.rate_hz <= 20000000);
      assert((info.ctl & (ENABLE | GATE | BUSY)) == (ENABLE | GATE | BUSY));
      cases++;
    }
  reset(0x70); /* MASH minimum divider is two, even at a loose ceiling. */
  model.regs[model.ctl / 4] = 1;
  assert(bcm2711_cprman_enable_clock(&provider, 38, 54000000) == 0);
  assert(bcm2711_cprman_get_clock(&provider, 38, &info) == 0);
  assert(info.rate_hz == 27000000 && (info.ctl & FRAC) == 0);

  reset(0x1c0);
  assert(bcm2711_cprman_enable_clock(&provider, 28, 1) == -ERANGE);
  assert(model.writes == 0);
  model.regs[model.ctl / 4] |= BUSY;
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == -EBUSY);
  model.regs[model.ctl / 4] = 1 | ENABLE | GATE | BUSY;
  model.regs[model.div / 4] = 0x1000;
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == 0);
  assert(bcm2711_cprman_enable_clock(&provider, 28, 10000000) == -ERANGE);
  model.regs[model.ctl / 4] &= ~BUSY;
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == -EIO);
  model.regs[model.ctl / 4] = 3 | ENABLE | BUSY;
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == -EIO);
  assert(model.writes == 0);
  copied = provider;
  assert(bcm2711_cprman_enable_clock(&copied, 28, 100000000) == -EINVAL);
  assert(bcm2711_cprman_recover(&copied) == -EINVAL);
  assert(bcm2711_cprman_gate_ops(&provider, NULL) == -EINVAL);
  assert(bcm2711_cprman_enable_clock(&provider, 20, 100000000) == -EPERM);
  assert(model.writes == 0);

  reset(0x1c0);
  model.preflight_change = true;
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == -EAGAIN);
  assert(!provider.fault && model.writes == 0);
  reset(0x1c0);
  model.parent_change = true;
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == -EAGAIN);
  restored();
  reset(0x1c0);
  model.stuck = true; /* ENABLE latches, but BUSY never rises. */
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == -ETIMEDOUT);
  restored();

  reset(0x1c0); /* A failed start must not restore DIV while BUSY sticks. */
  model.fail_running = true;
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == -EIO);
  assert(provider.fault && (model.regs[model.ctl / 4] & BUSY) != 0 &&
         model.regs[model.div / 4] != 0x3000);
  model.stuck = false;
  assert(bcm2711_cprman_recover(&provider) == 0);
  restored();

  reset(0x1c0);
  model.dirty = true; /* Unowned control field changed during a write. */
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == -EIO);
  assert(provider.fault && model.writes == 1);
  assert(bcm2711_cprman_recover(&provider) == -EUCLEAN);
  assert((model.regs[model.ctl / 4] & (1u << 20)) != 0);
  model.regs[model.ctl / 4] &= ~(1u << 20); /* Simulated owner audit/repair. */
  assert(bcm2711_cprman_recover(&provider) == 0);
  restored();

  reset(0x1c0); /* Check the other register between each write as well. */
  model.dirty_on_div = true;
  assert(bcm2711_cprman_enable_clock(&provider, 28, 100000000) == -EUCLEAN);
  assert(provider.fault && model.writes == 2);
  assert((model.regs[model.ctl / 4] & (1u << 20)) != 0);
  model.regs[model.ctl / 4] &= ~(1u << 20);
  assert(bcm2711_cprman_recover(&provider) == 0);
  restored();

  /* The observer must not saturate a too-wide PLL source into a smaller
   * plausible parent which could make an enabling divider too short.
   */
  memset(&provider, 0, sizeof(provider));
  assert(bcm2711_cprman_initialize(&provider, model.regs,
                                  sizeof(model.regs), UINT32_MAX) == 0);
  model.regs[0x1140 / 4] = (1u << 12) | 1023u;
  model.regs[0x1540 / 4] = 1;
  assert(bcm2711_cprman_get_clock(&provider, 28, &info) == 0);
  assert(info.parent_hz == 0 && info.rate_hz == 0);
}

int main(void)
{
  fault_sweep();
  boundaries();
  printf("CPRMAN gates: %u MMIO fault/clock cases, password, BUSY, divider "
         "bounds, rollback, quarantine and explicit recovery passed.\n", cases);
  return 0;
}
