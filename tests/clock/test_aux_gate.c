/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/clock/bcm2835_aux_gate.h"

struct model_s
{
  uint32_t reg;
  unsigned int reads, writes, barriers;
  int fail_read_at, corrupt_read_at;
  bool fail_write, fail_after_write;
};

static struct model_s model;

static int mread(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &model && value != NULL &&
         offset == BCM2835_AUX_GATE_REGISTER);
  model.reads++;
  if ((int)model.reads == model.fail_read_at)
    return -EIO;
  *value = model.reg;
  if ((int)model.reads == model.corrupt_read_at)
    *value ^= 4u;
  return 0;
}

static int mwrite(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &model && offset == BCM2835_AUX_GATE_REGISTER);
  model.writes++;
  if (model.fail_write)
    return -EIO;
  model.reg = value;
  if (model.fail_after_write)
    return -EIO;
  return 0;
}

static void mbarrier(void *context)
{
  assert(context == &model);
  model.barriers++;
}

static struct bcm2835_aux_gate_ops_s ops = {mread, mwrite, mbarrier, &model};

static void reset(uint32_t value)
{
  memset(&model, 0, sizeof(model));
  model.reg = value;
  model.fail_read_at = model.corrupt_read_at = -1;
}

static void initial(void *gate)
{
  memset(gate, 0, sizeof(struct bcm2835_aux_gate_s));
}

static void normal(void)
{
  const uint32_t base = 0xa0000006u;
  struct bcm2835_aux_gate_controller_s c;
  struct bcm2835_aux_gate_s g0, g1, g2;
  memset(&c, 0, sizeof(c)); initial(&g0); initial(&g1); initial(&g2);
  reset(base);
  assert(bcm2835_aux_gate_initialize(NULL, &ops) == -EINVAL);
  assert(bcm2835_aux_gate_initialize(&c, NULL) == -EINVAL);
  assert(model.writes == 0);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0 &&
         c.original == base && c.current == base);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == -EINVAL);
  assert(bcm2835_aux_gate_acquire(&c, NULL, 0) == -EINVAL);
  assert(bcm2835_aux_gate_acquire(&c, &g0, 3) == -EINVAL);
  assert(bcm2835_aux_gate_acquire(&c, &g0, 0) == 0 &&
         !g0.enabled && model.writes == 0);
  assert(bcm2835_aux_gate_acquire(&c, &g2, 0) == -EBUSY);
  assert(bcm2835_aux_gate_enable(&g0) == 0 && g0.enabled &&
         model.reg == base + 1u && model.writes == 1);
  assert(bcm2835_aux_gate_acquire(&c, &g1, 1) == 0 && g1.enabled);
  assert(bcm2835_aux_gate_disable(&g1) == 0 && !g1.enabled &&
         model.reg == ((base & ~2u) | 1u) && model.writes == 2);
  assert(bcm2835_aux_gate_restore(&g0) == 0 && model.reg == (base & ~2u));
  assert(bcm2835_aux_gate_release(&g0) == 0 && !g0.active);
  assert(bcm2835_aux_gate_restore(&g1) == 0 && model.reg == base);
  assert(bcm2835_aux_gate_acquire(&c, &g2, 2) == 0 && g2.enabled);
  unsigned int writes = model.writes;
  assert(bcm2835_aux_gate_enable(&g2) == 0 && model.writes == writes);
  assert(bcm2835_aux_gate_restore(&g2) == 0 && model.writes == writes);
  assert(bcm2835_aux_gate_release(&g1) == 0 &&
         bcm2835_aux_gate_release(&g2) == 0);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0 && c.identity == NULL);
  assert(model.barriers == model.reads + model.writes);
}

static void already_enabled(void)
{
  struct bcm2835_aux_gate_controller_s c;
  struct bcm2835_aux_gate_s gate;
  memset(&c, 0, sizeof(c)); initial(&gate); reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  assert(bcm2835_aux_gate_acquire(&c, &gate, 1) == 0 && gate.enabled);
  assert(bcm2835_aux_gate_enable(&gate) == 0 && model.writes == 0);
  assert(bcm2835_aux_gate_uninitialize(&c) == -EBUSY);
  assert(bcm2835_aux_gate_release(&gate) == 0);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0);

  reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  assert(bcm2835_aux_gate_acquire(&c, &gate, 0) == 0);
  assert(bcm2835_aux_gate_enable(&gate) == 0 && model.reg == 7);
  assert(bcm2835_aux_gate_release(&gate) == -EBUSY);
  assert(bcm2835_aux_gate_disable(&gate) == 0 && model.reg == 6);
  assert(bcm2835_aux_gate_restore(&gate) == 0 && model.writes == 2);
  assert(bcm2835_aux_gate_release(&gate) == 0);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0);
}

static void write_faults(void)
{
  struct bcm2835_aux_gate_controller_s c;
  struct bcm2835_aux_gate_s gate;

  memset(&c, 0, sizeof(c)); initial(&gate); reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  assert(bcm2835_aux_gate_acquire(&c, &gate, 0) == 0);
  model.fail_write = true;
  assert(bcm2835_aux_gate_enable(&gate) == -EIO && c.fault);
  model.fail_write = false;
  assert(bcm2835_aux_gate_recover_release(&gate) == 0 && !c.fault &&
         model.reg == 6);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0);

  memset(&c, 0, sizeof(c)); initial(&gate); reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  assert(bcm2835_aux_gate_acquire(&c, &gate, 0) == 0);
  model.fail_after_write = true;
  assert(bcm2835_aux_gate_enable(&gate) == -EIO && c.fault);
  model.fail_after_write = false;
  assert(model.reg == 7);
  assert(bcm2835_aux_gate_recover_release(&gate) == 0 && model.reg == 6);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0);

  memset(&c, 0, sizeof(c)); initial(&gate); reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  assert(bcm2835_aux_gate_acquire(&c, &gate, 0) == 0);
  model.corrupt_read_at = model.reads + 2;
  assert(bcm2835_aux_gate_enable(&gate) == -EUCLEAN && c.fault);
  assert(bcm2835_aux_gate_recover_release(&gate) == 0 && model.reg == 6);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0);

  memset(&c, 0, sizeof(c)); initial(&gate); reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  assert(bcm2835_aux_gate_acquire(&c, &gate, 0) == 0);
  model.fail_read_at = model.reads + 1;
  assert(bcm2835_aux_gate_enable(&gate) == -EIO && c.fault &&
         model.writes == 0);
  assert(bcm2835_aux_gate_recover_release(&gate) == 0);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0);
}

static void isolation(void)
{
  struct bcm2835_aux_gate_controller_s c;
  struct bcm2835_aux_gate_s g0, g1;
  memset(&c, 0, sizeof(c)); initial(&g0); initial(&g1); reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  assert(bcm2835_aux_gate_acquire(&c, &g0, 0) == 0);
  assert(bcm2835_aux_gate_acquire(&c, &g1, 1) == 0);
  model.fail_write = true;
  assert(bcm2835_aux_gate_enable(&g0) == -EIO && c.fault);
  model.fail_write = false;
  assert(bcm2835_aux_gate_recover_release(&g1) == -EUCLEAN && g1.active);
  assert(bcm2835_aux_gate_recover_release(&g0) == 0 && model.reg == 6);
  assert(!g0.active && g1.active && !c.fault);
  assert(bcm2835_aux_gate_restore(&g1) == 0 &&
         bcm2835_aux_gate_release(&g1) == 0);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0);

  memset(&c, 0, sizeof(c)); initial(&g0); reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  model.reg ^= 2u;
  assert(bcm2835_aux_gate_acquire(&c, &g0, 0) == -EUCLEAN && c.fault);
  assert(bcm2835_aux_gate_recover_release(&g0) == -EUCLEAN && g0.active);
  model.reg = 6;
  assert(bcm2835_aux_gate_recover_release(&g0) == 0 && !c.fault);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0);

  memset(&c, 0, sizeof(c)); initial(&g0); reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  model.fail_read_at = model.reads + 1;
  assert(bcm2835_aux_gate_acquire(&c, &g0, 0) == -EIO && g0.active &&
         c.fault);
  assert(bcm2835_aux_gate_recover_release(&g0) == 0);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0);

  memset(&c, 0, sizeof(c)); initial(&g0); reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  assert(bcm2835_aux_gate_acquire(&c, &g0, 0) == 0);
  assert(bcm2835_aux_gate_enable(&g0) == 0 && model.reg == 7);
  model.reg = 3;
  assert(bcm2835_aux_gate_restore(&g0) == -EUCLEAN && c.fault);
  assert(bcm2835_aux_gate_recover_release(&g0) == -EUCLEAN);
  model.reg = 7;
  assert(bcm2835_aux_gate_recover_release(&g0) == 0 && model.reg == 6);
  assert(bcm2835_aux_gate_uninitialize(&c) == 0);

  memset(&c, 0, sizeof(c)); initial(&g0); reset(6);
  assert(bcm2835_aux_gate_initialize(&c, &ops) == 0);
  assert(bcm2835_aux_gate_acquire(&c, &g0, 0) == 0);
  assert(bcm2835_aux_gate_enable(&g0) == 0);
  assert(bcm2835_aux_gate_uninitialize(&c) == -EBUSY);
  assert(bcm2835_aux_gate_restore(&g0) == 0 &&
         bcm2835_aux_gate_release(&g0) == 0 &&
         bcm2835_aux_gate_uninitialize(&c) == 0);
}

int main(void)
{
  normal();
  already_enabled();
  write_faults();
  isolation();
  puts("BCM2835 AUX gate tests passed.");
  return 0;
}
