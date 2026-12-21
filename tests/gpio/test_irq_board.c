/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/libs/spinlock.h"

#include "bsp/arm64/raspi4b/src/raspi4b_gpio_irq.h"
#include "bsp/arm64/raspi4b/src/raspi4b_gpio_event.h"
#include "drivers/gpio/bcm2711_gpio_internal.h"

#define GPIO_BYTES 0xb4u
#define GPIO_WORDS (GPIO_BYTES / sizeof(uint32_t))
#define GPIO_IRQ0 145
#define GPIO_IRQ1 146

struct irq_slot_s
{
  xcpt_t handler;
  void *argument;
  unsigned int enabled;
};

static unsigned char g_fdt[131072] __attribute__((aligned(8)));
static size_t g_fdt_size;
static uint32_t g_regs[GPIO_WORDS];
static uint32_t g_snapshot[GPIO_WORDS];
static struct bcm2711_gpio_s g_gpio;
static struct raspi4b_gpio_irq_s g_owner;
static struct raspi4b_gpio_irq_config_s g_config;
static struct irq_slot_s g_irq_slots[220];
static unsigned int g_io_operations;
static unsigned int g_io_fail_at;
static bool g_io_persistent_failure;
static bool g_require_detached_on_write;
static unsigned int g_close_write_violations;
static unsigned int g_detach_while_enabled;
static int g_attach_fail_irq;
static int g_attach_fail_error;
static int g_detach_fail_irq;
static int g_detach_fail_error;
static unsigned int g_enables[2];
static unsigned int g_disables[2];
static bool g_interrupt;
static bool g_locked;
static unsigned int g_callbacks;
static unsigned int g_last_pin;
static bool g_last_high;
static void *g_last_argument;

static int other_handler(int irq, void *context, void *arg)
{
  (void)irq;
  (void)context;
  (void)arg;
  return 0;
}

static void callback(void *argument, unsigned int pin, bool high)
{
  g_callbacks++;
  g_last_pin = pin;
  g_last_high = high;
  g_last_argument = argument;
}

static unsigned int irq_index(int irq)
{
  assert(irq == GPIO_IRQ0 || irq == GPIO_IRQ1);
  return irq == GPIO_IRQ0 ? 0u : 1u;
}

int irq_attach_exclusive(int irq, xcpt_t handler, void *arg)
{
  assert(irq == GPIO_IRQ0 || irq == GPIO_IRQ1);
  if (handler == NULL)
    {
      return -EINVAL;
    }
  if (irq == g_attach_fail_irq)
    {
      return g_attach_fail_error;
    }
  if (g_irq_slots[irq].handler != NULL)
    {
      return -EBUSY;
    }
  g_irq_slots[irq].handler = handler;
  g_irq_slots[irq].argument = arg;
  g_irq_slots[irq].enabled = 0;
  return 0;
}

int irq_detach_exclusive(int irq, xcpt_t handler, void *arg)
{
  assert(irq == GPIO_IRQ0 || irq == GPIO_IRQ1);
  if (irq == g_detach_fail_irq)
    {
      return g_detach_fail_error;
    }
  if (handler == NULL || g_irq_slots[irq].handler != handler ||
      g_irq_slots[irq].argument != arg)
    {
      return -ENOENT;
    }
  if (g_irq_slots[irq].enabled)
    {
      g_detach_while_enabled++;
    }
  g_irq_slots[irq].handler = NULL;
  g_irq_slots[irq].argument = NULL;
  g_irq_slots[irq].enabled = 0;
  return 0;
}

void up_enable_irq(int irq)
{
  assert(g_irq_slots[irq].handler != NULL);
  g_irq_slots[irq].enabled = 1;
  g_enables[irq_index(irq)]++;
}

void up_disable_irq(int irq)
{
  assert(g_irq_slots[irq].handler != NULL);
  g_irq_slots[irq].enabled = 0;
  g_disables[irq_index(irq)]++;
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock == &g_bcm2711_gpio_lock && !g_locked);
  g_locked = true;
  return 7;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock == &g_bcm2711_gpio_lock && flags == 7 && g_locked);
  g_locked = false;
}

static bool step(void)
{
  g_io_operations++;
  return g_io_persistent_failure ||
         (g_io_fail_at != 0 && g_io_operations == g_io_fail_at);
}

static int io_read(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &g_gpio && value != NULL && g_locked &&
         (offset & 3u) == 0 && offset <= GPIO_BYTES - 4u);
  if (step())
    {
      return -EIO;
    }
  *value = g_regs[offset / 4u];
  return 0;
}

static int io_write(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &g_gpio && g_locked && (offset & 3u) == 0 &&
         offset <= GPIO_BYTES - 4u);
  if (g_require_detached_on_write &&
      (g_irq_slots[GPIO_IRQ0].handler != NULL ||
       g_irq_slots[GPIO_IRQ1].handler != NULL))
    {
      g_close_write_violations++;
    }
  if (step())
    {
      return -EIO;
    }
  if (offset == 0x40 || offset == 0x44)
    {
      g_regs[offset / 4u] &= ~value;
    }
  else
    {
      g_regs[offset / 4u] = value;
    }
  return 0;
}

static void io_barrier(void *context)
{
  assert(context == &g_gpio && g_locked);
}

static void reset_environment(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  memcpy(g_snapshot, g_regs, sizeof(g_snapshot));
  g_gpio = (struct bcm2711_gpio_s)
    { .base = (volatile uint32_t *)(uintptr_t)0xfe200000u,
      .size = GPIO_BYTES };
  memset(&g_owner, 0, sizeof(g_owner));
  memset(g_irq_slots, 0, sizeof(g_irq_slots));
  g_config = (struct raspi4b_gpio_irq_config_s)
    {
      .fdt = g_fdt,
      .fdt_size = (unsigned int)g_fdt_size,
      .gpio = &g_gpio,
      .mmio_base = 0xfe200000u,
      .mmio_size = GPIO_BYTES,
      .io = { io_read, io_write, io_barrier, &g_gpio }
    };
  g_io_operations = 0;
  g_io_fail_at = 0;
  g_io_persistent_failure = false;
  g_require_detached_on_write = false;
  g_close_write_violations = 0;
  g_detach_while_enabled = 0;
  g_attach_fail_irq = 0;
  g_attach_fail_error = 0;
  g_detach_fail_irq = 0;
  g_detach_fail_error = 0;
  memset(g_enables, 0, sizeof(g_enables));
  memset(g_disables, 0, sizeof(g_disables));
  g_interrupt = false;
  g_locked = false;
  g_callbacks = 0;
  g_last_pin = 0;
  g_last_high = false;
  g_last_argument = NULL;
}

static int dispatch(int irq)
{
  assert(g_irq_slots[irq].handler != NULL && g_irq_slots[irq].enabled);
  g_interrupt = true;
  int ret = g_irq_slots[irq].handler(irq, (void *)0x55,
                                     g_irq_slots[irq].argument);
  g_interrupt = false;
  return ret;
}

static void assert_triggers_restored(void)
{
  static const unsigned int offsets[6] =
    { 0x4c, 0x58, 0x64, 0x70, 0x7c, 0x88 };
  for (unsigned int row = 0; row < 6; row++)
    {
      for (unsigned int bank = 0; bank < 2; bank++)
        {
          unsigned int word = offsets[row] / 4u + bank;
          assert(g_regs[word] == g_snapshot[word]);
        }
    }
}

static void test_mmio_io(void)
{
  struct bcm2711_gpio_irq_io_s io;
  uint32_t value;
  struct bcm2711_gpio_s gpio =
    { .base = g_regs, .size = 0x90u };
  assert(raspi4b_gpio_irq_mmio_io(NULL, &io) == -EINVAL);
  assert(raspi4b_gpio_irq_mmio_io(&gpio, NULL) == -EINVAL);
  assert(raspi4b_gpio_irq_mmio_io(&gpio, &io) == 0);
  assert(io.read != NULL && io.write != NULL && io.barrier != NULL &&
         io.context == &gpio);
  assert(io.write(io.context, 0x40, 0x12345678u) == 0);
  assert(g_regs[0x40 / 4] == 0x12345678u);
  assert(io.read(io.context, 0x40, &value) == 0 &&
         value == 0x12345678u);
  assert(io.read(io.context, 0x41, &value) == -EINVAL);
  assert(io.write(io.context, 0x90, 0) == -EINVAL);
  assert(io.write(io.context, 0x8c, 0) == 0);
  io.barrier(io.context);
  gpio.size = 0x90u - 1u;
  assert(raspi4b_gpio_irq_mmio_io(&gpio, &io) == -EINVAL);
}

static void test_validation(void)
{
  reset_environment();
  assert(raspi4b_gpio_irq_initialize(NULL, &g_config) == -EINVAL);
  assert(raspi4b_gpio_irq_initialize(&g_owner, NULL) == -EINVAL);
  g_config.gpio = NULL;
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == -EINVAL);
  reset_environment();
  g_config.io.read = NULL;
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == -EINVAL);
  reset_environment();
  g_config.mmio_base += 4;
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == -EINVAL);
  reset_environment();
  g_config.mmio_size = 0x8c;
  g_gpio.size = 0x8c;
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == -EINVAL);
  reset_environment();
  g_config.fdt_size = 8;
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) < 0);
  assert(g_irq_slots[GPIO_IRQ0].handler == NULL);
  assert(g_irq_slots[GPIO_IRQ1].handler == NULL);

  reset_environment();
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == -EBUSY);
  assert(raspi4b_gpio_irq_attach(NULL, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -ENODEV);
  assert(raspi4b_gpio_irq_detach(NULL, 2) == -ENODEV);
  assert(raspi4b_gpio_irq_close(NULL) == -ENODEV);
  assert(raspi4b_gpio_irq_recover_close(NULL) == -ENODEV);
  g_interrupt = true;
  assert(raspi4b_gpio_irq_attach(&g_owner, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -EPERM);
  assert(raspi4b_gpio_irq_detach(&g_owner, 2) == -EPERM);
  assert(raspi4b_gpio_irq_close(&g_owner) == -EPERM);
  assert(raspi4b_gpio_irq_recover_close(&g_owner) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_gpio_irq_close(&g_owner) == 0);
  assert(raspi4b_gpio_irq_close(&g_owner) == -ENODEV);
}

static void test_normal(void)
{
  reset_environment();
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  assert(g_owner.ready && g_owner.handlers == 3 && g_owner.enabled == 0);
  assert(g_irq_slots[GPIO_IRQ0].handler != NULL &&
         g_irq_slots[GPIO_IRQ1].handler != NULL);
  assert(!g_irq_slots[GPIO_IRQ0].enabled &&
         !g_irq_slots[GPIO_IRQ1].enabled);
  assert(g_enables[0] == 0 && g_enables[1] == 0);
  assert(memcmp(g_regs, g_snapshot, sizeof(g_regs)) == 0);

  assert(raspi4b_gpio_irq_attach(&g_owner, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, (void *)0x102) == -EPERM);
  assert(g_enables[0] == 0 && g_owner.enabled == 0);

  g_gpio.claimed = (UINT64_C(1) << 2) | (UINT64_C(1) << 3) |
                   (UINT64_C(1) << 32);
  assert(raspi4b_gpio_irq_attach(&g_owner, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, (void *)0x102) == 0);
  assert(g_irq_slots[GPIO_IRQ0].enabled && g_owner.enabled == 1);
  assert(g_irq_slots[GPIO_IRQ1].enabled == 0 && g_enables[1] == 0);

  g_regs[0x40 / 4] = 1u << 2;
  g_regs[0x34 / 4] = 1u << 2;
  assert(dispatch(GPIO_IRQ0) == 0);
  assert(g_callbacks == 1 && g_last_pin == 2 && g_last_high &&
         g_last_argument == (void *)0x102);
  assert(g_regs[0x40 / 4] == 0 && g_irq_slots[GPIO_IRQ0].enabled);
  g_regs[0x34 / 4] = 0;

  assert(raspi4b_gpio_irq_attach(&g_owner, 32, BCM2711_GPIO_IRQ_BOTH,
                                 callback, (void *)0x132) == 0);
  g_regs[0x44 / 4] = 1u;
  assert(dispatch(GPIO_IRQ1) == 0);
  assert(g_callbacks == 2 && g_last_pin == 32 && !g_last_high &&
         g_last_argument == (void *)0x132);

  assert(raspi4b_gpio_irq_close(&g_owner) == -EBUSY);
  assert(g_irq_slots[GPIO_IRQ0].enabled &&
         g_irq_slots[GPIO_IRQ1].enabled);
  assert(raspi4b_gpio_irq_detach(&g_owner, 2) == 0);
  assert(!g_irq_slots[GPIO_IRQ0].enabled && g_owner.enabled == 2);
  assert(raspi4b_gpio_irq_detach(&g_owner, 32) == 0);
  assert(!g_irq_slots[GPIO_IRQ1].enabled && g_owner.enabled == 0);
  assert(raspi4b_gpio_irq_detach(&g_owner, 2) == -ENOENT);

  g_require_detached_on_write = true;
  assert(raspi4b_gpio_irq_close(&g_owner) == 0);
  g_require_detached_on_write = false;
  assert(g_close_write_violations == 0);
  assert(g_detach_while_enabled == 0);
  assert(g_irq_slots[GPIO_IRQ0].handler == NULL &&
         g_irq_slots[GPIO_IRQ1].handler == NULL);
  assert(memcmp(g_regs, g_snapshot, sizeof(g_regs)) == 0);
  assert(g_owner.identity == NULL && g_owner.core.identity == NULL);
}

static void test_unhandled_admission(void)
{
  reset_environment();
  g_regs[0x4c / 4] = 1u << 6; /* Original rising trigger on unowned GPIO6. */
  g_regs[0x40 / 4] = 1u << 6;
  memcpy(g_snapshot, g_regs, sizeof(g_regs));
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  g_gpio.claimed = (UINT64_C(1) << 2) | (UINT64_C(1) << 6);

  assert(raspi4b_gpio_irq_attach(&g_owner, 2, BCM2711_GPIO_IRQ_BOTH,
                                 callback, NULL) == -EBUSY);
  assert(g_enables[0] == 0 && !g_irq_slots[GPIO_IRQ0].enabled);
  assert((g_regs[0x4c / 4] & (1u << 2)) == 0);
  assert((g_regs[0x4c / 4] & (1u << 6)) != 0);
  assert((g_regs[0x40 / 4] & (1u << 6)) != 0);

  assert(raspi4b_gpio_irq_attach(&g_owner, 6, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == 0);
  assert(g_irq_slots[GPIO_IRQ0].enabled && g_enables[0] == 1);
  assert((g_regs[0x40 / 4] & (1u << 6)) == 0);
  assert(raspi4b_gpio_irq_attach(&g_owner, 2, BCM2711_GPIO_IRQ_BOTH,
                                 callback, NULL) == 0);

  assert(raspi4b_gpio_irq_detach(&g_owner, 6) == -EBUSY);
  assert(g_irq_slots[GPIO_IRQ0].enabled && g_owner.core.callback[6] != NULL);
  assert(raspi4b_gpio_irq_detach(&g_owner, 2) == 0);
  assert(g_irq_slots[GPIO_IRQ0].enabled);
  assert(raspi4b_gpio_irq_detach(&g_owner, 6) == 0);
  assert(!g_irq_slots[GPIO_IRQ0].enabled);
  assert((g_regs[0x4c / 4] & (1u << 6)) != 0);
  assert(raspi4b_gpio_irq_close(&g_owner) == 0);

  reset_environment();
  g_regs[0x40 / 4] = 1u << 5;
  memcpy(g_snapshot, g_regs, sizeof(g_regs));
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  g_gpio.claimed = (UINT64_C(1) << 2) | (UINT64_C(1) << 5);
  assert(raspi4b_gpio_irq_attach(&g_owner, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -EBUSY);
  assert(g_enables[0] == 0 && g_regs[0x40 / 4] == (1u << 5));
  assert((g_regs[0x4c / 4] & (1u << 2)) == 0);
  assert(raspi4b_gpio_irq_attach(&g_owner, 5, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == 0);
  assert(g_regs[0x40 / 4] == 0 && g_irq_slots[GPIO_IRQ0].enabled);
  assert(raspi4b_gpio_irq_detach(&g_owner, 5) == 0);
  assert(raspi4b_gpio_irq_close(&g_owner) == 0);
}

static void test_conflicts_and_partial_init(void)
{
  reset_environment();
  g_irq_slots[GPIO_IRQ0].handler = other_handler;
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == -EBUSY);
  assert(g_irq_slots[GPIO_IRQ0].handler == other_handler);
  assert(g_irq_slots[GPIO_IRQ1].handler == NULL && g_owner.identity == NULL);

  reset_environment();
  g_irq_slots[GPIO_IRQ1].handler = other_handler;
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == -EBUSY);
  assert(g_irq_slots[GPIO_IRQ0].handler == NULL);
  assert(g_irq_slots[GPIO_IRQ1].handler == other_handler);
  assert(g_owner.identity == NULL);

  reset_environment();
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  struct raspi4b_gpio_irq_s second;
  memset(&second, 0, sizeof(second));
  assert(raspi4b_gpio_irq_initialize(&second, &g_config) == -EBUSY);
  assert(g_irq_slots[GPIO_IRQ0].argument == &g_owner &&
         g_irq_slots[GPIO_IRQ1].argument == &g_owner);
  assert(raspi4b_gpio_irq_close(&g_owner) == 0);

  reset_environment();
  g_irq_slots[GPIO_IRQ1].handler = other_handler;
  g_detach_fail_irq = GPIO_IRQ0;
  g_detach_fail_error = -EIO;
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == -EUCLEAN);
  assert(g_owner.identity == &g_owner && g_owner.fault && !g_owner.ready);
  assert(g_owner.handlers == 1 && g_irq_slots[GPIO_IRQ0].handler != NULL);
  g_detach_fail_irq = 0;
  assert(raspi4b_gpio_irq_recover_close(&g_owner) == 0);
  assert(g_irq_slots[GPIO_IRQ0].handler == NULL &&
         g_irq_slots[GPIO_IRQ1].handler == other_handler);
}

static void test_fault_recovery(void)
{
  reset_environment();
  g_gpio.claimed = (UINT64_C(1) << 2) | (UINT64_C(1) << 32);
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  assert(raspi4b_gpio_irq_attach(&g_owner, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, (void *)0x102) == 0);
  assert(raspi4b_gpio_irq_attach(&g_owner, 32, BCM2711_GPIO_IRQ_FALLING,
                                 callback, (void *)0x132) == 0);
  g_regs[0x40 / 4] = 1u << 2;
  g_io_fail_at = g_io_operations + 1;
  assert(dispatch(GPIO_IRQ0) == -EUCLEAN);
  g_io_fail_at = 0;
  assert(g_owner.fault && g_owner.core.fault);
  assert(!g_irq_slots[GPIO_IRQ0].enabled);
  assert(g_irq_slots[GPIO_IRQ1].enabled && g_callbacks == 0);
  assert(raspi4b_gpio_irq_attach(&g_owner, 3, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == -EUCLEAN);
  assert(raspi4b_gpio_irq_detach(&g_owner, 2) == -EUCLEAN);
  assert(raspi4b_gpio_irq_close(&g_owner) == -EUCLEAN);
  assert(g_irq_slots[GPIO_IRQ1].enabled);

  g_require_detached_on_write = true;
  assert(raspi4b_gpio_irq_recover_close(&g_owner) == 0);
  g_require_detached_on_write = false;
  assert(g_close_write_violations == 0);
  assert(g_detach_while_enabled == 0);
  assert(g_callbacks == 0);
  assert(!g_irq_slots[GPIO_IRQ0].enabled &&
         !g_irq_slots[GPIO_IRQ1].enabled);
  assert(g_irq_slots[GPIO_IRQ0].handler == NULL &&
         g_irq_slots[GPIO_IRQ1].handler == NULL);
  assert_triggers_restored();
  assert(g_owner.identity == NULL);
}

static void test_failed_cleanup(void)
{
  reset_environment();
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  assert(raspi4b_gpio_irq_close(&g_owner) == 0);

  reset_environment();
  g_gpio.claimed = UINT64_C(1) << 2;
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  assert(raspi4b_gpio_irq_attach(&g_owner, 2, BCM2711_GPIO_IRQ_RISING,
                                 callback, NULL) == 0);
  assert(raspi4b_gpio_irq_detach(&g_owner, 2) == 0);
  g_detach_fail_irq = GPIO_IRQ1;
  g_detach_fail_error = -EIO;
  assert(raspi4b_gpio_irq_close(&g_owner) == -EIO);
  assert(g_owner.identity == &g_owner && g_owner.fault);
  assert(g_owner.handlers == 2 && g_irq_slots[GPIO_IRQ0].handler == NULL);
  assert(!g_irq_slots[GPIO_IRQ1].enabled);
  g_detach_fail_irq = 0;
  assert(raspi4b_gpio_irq_recover_close(&g_owner) == 0);
  assert(g_irq_slots[GPIO_IRQ1].handler == NULL);
  assert(memcmp(g_regs, g_snapshot, sizeof(g_regs)) == 0);

  reset_environment();
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  g_io_persistent_failure = true;
  assert(raspi4b_gpio_irq_close(&g_owner) == -EUCLEAN);
  assert(g_owner.identity == &g_owner && g_owner.fault &&
         g_owner.core.fault);
  assert(g_irq_slots[GPIO_IRQ0].handler == NULL &&
         g_irq_slots[GPIO_IRQ1].handler == NULL);
  g_io_persistent_failure = false;
  assert(raspi4b_gpio_irq_recover_close(&g_owner) == 0);
  assert(memcmp(g_regs, g_snapshot, sizeof(g_regs)) == 0);
}

static void load_fixture(const char *path)
{
  FILE *file = fopen(path, "rb");
  assert(file != NULL);
  assert(fseek(file, 0, SEEK_END) == 0);
  long length = ftell(file);
  assert(length > 0 && (size_t)length <= sizeof(g_fdt));
  assert(fseek(file, 0, SEEK_SET) == 0);
  assert(fread(g_fdt, 1, (size_t)length, file) == (size_t)length);
  assert(fclose(file) == 0);
  g_fdt_size = (size_t)length;
}

static void test_event_queue(void)
{
  struct raspi4b_gpio_event_queue_s queue;
  struct raspi4b_gpio_event_s event;
  unsigned int pending;
  uint64_t dropped;
  uint64_t sequence;
  reset_environment();
  g_gpio.claimed = (UINT64_C(1) << 2) | (UINT64_C(1) << 3) |
                   (UINT64_C(1) << 32);
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  memset(&queue, 0, sizeof(queue));
  assert(raspi4b_gpio_event_initialize(NULL, &g_owner) == -EINVAL);
  assert(raspi4b_gpio_event_initialize(&queue, NULL) == -EINVAL);
  assert(raspi4b_gpio_event_initialize(&queue, &g_owner) == 0);
  assert(raspi4b_gpio_event_initialize(&queue, &g_owner) == -EBUSY);
  assert(raspi4b_gpio_event_status(&queue, &pending, &dropped, &sequence) == 0 &&
         pending == 0 && dropped == 0 && sequence == 0);
  assert(raspi4b_gpio_event_watch(&queue, 2, BCM2711_GPIO_IRQ_BOTH) == 0);
  assert(raspi4b_gpio_event_watch(&queue, 3, BCM2711_GPIO_IRQ_FALLING) == 0);
  assert(raspi4b_gpio_event_watch(&queue, 32, BCM2711_GPIO_IRQ_RISING) == 0);
  assert(raspi4b_gpio_event_watch(&queue, 2, BCM2711_GPIO_IRQ_RISING) ==
         -EBUSY);
  assert(raspi4b_gpio_event_watch(&queue, 4, BCM2711_GPIO_IRQ_RISING) ==
         -EPERM);

  g_regs[0x40 / 4] = (1u << 2) | (1u << 3);
  g_regs[0x34 / 4] = 1u << 2;
  assert(dispatch(GPIO_IRQ0) == 0);
  g_regs[0x44 / 4] = 1u;
  g_regs[0x38 / 4] = 1u;
  assert(dispatch(GPIO_IRQ1) == 0);
  assert(raspi4b_gpio_event_drain(&queue, &event) == 1 &&
         event.pin == 2 && event.high && event.sequence == 1);
  assert(raspi4b_gpio_event_drain(&queue, &event) == 1 &&
         event.pin == 3 && !event.high && event.sequence == 2);
  assert(raspi4b_gpio_event_drain(&queue, &event) == 1 &&
         event.pin == 32 && event.high && event.sequence == 3);
  assert(raspi4b_gpio_event_drain(&queue, &event) == 0);

  for (unsigned int i = 0; i < 33; i++)
    {
      g_regs[0x40 / 4] = 1u << 2;
      g_regs[0x34 / 4] = 1u << 2;
      assert(dispatch(GPIO_IRQ0) == 0);
    }
  assert(raspi4b_gpio_event_status(&queue, &pending, &dropped, &sequence) == 0 &&
         pending == 32 && dropped == 1 && sequence == 36);
  assert(raspi4b_gpio_event_drain(&queue, &event) == 1 &&
         event.sequence == 4);
  while (raspi4b_gpio_event_drain(&queue, &event) == 1)
    {
    }
  assert(raspi4b_gpio_event_unwatch(&queue, 3) == 0);
  assert(raspi4b_gpio_event_unwatch(&queue, 3) == -ENOENT);
  assert(raspi4b_gpio_event_drain(&queue, NULL) == -EINVAL);
  assert(raspi4b_gpio_event_status(NULL, &pending, &dropped, &sequence) ==
         -EINVAL);
  assert(raspi4b_gpio_event_close(&queue) == 0);
  assert(queue.identity == NULL && g_owner.ready &&
         g_owner.handlers == 3 && g_owner.enabled == 0);
  assert(raspi4b_gpio_event_close(&queue) == -ENODEV);
  assert(raspi4b_gpio_irq_close(&g_owner) == 0);

  /* A route fault prevents safe detach and keeps the remaining watch bits. */
  reset_environment();
  g_gpio.claimed = UINT64_C(1) << 2;
  assert(raspi4b_gpio_irq_initialize(&g_owner, &g_config) == 0);
  memset(&queue, 0, sizeof(queue));
  assert(raspi4b_gpio_event_initialize(&queue, &g_owner) == 0);
  assert(raspi4b_gpio_event_watch(&queue, 2, BCM2711_GPIO_IRQ_RISING) == 0);
  g_regs[0x40 / 4] = 1u << 2;
  g_io_fail_at = g_io_operations + 1;
  assert(dispatch(GPIO_IRQ0) == -EUCLEAN);
  g_io_fail_at = 0;
  assert(raspi4b_gpio_event_close(&queue) == -EUCLEAN);
  assert(queue.identity == &queue && (queue.watched[0] & (1u << 2)) != 0);
}

int main(int argc, char **argv)
{
  (void)argc;
  assert(argv[1] != NULL);
  load_fixture(argv[1]);
  test_mmio_io();
  test_validation();
  test_normal();
  test_unhandled_admission();
  test_conflicts_and_partial_init();
  test_fault_recovery();
  test_failed_cleanup();
  test_event_queue();
  puts("Raspberry Pi 4B GPIO IRQ lifecycle tests passed.");
  return 0;
}
