/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <stdio.h>
#include <threads.h>

static uintptr_t last_address;
static uint32_t last_value;
static unsigned int reads;
static unsigned int writes;
static unsigned int errors;
static uint32_t register_value;
static bool expect_lock;
static _Thread_local bool lock_held;
static unsigned int acquisitions;
static bool concurrent;
static mtx_t mutex;

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock != NULL && !lock_held);
  assert(mtx_lock(&mutex) == thrd_success);
  lock_held = true;
  acquisitions++;
  return 42;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock != NULL && lock_held && flags == 42);
  lock_held = false;
  assert(mtx_unlock(&mutex) == thrd_success);
}

uint32_t getreg32(uintptr_t address)
{
  assert(!expect_lock || lock_held);
  last_address = address;
  reads++;
  if (concurrent)
    {
      thrd_yield();
    }

  return register_value;
}

void putreg32(uint32_t value, uintptr_t address)
{
  assert(!expect_lock || lock_held);
  last_address = address;
  last_value = value;
  writes++;
  if (concurrent)
    {
      register_value = value;
    }
}

void test_log_error(void)
{
  errors++;
}

static void reset(void)
{
  reads = 0;
  writes = 0;
  errors = 0;
  acquisitions = 0;
  expect_lock = false;
  assert(!lock_held);
  last_address = 0;
  last_value = 0;
}

static int set_priority(void *argument)
{
  int irq = *(int *)argument;

  for (int i = 0; i < 10000; i++)
    {
      assert(up_prioritize_irq(irq, irq == 0 ? 0x55 : 0xaa) == 0);
    }

  return 0;
}

int main(void)
{
  thrd_t first;
  thrd_t second;
  int irq0 = 0;
  int irq1 = 1;
  int result;

  assert(mtx_init(&mutex, mtx_plain) == thrd_success);
  register_value = 0x44332211;
  reset();
  assert(up_prioritize_irq(1, 256) == -EINVAL);
  assert(reads == 0 && writes == 0);
  assert(up_prioritize_irq(1, -1) == -EINVAL);
  assert(reads == 0 && writes == 0);
  assert(up_prioritize_irq(-1, 0) == -EINVAL);
  assert(up_prioritize_irq(NR_IRQS, 255) == -EINVAL);
  assert(reads == 0 && writes == 0);

  reset();
  up_affinity_irq(32, 0x100);
  assert(reads == 0 && writes == 0 && errors == 1);

  reset();
  arm64_gic_irq_set_priority(31, 256, 0);
  assert(reads == 0 && writes == 0 && errors == 1);
  reset();
  arm64_gic_irq_set_priority(NR_IRQS, 0, 0);
  assert(reads == 0 && writes == 0 && errors == 1);

  reset();
  expect_lock = true;
  assert(up_prioritize_irq(3, 0x80) == 0);
  assert(reads == 1 && writes == 1);
  assert(acquisitions == 1 && !lock_held);
  assert(last_address == CONFIG_GICD_BASE + 0x400);
  assert(last_value == 0x80332211);
  reset();
  assert(up_prioritize_irq(0, 0) == 0);
  assert(last_value == 0x44332200);
  reset();
  assert(up_prioritize_irq(0, 255) == 0);
  assert(last_value == 0x443322ff);

  register_value = 0x44332211;
  reset();
  expect_lock = true;
  up_affinity_irq(33, 2);
  assert(reads == 1 && writes == 1 && acquisitions == 1 && !lock_held);
  assert(last_address == CONFIG_GICD_BASE + 0x820);
  assert(last_value == 0x44330211);

  reset();
  up_enable_irq(31);
  assert(writes == 1 && last_address == CONFIG_GICD_BASE + 0x100);
  assert(last_value == 0x80000000u);
  reset();
  up_disable_irq(63);
  assert(writes == 1 && last_address == CONFIG_GICD_BASE + 0x184);
  assert(last_value == 0x80000000u);
  reset();
  up_trigger_irq(95, 0);
  assert(writes == 1 && last_address == CONFIG_GICD_BASE + 0x208);
  assert(last_value == 0x80000000u);

  reset();
  up_trigger_irq(2, 0xff);
  assert(writes == 1 && last_address == CONFIG_GICD_BASE + 0xf00);
#ifdef CONFIG_SMP
  assert(last_value == 0x00ff8002u);
  reset();
  up_trigger_irq(2, 0x100);
  assert(writes == 0 && errors == 1);
  reset();
  arm64_gic_raise_sgi(16, 1);
  assert(writes == 0 && errors == 1);
  reset();
  arm64_gic_raise_sgi(UINT32_MAX, 1);
  assert(writes == 0 && errors == 1);
  reset();
  arm64_gic_raise_sgi(2, 0xffff);
  assert(writes == 0 && errors == 1);
  reset();
  arm64_gic_raise_sgi(15, 0xff);
#  ifdef CONFIG_ARCH_TRUSTZONE_SECURE
  assert(writes == 1 && last_value == 0x00ff000fu);
#  else
  assert(writes == 1 && last_value == 0x00ff800fu);
#  endif
#else
  assert(last_value == 0x02008002u);
  reset();
  up_trigger_irq(2, 0x100);
  assert(writes == 1 && last_value == 0x02008002u);
#endif

  register_value = 0x55555555;
  reset();
  expect_lock = true;
  assert(arm64_gicv_irq_trigger(47, true) == 0);
  assert(reads == 1 && writes == 1 && acquisitions == 1 && !lock_held);
  assert(last_address == CONFIG_GICD_BASE + 0xc08);
  assert(last_value == 0xd5555555u);
  reset();
  arm64_gic_irq_set_priority(31, 0x80, IRQ_TYPE_EDGE);
  assert(reads == 2 && writes == 3 && acquisitions == 2 && !lock_held);
  assert(last_address == CONFIG_GICD_BASE + 0xc04);
  assert(last_value == 0xd5555555u);
#ifdef CONFIG_ARCH_TRUSTZONE_SECURE
  register_value = 0xffffffffu;
  reset();
  expect_lock = true;
  up_secure_irq(31, true);
  assert(reads == 1 && writes == 1 && acquisitions == 1 && !lock_held);
  assert(last_address == CONFIG_GICD_BASE + 0x80);
  assert(last_value == 0x7fffffffu);
#endif
  reset();
  register_value = 0;
  concurrent = true;
  expect_lock = true;
  assert(thrd_create(&first, set_priority, &irq0) == thrd_success);
  assert(thrd_create(&second, set_priority, &irq1) == thrd_success);
  assert(thrd_join(first, &result) == thrd_success && result == 0);
  assert(thrd_join(second, &result) == thrd_success && result == 0);
  assert(register_value == 0x0000aa55);
  assert(acquisitions == 20000);
  concurrent = false;
  mtx_destroy(&mutex);
  puts("GICv2 distributor tests passed.");
  return 0;
}
