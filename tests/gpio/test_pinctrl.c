/****************************************************************************
 * tests/gpio/test_pinctrl.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "drivers/pinctrl/bcm2711_pinctrl.h"

#define WORDS (BCM2711_PINCTRL_SIZE / 4)
#define COUNT 5u

struct model_s
{
  uint32_t registers[WORDS];
  uint64_t latch;
  unsigned int operations;
  unsigned int fail_at;
  unsigned int writes;
  unsigned int barriers;
  unsigned int events[256];
  unsigned int event_count;
  bool persistent;
  bool after_write;
  bool drop_write;
  bool neighbor_change;
};

struct fixture_s
{
  struct model_s model;
  struct bcm2711_gpio_s gpio;
  struct bcm2711_pinctrl_s controller;
  struct bcm2711_pin_lease_s lease;
  struct bcm2711_pin_config_s original[COUNT];
  struct bcm2711_pin_config_s desired[COUNT];
  uint32_t registers[WORDS];
  uint64_t latch;
};

static bool locked;
static unsigned int locks;
static unsigned int unlocks;

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock == &g_bcm2711_gpio_lock && !locked);
  locked = true;
  locks++;
  return 42;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock == &g_bcm2711_gpio_lock && flags == 42 && locked);
  locked = false;
  unlocks++;
}

static bool failed(struct model_s *model)
{
  model->operations++;
  return model->fail_at != 0 &&
         (model->operations == model->fail_at ||
          (model->persistent && model->operations >= model->fail_at));
}

static unsigned int function(struct model_s *model, unsigned int pin)
{
  return (model->registers[pin / 10] >> ((pin % 10) * 3)) & 7;
}

static int model_read(void *context, unsigned int offset, uint32_t *value)
{
  struct model_s *model = context;
  unsigned int pin;
  assert(locked && value != NULL && offset % 4 == 0 &&
         offset < BCM2711_PINCTRL_SIZE);
  if (failed(model))
    {
      return -EIO;
    }

  if (offset == 0x34 || offset == 0x38)
    {
      *value = 0;
      for (pin = offset == 0x34 ? 0 : 32;
           pin < BCM2711_PIN_COUNT && pin < (offset == 0x34 ? 32u : 64u);
           pin++)
        {
          if (function(model, pin) == BCM2711_PIN_OUTPUT &&
              (model->latch & (UINT64_C(1) << pin)) != 0)
            {
              *value |= 1u << (pin % 32);
            }
        }
    }
  else
    {
      assert(offset < 0x18 || offset >= 0xe4);
      *value = model->registers[offset / 4];
    }
  return 0;
}

static int model_write(void *context, unsigned int offset, uint32_t value)
{
  struct model_s *model = context;
  bool fail;
  assert(locked && offset % 4 == 0 && offset < BCM2711_PINCTRL_SIZE);
  fail = failed(model);
  model->writes++;
  if (model->event_count < 256)
    {
      model->events[model->event_count++] = offset;
    }
  if (fail && !model->after_write)
    {
      return -EIO;
    }
  if (!(fail && model->drop_write))
    {
      if (offset == 0x1c || offset == 0x20)
        {
          model->latch |= (uint64_t)value << (offset == 0x1c ? 0 : 32);
        }
      else if (offset == 0x28 || offset == 0x2c)
        {
          model->latch &= ~((uint64_t)value << (offset == 0x28 ? 0 : 32));
        }
      else
        {
          assert(offset < 0x18 || offset >= 0xe4);
          model->registers[offset / 4] = value;
          if (model->neighbor_change && offset == 0xe4)
            {
              model->registers[offset / 4] ^= 1u; /* Unclaimed pin0 pull. */
              model->neighbor_change = false;
            }
        }
    }
  return fail && !model->drop_write ? -EIO : 0;
}

static void model_barrier(void *context)
{
  struct model_s *model = context;
  assert(locked);
  model->barriers++;
}

static void configure(struct model_s *model, unsigned int pin,
                      unsigned int mux, unsigned int pull)
{
  unsigned int shift = (pin % 10) * 3;
  unsigned int pshift = (pin % 16) * 2;
  model->registers[pin / 10] =
    (model->registers[pin / 10] & ~(7u << shift)) | (mux << shift);
  model->registers[(0xe4 / 4) + pin / 16] =
    (model->registers[(0xe4 / 4) + pin / 16] & ~(3u << pshift)) |
    (pull << pshift);
}

static void setup(struct fixture_s *f)
{
  const unsigned int pins[COUNT] = { 9, 10, 31, 32, 57 };
  struct bcm2711_pinctrl_ops_s ops =
  {
    .read = model_read, .write = model_write, .barrier = model_barrier,
    .context = &f->model
  };
  unsigned int i;
  memset(f, 0, sizeof(*f));
  f->gpio.base = f->model.registers;
  f->gpio.size = sizeof(f->model.registers);
  /* Nonzero adjacent/reserved fields catch whole-register clobbering. */
  for (i = 0; i < WORDS; i++)
    {
      f->model.registers[i] = 0x55555555;
    }
  f->model.latch = UINT64_C(0x155555555555555);
  for (i = 0; i < COUNT; i++)
    {
      struct bcm2711_pin_config_s *original = &f->original[i];
      original->pin = pins[i];
      original->state.function = i == 2 ? BCM2711_PIN_OUTPUT :
                                 i == 1 ? BCM2711_PIN_ALT0 : BCM2711_PIN_INPUT;
      original->state.pull = i % 3;
      original->state.latch_known = i != 4;
      original->state.latch_value =
        (f->model.latch & (UINT64_C(1) << pins[i])) != 0;
      configure(&f->model, pins[i], original->state.function,
                original->state.pull);
      f->desired[i] = *original;
      f->desired[i].state.function = i == 4 ? BCM2711_PIN_ALT5 :
                                            BCM2711_PIN_OUTPUT;
      f->desired[i].state.pull = (i + 1) % 3;
      f->desired[i].state.latch_value = !original->state.latch_value;
    }
  memcpy(f->registers, f->model.registers, sizeof(f->registers));
  f->latch = f->model.latch;
  assert(bcm2711_pinctrl_initialize(&f->controller, &f->gpio, &ops) == 0);
}

static void acquire(struct fixture_s *f)
{
  assert(bcm2711_pinctrl_acquire(&f->controller, &f->lease,
                                f->original, COUNT) == 0);
  assert(f->model.writes == 0 && f->lease.active && !f->lease.fault);
}

static void restored(struct fixture_s *f)
{
  assert(memcmp(f->registers, f->model.registers, sizeof(f->registers)) == 0);
  assert(f->model.latch == f->latch);
}

static void finish(struct fixture_s *f)
{
  assert(bcm2711_pinctrl_release(&f->lease) == 0);
  assert(f->gpio.claimed == 0 && !f->lease.active);
  assert(bcm2711_pinctrl_uninitialize(&f->controller) == 0);
  assert(f->gpio.pinctrl == NULL && f->model.writes == f->model.barriers);
}

static void normal(void)
{
  struct fixture_s f;
  struct bcm2711_pin_lease_s alias;
  struct bcm2711_pin_state_s state;
  struct bcm2711_pinctrl_s other = { 0 };
  unsigned int i;
  setup(&f);
  acquire(&f);
  alias = f.lease;
  assert(bcm2711_pinctrl_apply(&alias, f.desired, COUNT) == -ENOENT);
  assert(bcm2711_pinctrl_restore(&alias) == -ENOENT);
  assert(bcm2711_pinctrl_release(&alias) == -ENOENT);
  assert(bcm2711_pinctrl_initialize(&other, &f.gpio, &f.controller.ops)
         == -EBUSY);
  assert(bcm2711_pinctrl_initialize(&f.controller, &f.gpio, &f.controller.ops)
         == -EBUSY);
  assert(bcm2711_pinctrl_uninitialize(&f.controller) == -EBUSY);
  for (i = 0; i < COUNT; i++)
    {
      assert(bcm2711_gpio_output(&f.gpio, f.original[i].pin, true) == -EBUSY);
      assert(bcm2711_gpio_input(&f.gpio, f.original[i].pin) == -EBUSY);
      assert(bcm2711_gpio_write(&f.gpio, f.original[i].pin, true) == -EBUSY);
    }
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
  /* First output: preload, change pull, then enable output. */
  assert(f.model.events[0] == 0x1c && f.model.events[1] == 0xe4 &&
         f.model.events[2] == 0);
  for (i = 0; i < COUNT; i++)
    {
      assert(bcm2711_pinctrl_read(&f.controller, f.original[i].pin, &state)
             == 0);
      assert(state.function == f.desired[i].state.function &&
             state.pull == f.desired[i].state.pull && !state.latch_known);
    }
  assert(bcm2711_pinctrl_release(&f.lease) == -EBUSY);
  assert(bcm2711_pinctrl_restore(&f.lease) == 0);
  restored(&f);
  finish(&f);
}

static void invalid(void)
{
  struct fixture_s f;
  struct bcm2711_pin_config_s bad[COUNT];
  struct bcm2711_pin_state_s state;
  struct bcm2711_pin_lease_s second = { 0 };
  unsigned int writes;
  setup(&f);
  assert(bcm2711_pinctrl_read(NULL, 0, &state) == -EINVAL);
  assert(bcm2711_pinctrl_read(&f.controller, 58, &state) == -EINVAL);
  assert(bcm2711_pinctrl_read(&f.controller, 0, NULL) == -EINVAL);
  assert(bcm2711_pinctrl_release(NULL) == -ENOENT);
  assert(bcm2711_pinctrl_restore(NULL) == -ENOENT);
  assert(bcm2711_pinctrl_apply(NULL, NULL, 0) == -EINVAL);
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == -ENOENT);
  memcpy(bad, f.original, sizeof(bad));
  bad[1].pin = bad[0].pin;
  assert(bcm2711_pinctrl_acquire(&f.controller, &f.lease, bad, COUNT) == -EINVAL);
  bad[1] = f.original[1];
  bad[1].pin = 58;
  assert(bcm2711_pinctrl_acquire(&f.controller, &f.lease, bad, COUNT) == -EINVAL);
  bad[1] = f.original[1];
  bad[1].state.pull = 3;
  assert(bcm2711_pinctrl_acquire(&f.controller, &f.lease, bad, COUNT) == -EINVAL);
  bad[1] = f.original[1];
  bad[2].state.latch_known = false;
  assert(bcm2711_pinctrl_acquire(&f.controller, &f.lease, bad, COUNT) == -EINVAL);
  bad[2] = f.original[2];
  bad[2].state.latch_value = !bad[2].state.latch_value;
  assert(bcm2711_pinctrl_acquire(&f.controller, &f.lease, bad, COUNT) == -EUCLEAN);
  f.gpio.reserved = UINT64_C(1) << 57;
  assert(bcm2711_pinctrl_acquire(&f.controller, &f.lease,
                                f.original, COUNT) == -EBUSY);
  assert(bcm2711_gpio_output(&f.gpio, 57, true) == -EBUSY);
  assert(bcm2711_gpio_input(&f.gpio, 57) == -EBUSY);
  assert(bcm2711_gpio_write(&f.gpio, 57, true) == -EBUSY);
  f.gpio.reserved = 0;
  acquire(&f);
  assert(bcm2711_pinctrl_acquire(&f.controller, &second,
                                f.original, COUNT) == -EBUSY);
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, 0) == -EINVAL);
  /* Mismatched count must not access the one-element desired array. */
  assert(bcm2711_pinctrl_apply(&f.lease, &f.desired[0], 58) == -EINVAL);
  memcpy(bad, f.desired, sizeof(bad));
  bad[4].state.function = BCM2711_PIN_OUTPUT; /* original latch unknown */
  writes = f.model.writes;
  assert(bcm2711_pinctrl_apply(&f.lease, bad, COUNT) == -EINVAL);
  assert(f.model.writes == writes);
  configure(&f.model, 10, BCM2711_PIN_ALT2, 0);
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == -EUCLEAN);
  assert(f.lease.fault && f.model.writes == writes);
  assert(bcm2711_pinctrl_release(&f.lease) == -EUCLEAN);
  assert(bcm2711_gpio_input(&f.gpio, 10) == -EBUSY);
  assert(bcm2711_pinctrl_restore(&f.lease) == 0 && !f.lease.fault);
  restored(&f);
  configure(&f.model, 10, BCM2711_PIN_ALT0, 3); /* Reserved pull encoding. */
  writes = f.model.writes;
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == -EUCLEAN);
  assert(f.lease.fault && f.model.writes == writes);
  assert(bcm2711_pinctrl_release(&f.lease) == -EUCLEAN);
  configure(&f.model, 10, f.original[1].state.function,
             f.original[1].state.pull);
  assert(bcm2711_pinctrl_restore(&f.lease) == 0);
  restored(&f);
  finish(&f);
}

static void disjoint(void)
{
  struct fixture_s f;
  struct bcm2711_pin_lease_s second = { 0 };
  struct bcm2711_pin_config_s pin =
    { .pin = 8, .state = { .function = BCM2711_PIN_ALT1,
                          .pull = BCM2711_PIN_PULL_UP } };
  setup(&f);
  configure(&f.model, pin.pin, pin.state.function, pin.state.pull);
  memcpy(f.registers, f.model.registers, sizeof(f.registers));
  acquire(&f);
  assert(bcm2711_pinctrl_acquire(&f.controller, &second, &pin, 1) == 0);
  pin.state.function = BCM2711_PIN_ALT3;
  pin.state.pull = BCM2711_PIN_PULL_DOWN;
  assert(bcm2711_pinctrl_apply(&second, &pin, 1) == 0);
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
  assert(function(&f.model, 8) == BCM2711_PIN_ALT3);
  assert(bcm2711_pinctrl_restore(&f.lease) == 0);
  assert(function(&f.model, 8) == BCM2711_PIN_ALT3);
  assert(bcm2711_pinctrl_restore(&second) == 0);
  assert(bcm2711_pinctrl_release(&second) == 0);
  restored(&f);
  finish(&f);
}

static void latent_latch(void)
{
  struct fixture_s f;
  unsigned int i;
  setup(&f);
  acquire(&f);
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
  for (i = 0; i < COUNT; i++)
    {
      f.desired[i].state.function = f.original[i].state.function;
      f.desired[i].state.pull = f.original[i].state.pull;
    }
  /* Going back to INPUT/ALT preserves the preloaded latch until restore. */
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
  assert(bcm2711_pinctrl_release(&f.lease) == -EBUSY);
  assert(bcm2711_pinctrl_restore(&f.lease) == 0);
  restored(&f);
  finish(&f);
}

static void neighbor_change(void)
{
  struct fixture_s f;
  setup(&f);
  acquire(&f);
  f.model.neighbor_change = true;
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == -EUCLEAN);
  /* Automatic rollback only owns our pin group. It must not silently release
   * it or rewrite an unclaimed neighbor changed by another hardware agent.
   */
  assert(f.lease.fault && f.gpio.claimed == f.lease.mask);
  assert(bcm2711_pinctrl_release(&f.lease) == -EUCLEAN);
  assert(f.model.registers[0xe4 / 4] == (f.registers[0xe4 / 4] ^ 1u));
  f.model.registers[0xe4 / 4] ^= 1u; /* Owner checked/repaired external state. */
  assert(bcm2711_pinctrl_restore(&f.lease) == 0);
  restored(&f);
  finish(&f);
}

static unsigned int faults(void)
{
  struct fixture_s f;
  unsigned int acquire_ops;
  unsigned int apply_ops;
  unsigned int restore_ops;
  unsigned int release_ops;
  unsigned int n;
  unsigned int mode;
  unsigned int total = 0;
  setup(&f);
  acquire(&f);
  acquire_ops = f.model.operations;
  f.model.operations = 0;
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
  apply_ops = f.model.operations;
  f.model.operations = 0;
  assert(bcm2711_pinctrl_restore(&f.lease) == 0);
  restore_ops = f.model.operations;
  f.model.operations = 0;
  finish(&f);
  release_ops = f.model.operations;

  for (n = 1; n <= acquire_ops; n++)
    {
      setup(&f);
      f.model.fail_at = n;
      assert(bcm2711_pinctrl_acquire(&f.controller, &f.lease,
                                    f.original, COUNT) == -EIO);
      assert(!f.lease.active && f.gpio.claimed == 0 && f.model.writes == 0);
      restored(&f);
      assert(bcm2711_pinctrl_uninitialize(&f.controller) == 0);
      total++;
    }
  for (mode = 0; mode < 4; mode++)
    {
      for (n = 1; n <= apply_ops; n++)
        {
          int ret;
          setup(&f);
          acquire(&f);
          f.model.operations = 0;
          f.model.fail_at = n;
          f.model.after_write = mode != 0;
          f.model.drop_write = mode == 2;
          f.model.persistent = mode == 3;
          ret = bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT);
          /* A dropped preload can be idempotent if already correct. Any
           * successful operation still has to restore the complete snapshot.
           */
          assert(ret == 0 || ret == -EIO || ret == -EUCLEAN);
          assert(f.lease.active && f.gpio.claimed == f.lease.mask);
          if (ret == 0)
            {
              assert(mode == 2);
            }
          if (mode < 3 && ret < 0)
            {
              /* A one-shot fault must have rolled back before returning.
               * An explicit restore below must not hide a missing rollback.
               */
              assert(!f.lease.fault || ret == -EUCLEAN);
              restored(&f);
            }
          if (f.lease.fault)
            {
              assert(bcm2711_pinctrl_release(&f.lease) == -EUCLEAN);
              assert(bcm2711_gpio_output(&f.gpio, 9, true) == -EBUSY);
              assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT)
                     == -EUCLEAN);
            }
          f.model.fail_at = 0;
          assert(bcm2711_pinctrl_restore(&f.lease) == 0);
          restored(&f);
          finish(&f);
          total++;
        }
    }
  for (n = 1; n <= restore_ops; n++)
    {
      setup(&f);
      acquire(&f);
      assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
      f.model.operations = 0;
      f.model.fail_at = n;
      f.model.after_write = true;
      assert(bcm2711_pinctrl_restore(&f.lease) == -EUCLEAN);
      assert(f.lease.fault && f.gpio.claimed == f.lease.mask);
      assert(bcm2711_pinctrl_release(&f.lease) == -EUCLEAN);
      f.model.fail_at = 0;
      assert(bcm2711_pinctrl_restore(&f.lease) == 0);
      restored(&f);
      finish(&f);
      total++;
    }
  for (n = 1; n <= release_ops; n++)
    {
      setup(&f);
      acquire(&f);
      f.model.operations = 0;
      f.model.fail_at = n;
      assert(bcm2711_pinctrl_release(&f.lease) == -EIO);
      assert(f.lease.active && f.gpio.claimed == f.lease.mask);
      restored(&f);
      f.model.fail_at = 0;
      finish(&f);
      total++;
    }
  return total;
}

static void read_only_check(void)
{
  struct fixture_s f;
  struct bcm2711_pin_lease_s copy;
  unsigned int n;
  unsigned int i;
  setup(&f);
  acquire(&f);
  copy = f.lease;
  n = f.model.operations;
  assert(bcm2711_pinctrl_check(NULL) == -ENOENT);
  assert(bcm2711_pinctrl_check(&copy) == -ENOENT);
  assert(f.model.operations == n);
  assert(bcm2711_pinctrl_check(&f.lease) == 0 && f.model.writes == 0);
  n = f.model.operations - n;
  assert(n == COUNT * 2 + 1);
  for (i = 1; i <= n; i++)
    {
      /* Every read in a complete group check, including the output level. */
      f.model.operations = 0;
      f.model.fail_at = i;
      assert(bcm2711_pinctrl_check(&f.lease) == -EIO);
      assert(!f.lease.fault && f.lease.active && f.model.writes == 0);
    }
  f.model.fail_at = 0;
  configure(&f.model, f.original[1].pin, BCM2711_PIN_ALT5, 0);
  assert(bcm2711_pinctrl_check(&f.lease) == -EUCLEAN);
  assert(f.lease.active && f.lease.fault && f.model.writes == 0);
  assert(bcm2711_pinctrl_check(&f.lease) == -EUCLEAN);
  assert(bcm2711_pinctrl_restore(&f.lease) == 0);
  restored(&f);
  finish(&f);

  setup(&f);
  acquire(&f);
  f.model.latch ^= UINT64_C(1) << f.original[2].pin;
  assert(bcm2711_pinctrl_check(&f.lease) == -EUCLEAN && f.lease.fault);
  assert(bcm2711_pinctrl_restore(&f.lease) == 0);
  restored(&f);
  finish(&f);
  puts("Pinctrl lease checks: read errors, identity, external mux/output "
       "changes, retained ownership and explicit restoration passed.");
}

static unsigned int output_control(void)
{
  struct fixture_s f;
  struct bcm2711_pin_lease_s copy;
  unsigned int writes;
  unsigned int operations;
  unsigned int mode;
  unsigned int n;
  unsigned int total = 0;
  bool target;

  setup(&f);
  acquire(&f);
  copy = f.lease;
  assert(bcm2711_pinctrl_output(NULL, 9, true) == -ENOENT);
  assert(bcm2711_pinctrl_output(&copy, 9, true) == -ENOENT);
  assert(bcm2711_pinctrl_output(&f.lease, 8, true) == -EINVAL);
  assert(bcm2711_pinctrl_output(&f.lease, 9, true) == -ENOTSUP);
  assert(f.model.writes == 0);
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
  assert(bcm2711_pinctrl_output(&f.lease, 57, true) == -ENOTSUP);

  target = !f.desired[0].state.latch_value;
  writes = f.model.writes;
  f.model.event_count = 0;
  assert(bcm2711_pinctrl_output(&f.lease, 9, target) == 0);
  assert(f.model.writes == writes + 1 &&
         ((f.model.latch & (UINT64_C(1) << 9)) != 0) == target);
  assert(f.model.event_count == 1 &&
         f.model.events[0] == (target ? 0x1c : 0x28));
  assert(!f.lease.fault && f.lease.current[0].latch_value == target);
  writes = f.model.writes;
  assert(bcm2711_pinctrl_output(&f.lease, 9, target) == 0);
  assert(f.model.writes == writes); /* Verified no-op, no bank write. */

  /* Exercise the upper bit of bank0 and the first bit of bank1 with the
   * single-bit set/clear paths, without touching neighboring latch bits.
   */
  target = !f.desired[2].state.latch_value;
  uint64_t other = f.model.latch;
  assert(bcm2711_pinctrl_output(&f.lease, 31, target) == 0);
  assert(((f.model.latch ^ other) & ~(UINT64_C(1) << 31)) == 0);
  other = f.model.latch;
  target = !f.desired[3].state.latch_value;
  assert(bcm2711_pinctrl_output(&f.lease, 32, target) == 0);
  assert(((f.model.latch ^ other) & ~(UINT64_C(1) << 32)) == 0);
  assert(bcm2711_pinctrl_restore(&f.lease) == 0);
  restored(&f);
  finish(&f);

  /* External function changes are detected before any output write. */
  setup(&f);
  acquire(&f);
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
  writes = f.model.writes;
  configure(&f.model, 10, BCM2711_PIN_ALT2, 0);
  assert(bcm2711_pinctrl_output(&f.lease, 10, !f.desired[1].state.latch_value)
         == -EUCLEAN);
  assert(f.lease.fault && f.model.writes == writes);
  assert(bcm2711_pinctrl_restore(&f.lease) == 0 && !f.lease.fault);
  restored(&f);
  finish(&f);

  /* A leaked level change is detected before the atomic set/clear write. */
  setup(&f);
  acquire(&f);
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
  writes = f.model.writes;
  f.model.latch ^= UINT64_C(1) << 31;
  assert(bcm2711_pinctrl_output(&f.lease, 31, f.desired[2].state.latch_value)
         == -EUCLEAN);
  assert(f.lease.fault && f.model.writes == writes);
  assert(bcm2711_pinctrl_restore(&f.lease) == 0 && !f.lease.fault);
  restored(&f);
  finish(&f);

  setup(&f);
  acquire(&f);
  assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
  f.model.operations = 0;
  target = !f.desired[0].state.latch_value;
  assert(bcm2711_pinctrl_output(&f.lease, 9, target) == 0);
  operations = f.model.operations;
  assert(bcm2711_pinctrl_restore(&f.lease) == 0);
  finish(&f);

  for (mode = 0; mode < 4; mode++)
    {
      for (n = 1; n <= operations; n++)
        {
          int ret;
          setup(&f);
          acquire(&f);
          assert(bcm2711_pinctrl_apply(&f.lease, f.desired, COUNT) == 0);
          writes = f.model.writes;
          f.model.operations = 0;
          f.model.fail_at = n;
          f.model.after_write = mode != 0;
          f.model.drop_write = mode == 2;
          f.model.persistent = mode == 3;
          ret = bcm2711_pinctrl_output(&f.lease, 9, target);
          assert(ret == -EIO || ret == -EUCLEAN);
          assert(f.lease.active && f.gpio.claimed == f.lease.mask);
          if (ret == -EIO)
            {
              assert(!f.lease.fault && f.model.writes == writes);
            }
          else
            {
              assert(f.lease.fault);
              assert(bcm2711_pinctrl_output(&f.lease, 9, target)
                     == -EUCLEAN);
              assert(bcm2711_pinctrl_release(&f.lease) == -EUCLEAN);
            }
          f.model.fail_at = 0;
          f.model.after_write = false;
          f.model.drop_write = false;
          f.model.persistent = false;
          assert(bcm2711_pinctrl_restore(&f.lease) == 0);
          restored(&f);
          finish(&f);
          total++;
        }
    }
  puts("Pinctrl leased outputs: atomic single-bit set/clear, no-op, bank "
       "boundaries, drift detection and retained write faults passed.");
  return total;
}

int main(void)
{
  unsigned int boundaries;
  unsigned int output_faults;
  normal();
  invalid();
  disjoint();
  latent_latch();
  neighbor_change();
  read_only_check();
  boundaries = faults();
  output_faults = output_control();
  assert(locks == unlocks && !locked);
  printf("BCM2711 pinctrl: %u group and %u leased-output MMIO fault cases, "
         "ownership, bank boundaries, shared fields and latch recovery passed.\n",
         boundaries, output_faults);
  return 0;
}
