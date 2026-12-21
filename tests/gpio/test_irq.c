/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "sinxos/libs/spinlock.h"
#include "drivers/gpio/bcm2711_gpio.h"
#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "drivers/gpio/bcm2711_gpio_irq.h"

#define REGISTER_END 0x90u
#define REGISTER_WORDS (REGISTER_END / sizeof(uint32_t))

static uint32_t g_regs[REGISTER_WORDS];
static uint32_t g_original[REGISTER_WORDS];
static unsigned int g_operations;
static unsigned int g_fail_at;
static unsigned int g_write_at;
static unsigned int g_write_calls;
static unsigned int g_drop_write_at;
static bool g_persistent_write_failure;
static bool g_interrupt;
static bool g_locked;
static unsigned int g_callbacks;
static unsigned int g_last_pin;
static bool g_last_high;
static void *g_last_argument;
static unsigned int g_pin_order[8];

bool up_interrupt_context(void)
{
  return g_interrupt;
}

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock == &g_bcm2711_gpio_lock && !g_locked);
  g_locked = true;
  return 42;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock == &g_bcm2711_gpio_lock && flags == 42 && g_locked);
  g_locked = false;
}

static bool step(void)
{
  g_operations++;
  return g_fail_at != 0 && g_operations == g_fail_at;
}

static int io_read(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == (void *)0x1234 && value != NULL &&
         (offset & 3u) == 0 && offset < REGISTER_END);
  if (step())
    {
      return -EIO;
    }
  *value = g_regs[offset / sizeof(uint32_t)];
  return 0;
}

static int io_write(void *context, unsigned int offset, uint32_t value)
{
  assert(context == (void *)0x1234 && (offset & 3u) == 0 &&
         offset < REGISTER_END);
  g_write_calls++;
  bool fail = step() || (g_write_at != 0 && g_write_calls == g_write_at) ||
              g_persistent_write_failure;
  if (!(g_drop_write_at != 0 && g_write_calls == g_drop_write_at))
    {
      if (offset == 0x40 || offset == 0x44)
        {
          g_regs[offset / sizeof(uint32_t)] &= ~value;
        }
      else
        {
          g_regs[offset / sizeof(uint32_t)] = value;
        }
    }
  return fail ? -EIO : 0;
}

static void io_barrier(void *context)
{
  assert(context == (void *)0x1234 && g_locked);
}

static void callback(void *argument, unsigned int pin, bool high)
{
  g_callbacks++;
  g_last_pin = pin;
  g_last_high = high;
  g_last_argument = argument;
  if (g_callbacks <= sizeof(g_pin_order) / sizeof(g_pin_order[0]))
    {
      g_pin_order[g_callbacks - 1u] = pin;
    }
}

static void reset(void)
{
  g_operations = 0;
  g_fail_at = 0;
  g_write_at = 0;
  g_write_calls = 0;
  g_drop_write_at = 0;
  g_persistent_write_failure = false;
  g_interrupt = false;
  g_locked = false;
  g_callbacks = 0;
  g_last_pin = 0;
  g_last_high = false;
  g_last_argument = NULL;
  memset(g_pin_order, 0, sizeof(g_pin_order));
}

static void reset_registers(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_regs[0x4c / 4] = 1u << 30;
  g_regs[0x58 / 4] = 1u << 31;
  g_regs[0x64 / 4] = 1u << 29;
  g_regs[0x70 / 4] = 1u << 28;
  g_regs[0x7c / 4] = 1u << 27;
  g_regs[0x88 / 4] = 1u << 26;
  g_regs[0x50 / 4] = 1u << 0;
  g_regs[0x5c / 4] = 1u << 1;
  g_regs[0x68 / 4] = 1u << 2;
  g_regs[0x74 / 4] = 1u << 3;
  g_regs[0x80 / 4] = 1u << 4;
  g_regs[0x8c / 4] = 1u << 5;
  memcpy(g_original, g_regs, sizeof(g_regs));
}

static void initialize(struct bcm2711_gpio_irq_s *irq,
                       struct bcm2711_gpio_s *gpio,
                       struct bcm2711_gpio_irq_io_s *io)
{
  memset(irq, 0, sizeof(*irq));
  reset();
  reset_registers();
  memset(gpio, 0, sizeof(*gpio));
  gpio->base = g_regs;
  gpio->size = REGISTER_END;
  *io = (struct bcm2711_gpio_irq_io_s)
    { io_read, io_write, io_barrier, (void *)0x1234 };
  assert(bcm2711_gpio_irq_initialize(irq, gpio, io) == 0);
}

static void expected_trigger(unsigned int pin, bool rising, bool falling,
                             bool asynchronous)
{
  unsigned int bank = pin / 32u;
  uint32_t bit = 1u << (pin % 32u);
  assert(((g_regs[0x4c / 4 + bank] & bit) != 0) ==
         (rising && !asynchronous));
  assert(((g_regs[0x58 / 4 + bank] & bit) != 0) ==
         (falling && !asynchronous));
  assert((g_regs[0x64 / 4 + bank] & bit) == 0);
  assert((g_regs[0x70 / 4 + bank] & bit) == 0);
  assert(((g_regs[0x7c / 4 + bank] & bit) != 0) ==
         (rising && asynchronous));
  assert(((g_regs[0x88 / 4 + bank] & bit) != 0) ==
         (falling && asynchronous));
}

static void assert_original_triggers(void)
{
  static const unsigned int offsets[6] =
    { 0x4c, 0x58, 0x64, 0x70, 0x7c, 0x88 };
  for (unsigned int row = 0; row < 6; row++)
    {
      assert(g_regs[offsets[row] / 4] == g_original[offsets[row] / 4]);
      assert(g_regs[offsets[row] / 4 + 1] ==
             g_original[offsets[row] / 4 + 1]);
    }
}

static void test_initialize(void)
{
  struct bcm2711_gpio_s gpio;
  struct bcm2711_gpio_irq_io_s io;
  struct bcm2711_gpio_irq_s irq;
  initialize(&irq, &gpio, &io);
  assert(irq.ready && irq.identity == &irq && g_operations == 12);
  assert(bcm2711_gpio_irq_initialize(&irq, &gpio, &io) == -EBUSY);
  struct bcm2711_gpio_irq_s bad;
  memset(&bad, 0, sizeof(bad));
  struct bcm2711_gpio_irq_io_s no_read = io;
  no_read.read = NULL;
  assert(bcm2711_gpio_irq_initialize(&bad, &gpio, &no_read) == -EINVAL);
  assert(bcm2711_gpio_irq_initialize(NULL, &gpio, &io) == -EINVAL);
  assert(bcm2711_gpio_irq_initialize(&bad, NULL, &io) == -EINVAL);
  assert(bcm2711_gpio_irq_initialize(&bad, &gpio, NULL) == -EINVAL);
  assert(memcmp(g_regs, g_original, sizeof(g_regs)) == 0);
  assert(bcm2711_gpio_irq_uninitialize(&irq) == 0 && !irq.ready);
}

static void test_attach_and_triggers(void)
{
  struct bcm2711_gpio_s gpio;
  struct bcm2711_gpio_irq_io_s io;
  struct bcm2711_gpio_irq_s irq;
  initialize(&irq, &gpio, &io);
  gpio.claimed = (UINT64_C(1) << 2) | (UINT64_C(1) << 3) |
                 (UINT64_C(1) << 4) | (UINT64_C(1) << 7) |
                 (UINT64_C(1) << 32);
  gpio.reserved = UINT64_C(1) << 5;
  g_regs[0x40 / 4] = 1u << 2;

  assert(bcm2711_gpio_irq_attach(&irq, 6, BCM2711_GPIO_IRQ_RISING,
                                 callback, (void *)0x106) == -EPERM);
  assert(bcm2711_gpio_irq_attach(&irq, 58, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -EINVAL);
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_NONE,
                                 callback, NULL) == -EINVAL);
  assert(bcm2711_gpio_irq_attach(&irq, 2,
                                 (enum bcm2711_gpio_irq_trigger_e)99,
                                 callback, NULL) == -EINVAL);
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_RISING,
                                 NULL, NULL) == -EINVAL);
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, (void *)0x102) == 0);
  expected_trigger(2, true, false, false);
  assert((g_regs[0x40 / 4] & (1u << 2)) == 0);
  assert(irq.active[0] == (1u << 2));
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_FALLING,
                                 callback, NULL) == -EBUSY);
  assert(bcm2711_gpio_irq_attach(&irq, 3, BCM2711_GPIO_IRQ_FALLING,
                                 callback, (void *)0x103) == 0);
  expected_trigger(3, false, true, false);
  assert(bcm2711_gpio_irq_attach(&irq, 4, BCM2711_GPIO_IRQ_BOTH,
                                 callback, (void *)0x104) == 0);
  expected_trigger(4, true, true, false);
  assert(bcm2711_gpio_irq_attach(&irq, 5, BCM2711_GPIO_IRQ_ASYNC_RISING,
                                 callback, (void *)0x105) == 0);
  expected_trigger(5, true, false, true);
  assert(bcm2711_gpio_irq_attach(&irq, 7, BCM2711_GPIO_IRQ_ASYNC_FALLING,
                                 callback, (void *)0x107) == 0);
  expected_trigger(7, false, true, true);
  assert(bcm2711_gpio_irq_detach(&irq, 58) == -EINVAL);
  assert(bcm2711_gpio_irq_detach(&irq, 7) == 0);
  expected_trigger(7, false, false, false);
  assert((irq.active[0] & (1u << 7)) == 0);
  assert(bcm2711_gpio_irq_detach(&irq, 7) == -ENOENT);
  assert(bcm2711_gpio_irq_attach(&irq, 32, BCM2711_GPIO_IRQ_ASYNC_BOTH,
                                 callback, (void *)0x132) == 0);
  expected_trigger(32, true, true, true);
  assert(irq.active[1] == 1u);
  assert((g_regs[0x50 / 4] & ~1u) == (g_original[0x50 / 4] & ~1u));
  assert((g_regs[0x8c / 4] & ~1u) == (g_original[0x8c / 4] & ~1u));
  assert(bcm2711_gpio_irq_uninitialize(&irq) == -EBUSY);
  g_interrupt = true;
  assert(bcm2711_gpio_irq_attach(&irq, 6, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -EPERM);
  assert(bcm2711_gpio_irq_detach(&irq, 3) == -EPERM);
  g_interrupt = false;
  while (irq.active[0] != 0)
    {
      for (unsigned int pin = 0; pin < 32; pin++)
        {
          if ((irq.active[0] & (1u << pin)) != 0)
            {
              assert(bcm2711_gpio_irq_detach(&irq, pin) == 0);
            }
        }
    }
  assert(bcm2711_gpio_irq_detach(&irq, 32) == 0);
  assert_original_triggers();
  assert(bcm2711_gpio_irq_uninitialize(&irq) == 0);
}

static void test_dispatch(void)
{
  struct bcm2711_gpio_s gpio;
  struct bcm2711_gpio_irq_io_s io;
  struct bcm2711_gpio_irq_s irq;
  initialize(&irq, &gpio, &io);
  gpio.claimed = (UINT64_C(1) << 2) | (UINT64_C(1) << 3) |
                 (UINT64_C(1) << 32);
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_BOTH,
                                 callback, (void *)0x102) == 0);
  assert(bcm2711_gpio_irq_attach(&irq, 3, BCM2711_GPIO_IRQ_RISING,
                                 callback, (void *)0x103) == 0);
  assert(bcm2711_gpio_irq_attach(&irq, 32, BCM2711_GPIO_IRQ_FALLING,
                                 callback, (void *)0x132) == 0);
  g_regs[0x40 / 4] = (1u << 2) | (1u << 3) | (1u << 5);
  g_regs[0x34 / 4] = (1u << 2) | (1u << 5);
  assert(bcm2711_gpio_irq_dispatch(&irq, 0) == 0);
  assert(g_callbacks == 2 && g_pin_order[0] == 2 && g_pin_order[1] == 3);
  assert(g_last_pin == 3 && !g_last_high && g_last_argument == (void *)0x103);
  assert(g_regs[0x40 / 4] == (1u << 5));
  assert(bcm2711_gpio_irq_dispatch(&irq, 0) == 0 && g_callbacks == 2);
  g_regs[0x44 / 4] = 1u | (1u << 4);
  g_regs[0x38 / 4] = 1u;
  assert(bcm2711_gpio_irq_dispatch(&irq, 1) == 0);
  assert(g_callbacks == 3 && g_last_pin == 32 && g_last_high &&
         g_last_argument == (void *)0x132);
  assert(g_regs[0x44 / 4] == (1u << 4));
  assert(bcm2711_gpio_irq_dispatch(&irq, 2) == -EINVAL);

  g_fail_at = g_operations + 1;
  g_regs[0x40 / 4] = 1u << 2;
  assert(bcm2711_gpio_irq_dispatch(&irq, 0) == -EUCLEAN && irq.fault);
  assert(g_callbacks == 3);
  g_fail_at = 0;
  assert(bcm2711_gpio_irq_detach(&irq, 2) == -EUCLEAN);
  assert(bcm2711_gpio_irq_uninitialize(&irq) == -EUCLEAN);
  assert(bcm2711_gpio_irq_recover(&irq) == 0 && !irq.ready);
  assert_original_triggers();
}

static void test_configure_failures(void)
{
  struct bcm2711_gpio_s gpio;
  struct bcm2711_gpio_irq_io_s io;
  struct bcm2711_gpio_irq_s irq;
  initialize(&irq, &gpio, &io);
  gpio.claimed = UINT64_C(1) << 2;

  g_write_at = 1;
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -EIO);
  assert(!irq.fault && irq.callback[2] == NULL && irq.active[0] == 0);
  assert_original_triggers();
  g_write_at = 0;

  g_write_calls = 0;
  g_drop_write_at = 1;
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -EIO);
  assert(!irq.fault && irq.callback[2] == NULL);
  assert_original_triggers();
  g_drop_write_at = 0;

  g_fail_at = g_operations + 25;
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -EIO);
  assert(!irq.fault && irq.callback[2] == NULL);
  assert_original_triggers();
  g_fail_at = 0;

  g_persistent_write_failure = true;
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -EUCLEAN && irq.fault);
  g_persistent_write_failure = false;
  assert(bcm2711_gpio_irq_recover(&irq) == 0);
  assert_original_triggers();

  initialize(&irq, &gpio, &io);
  gpio.claimed = UINT64_C(1) << 2;
  g_fail_at = g_operations + 1;
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -EUCLEAN && irq.fault);
  g_fail_at = 0;
  assert(bcm2711_gpio_irq_recover(&irq) == 0);
  assert_original_triggers();

  assert(bcm2711_gpio_irq_detach(&irq, 2) == -ENODEV);
}

static void test_unhandled_query(void)
{
  struct bcm2711_gpio_s gpio;
  struct bcm2711_gpio_irq_io_s io;
  struct bcm2711_gpio_irq_s irq;
  bool unhandled = false;
  initialize(&irq, &gpio, &io);
  assert(bcm2711_gpio_irq_unhandled(&irq, 0, &unhandled) == 0 && unhandled);
  assert(bcm2711_gpio_irq_unhandled(&irq, 0, NULL) == -EINVAL);
  assert(bcm2711_gpio_irq_unhandled(&irq, 2, &unhandled) == -EINVAL);

  memset(&irq, 0, sizeof(irq));
  reset();
  memset(g_regs, 0, sizeof(g_regs));
  memcpy(g_original, g_regs, sizeof(g_regs));
  memset(&gpio, 0, sizeof(gpio));
  gpio.base = g_regs;
  gpio.size = REGISTER_END;
  io = (struct bcm2711_gpio_irq_io_s)
    { io_read, io_write, io_barrier, (void *)0x1234 };
  assert(bcm2711_gpio_irq_initialize(&irq, &gpio, &io) == 0);
  gpio.claimed = (UINT64_C(1) << 2) | (UINT64_C(1) << 5);
  assert(bcm2711_gpio_irq_unhandled(&irq, 0, &unhandled) == 0 && !unhandled);
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == 0);
  assert(bcm2711_gpio_irq_unhandled(&irq, 0, &unhandled) == 0 && !unhandled);
  g_regs[0x40 / 4] = 1u << 2;
  assert(bcm2711_gpio_irq_unhandled(&irq, 0, &unhandled) == 0 && !unhandled);
  g_regs[0x40 / 4] = 1u << 5;
  assert(bcm2711_gpio_irq_unhandled(&irq, 0, &unhandled) == 0 && unhandled);
  assert(g_regs[0x40 / 4] == (1u << 5));
  g_regs[0x40 / 4] = 0;
  g_regs[0x64 / 4] = 1u << 5;
  assert(bcm2711_gpio_irq_unhandled(&irq, 0, &unhandled) == 0 && unhandled);
  g_regs[0x64 / 4] = 0;
  g_regs[0x7c / 4] = 1u << 5;
  assert(bcm2711_gpio_irq_unhandled(&irq, 0, &unhandled) == 0 && unhandled);
  g_regs[0x7c / 4] = 0;

  unhandled = false;
  g_fail_at = g_operations + 1;
  assert(bcm2711_gpio_irq_unhandled(&irq, 0, &unhandled) == -EUCLEAN);
  assert(irq.fault && !unhandled);
  g_fail_at = 0;
  assert(bcm2711_gpio_irq_unhandled(&irq, 0, &unhandled) == -EUCLEAN);
  assert(!unhandled);
  assert(bcm2711_gpio_irq_recover(&irq) == 0);
}

static void test_uninitialize_and_recover(void)
{
  struct bcm2711_gpio_s gpio;
  struct bcm2711_gpio_irq_io_s io;
  struct bcm2711_gpio_irq_s irq;
  initialize(&irq, &gpio, &io);
  gpio.claimed = UINT64_C(1) << 2;
  assert(bcm2711_gpio_irq_recover(&irq) == -EINVAL);
  assert(bcm2711_gpio_irq_attach(&irq, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == 0);
  assert(bcm2711_gpio_irq_uninitialize(&irq) == -EBUSY);
  assert(bcm2711_gpio_irq_detach(&irq, 2) == 0);
  g_persistent_write_failure = true;
  assert(bcm2711_gpio_irq_uninitialize(&irq) == -EUCLEAN && irq.fault);
  g_persistent_write_failure = false;
  assert(bcm2711_gpio_irq_recover(&irq) == 0 && !irq.ready);
  assert_original_triggers();
  g_interrupt = true;
  assert(bcm2711_gpio_irq_uninitialize(&irq) == -EPERM);
  assert(bcm2711_gpio_irq_recover(&irq) == -EPERM);
  g_interrupt = false;

  initialize(&irq, &gpio, &io);
  assert(bcm2711_gpio_irq_uninitialize(&irq) == 0 && !irq.ready);
  assert(bcm2711_gpio_irq_uninitialize(&irq) == -ENODEV);
}

int main(void)
{
  test_initialize();
  test_attach_and_triggers();
  test_dispatch();
  test_configure_failures();
  test_unhandled_query();
  test_uninitialize_and_recover();
  puts("BCM2711 GPIO IRQ core tests passed.");
  return 0;
}
