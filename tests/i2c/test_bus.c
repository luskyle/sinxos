/****************************************************************************
 * tests/i2c/test_bus.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <stdlib.h>
#include <libfdt.h>

#include "bsc_model.h"
#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "bsp/arm64/raspi4b/src/raspi4b_i2c_bus.h"

#define PIN_WORDS (BCM2711_PINCTRL_SIZE / 4)
#define PIN_MASK (UINT64_C(3) << 2)

struct fixture_s
{
  struct model_s bsc;
  struct bcm2711_bsc_ops_s hal;
  struct bcm2711_gpio_s gpio;
  struct bcm2711_pinctrl_s pinctrl;
  struct raspi4b_i2c_bus_s bus;
  struct raspi4b_i2c_bus_config_s config;
  struct raspi4b_i2c_clock_range_s range;
  uint32_t pin_regs[PIN_WORDS];
  uint32_t original[PIN_WORDS];
  uint32_t latch;
  uint32_t original_latch;
  unsigned int operations;
  unsigned int fail_at;
  unsigned int pin_writes;
  unsigned int acquired;
  unsigned int released;
  bool platform_held;
  bool locked;
  bool persistent;
  bool after_write;
  bool drop_write;
  bool pin_readonly;
  bool positive_release;
  bool injected;
};

static struct fixture_s *current;
static void *blob;
static unsigned int blob_size;
static unsigned int fault_cases;
static unsigned int resets;

static bool step(struct fixture_s *f)
{
  f->operations++;
  if (f->fail_at != 0 &&
      (f->operations == f->fail_at ||
       (f->persistent && f->operations >= f->fail_at)))
    {
      f->injected = true;
      return true;
    }
  return false;
}

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock == &g_bcm2711_gpio_lock && !current->locked);
  current->locked = true;
  return 42;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock == &g_bcm2711_gpio_lock && flags == 42 && current->locked);
  current->locked = false;
}

int nxmutex_init(mutex_t *mutex)
{
  assert(!mutex->initialized);
  if (step(current))
    {
      return -EIO;
    }
  mutex->initialized = true;
  return 0;
}

int nxmutex_timedlock(mutex_t *mutex, unsigned int milliseconds)
{
  assert(mutex->initialized && milliseconds == 100);
  if (step(current) || mutex->held)
    {
      return -ETIMEDOUT;
    }
  mutex->held = true;
  return 0;
}

int nxmutex_unlock(mutex_t *mutex)
{
  assert(mutex->initialized && mutex->held);
  if (step(current))
    {
      return -EIO; /* Match the OS: a failed unlock retains the holder. */
    }
  mutex->held = false;
  return 0;
}

int nxmutex_destroy(mutex_t *mutex)
{
  assert(mutex->initialized && !mutex->held);
  if (step(current))
    {
      return -EIO;
    }
  mutex->initialized = false;
  return 0;
}

void *kmm_malloc(size_t size)
{
  assert(current->bus.master.mutex.held);
  return malloc(size);
}

void kmm_free(void *pointer)
{
  free(pointer);
}

static int pin_read(void *context, unsigned int offset, uint32_t *value)
{
  struct fixture_s *f = context;
  assert(f->locked && offset % 4 == 0 && offset < BCM2711_PINCTRL_SIZE);
  if (step(f))
    {
      return -EIO;
    }
  if (offset == 0x34)
    {
      unsigned int pin;
      *value = 0;
      for (pin = 0; pin < 32; pin++)
        {
          if (((f->pin_regs[pin / 10] >> ((pin % 10) * 3)) & 7) == 1)
            {
              *value |= f->latch & (1u << pin);
            }
        }
    }
  else
    {
      *value = f->pin_regs[offset / 4];
    }
  return 0;
}

static int pin_write(void *context, unsigned int offset, uint32_t value)
{
  struct fixture_s *f = context;
  bool bad;
  assert(f->locked && f->platform_held &&
         ((f->bus.master.identity == NULL) == !f->bus.master.ready));
  assert(f->gpio.claimed == PIN_MASK && f->bus.pins.active);
  assert(offset == 0 || offset == 0xe4 || offset == 0x1c || offset == 0x28);
  if (offset == 0x1c || offset == 0x28)
    {
      unsigned int i;
      assert((value & ~(uint32_t)PIN_MASK) == 0);
      for (i = 0; i < 2; i++)
        {
          if ((value & (1u << f->config.original[i].pin)) != 0)
            {
              /* Never invent a hidden latch or generate bus-clear pulses. */
              assert(f->config.original[i].state.latch_known);
            }
        }
    }
  f->pin_writes++;
  if (f->pin_readonly)
    {
      return -EPERM;
    }
  bad = step(f);
  if (!bad || f->after_write)
    {
      if (offset == 0x1c)
        {
          f->latch |= value;
        }
      else if (offset == 0x28)
        {
          f->latch &= ~value;
        }
      else
        {
          f->pin_regs[offset / 4] = value;
        }
    }
  return bad && !f->drop_write ? -EIO : 0;
}

static void pin_barrier(void *context)
{
  assert(((struct fixture_s *)context)->locked);
}

static int bsc_read(void *context, unsigned int offset, uint32_t *value)
{
  struct fixture_s *f = context;
  assert(f->platform_held && !f->locked);
  if (step(f))
    {
      return -EIO;
    }
  return f->hal.read(f->hal.context, offset, value);
}

static int bsc_write(void *context, unsigned int offset, uint32_t value)
{
  struct fixture_s *f = context;
  bool bad;
  int ret = 0;
  assert(f->platform_held && f->bus.pins.active &&
         f->gpio.claimed == PIN_MASK && f->bus.master.mutex.held);
  bad = step(f);
  if (!bad || f->after_write)
    {
      ret = f->hal.write(f->hal.context, offset, value);
    }
  return bad && !f->drop_write ? -EIO : ret;
}

static void bsc_barrier(void *context)
{
  struct fixture_s *f = context;
  f->hal.barrier(f->hal.context);
}

static uint64_t bsc_now(void *context)
{
  struct fixture_s *f = context;
  return f->hal.now_us(f->hal.context);
}

static void bsc_relax(void *context)
{
  struct fixture_s *f = context;
  f->hal.relax(f->hal.context);
}

static uintptr_t bsc_enter(void *context)
{
  struct fixture_s *f = context;
  return f->hal.enter_transition(f->hal.context);
}

static void bsc_leave(void *context, uintptr_t token)
{
  struct fixture_s *f = context;
  f->hal.leave_transition(f->hal.context, token);
}

static int platform_acquire(void *context,
                              const struct raspi4b_i2c_resources_s *resources,
                              struct raspi4b_i2c_clock_range_s *range)
{
  struct fixture_s *f = context;
  assert(!f->platform_held && f->bus.master.identity == NULL &&
         !f->bus.pins.active && f->bsc.writes == 0 && f->pin_writes == 0);
  assert(resources->bus == 1 && resources->clock_id == 20 &&
         resources->base == 0xfe804000 && resources->gpio_base == 0xfe200000);
  f->platform_held = true; /* Also model partial acquire on failure. */
  f->acquired++;
  if (step(f))
    {
      return -EIO;
    }
  *range = f->range;
  return 0;
}

static int platform_release(void *context)
{
  struct fixture_s *f = context;
  assert(f->platform_held && f->bus.master.identity == NULL &&
         !f->bus.pins.active && (f->bsc.writes == 0 || !f->bsc.active));
  f->released++;
  if (step(f))
    {
      return -EIO; /* A failed release must keep the platform lease. */
    }
  f->platform_held = false;
  return 0;
}

static void setup(struct fixture_s *f)
{
  const struct bcm2711_pinctrl_ops_s ops =
  {
    .read = pin_read, .write = pin_write, .barrier = pin_barrier, .context = f
  };
  memset(f, 0, sizeof(*f));
  current = f;
  model_initialize(&f->bsc);
  f->bsc.byte_period = 4;
  f->hal = model_ops(&f->bsc);
  f->range.minimum_hz = 200000000;
  f->range.maximum_hz = 500000000;
  f->gpio.base = (volatile uint32_t *)(uintptr_t)0xfe200000;
  f->gpio.size = BCM2711_PINCTRL_SIZE;
  f->pin_regs[0] = 5u << 12; /* Neighbor pin4 must survive shared RMW. */
  f->pin_regs[0xe4 / 4] = 1u << 8;
  memcpy(f->original, f->pin_regs, sizeof(f->original));
  assert(bcm2711_pinctrl_initialize(&f->pinctrl, &f->gpio, &ops) == 0);
  f->config = (struct raspi4b_i2c_bus_config_s)
  {
    .fdt = blob, .fdt_size = blob_size, .bus = 1,
    .mmio_base = 0xfe804000, .mmio_size = 0x1000,
    .io =
    {
      .read = bsc_read, .write = bsc_write, .barrier = bsc_barrier,
      .now_us = bsc_now, .relax = bsc_relax, .context = f,
      .enter_transition = bsc_enter, .leave_transition = bsc_leave
    },
    .pinctrl = &f->pinctrl,
    .original = {{.pin = 2}, {.pin = 3}},
    .platform =
    {
      .acquire = platform_acquire, .release = platform_release, .context = f
    },
    .poll_limit = 50000, .timeout_us = 100000, .mutex_timeout_ms = 100
  };
}

static int transfer(struct fixture_s *f)
{
  uint8_t bytes[8] = {0x78, 0x91};
  struct i2c_msg_s messages[] =
  {
    {.frequency = 123457, .addr = 0x50, .flags = I2C_M_NOSTOP,
     .buffer = bytes, .length = 1},
    {.frequency = 123457, .addr = 0x50, .flags = I2C_M_READ,
     .buffer = bytes + 1, .length = 7}
  };
  int ret = I2C_TRANSFER(&f->bus.device, messages, 2);
  if (ret == 0)
    {
      assert(f->bsc.starts == 2 && f->bsc.repeated_starts == 1 &&
             f->bsc.stops == 1);
      assert(memcmp(bytes + 1, f->bsc.source, 7) == 0);
    }
  return ret;
}

static void closed(struct fixture_s *f)
{
  assert(f->bus.identity == NULL && f->bus.device.ops == NULL &&
         f->gpio.claimed == 0 && f->pinctrl.leases == NULL &&
         !f->platform_held && !f->locked);
  assert(memcmp(f->pin_regs, f->original, sizeof(f->original)) == 0);
  assert(f->latch == f->original_latch);
  assert(memcmp(f->bsc.registers, f->bsc.original,
                sizeof(f->bsc.registers)) == 0);
  assert(bcm2711_pinctrl_uninitialize(&f->pinctrl) == 0);
}

static unsigned int normal(void)
{
  struct fixture_s f;
  struct raspi4b_i2c_bus_s copy;
  uint8_t byte = 0;
  struct i2c_msg_s too_fast =
    {.frequency = 400001, .addr = 0x50, .buffer = &byte, .length = 1};
  unsigned int n;
  unsigned int total;
  setup(&f);
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == 0);
  assert(f.bus.ready && f.bus.range.maximum_hz == 500000000 &&
         f.bus.master.core.parent_is_ceiling && f.bsc.writes == 0);
  assert(f.gpio.claimed == PIN_MASK && f.platform_held);
  assert(bcm2711_gpio_output(&f.gpio, 2, true) == -EBUSY);
  n = f.operations;
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == -EBUSY);
  assert(I2C_TRANSFER(&f.bus.device, &too_fast, 1) == -ERANGE);
  assert(I2C_TRANSFER(&f.bus.device, NULL, 0) == -EINVAL);
  assert(I2C_TRANSFER(&f.bus.device, &too_fast,
                       BCM2711_BSC_MAX_MESSAGES + 1) == -E2BIG);
  assert(I2C_SHUTDOWN(&f.bus.device) == -EPERM);
#ifdef CONFIG_I2C_RESET
  assert(I2C_RESET(&f.bus.device) == -ENOTSUP);
#endif
  copy = f.bus;
  assert(raspi4b_i2c_bus_close(&copy) == -ENODEV);
  assert(f.operations == n);
  assert(transfer(&f) == 0 && f.bus.master.last.actual_frequency == 0 &&
         f.bus.master.last.frequency_is_ceiling);
  assert(raspi4b_i2c_bus_close(&f.bus) == 0);
  total = f.operations;
  closed(&f);

  setup(&f);
  f.range.minimum_hz = f.range.maximum_hz = 250000000;
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == 0);
  assert(I2C_SETUP(&f.bus.device) == 0);
  assert(!f.bus.master.core.parent_is_ceiling && transfer(&f) == 0);
  assert(f.bus.master.last.actual_frequency > 0 &&
         !f.bus.master.last.frequency_is_ceiling);
  assert(raspi4b_i2c_bus_close(&f.bus) == 0);
  closed(&f);
  return total;
}

static void preflight(void)
{
  struct fixture_s f;
  unsigned int i;
  for (i = 0; i < 13; i++)
    {
      setup(&f);
      if (i == 0) f.config.platform.acquire = NULL;
      if (i == 1) f.config.platform.release = NULL;
      if (i == 2) f.config.mmio_base += 4;
      if (i == 3) f.config.mmio_size -= 4;
      if (i == 4) f.config.original[1].pin = 2;
      if (i == 5) f.config.original[1].state.function = BCM2711_PIN_OUTPUT;
      if (i == 6) f.config.timeout_us = 0;
      if (i == 7) f.config.io.write = NULL;
      if (i == 8) f.config.io.leave_transition = NULL;
      if (i == 9) f.config.poll_limit = 0;
      if (i == 10) f.config.mutex_timeout_ms = 0;
      if (i == 11) f.gpio.size = 0xb4;
      if (i == 12) f.config.bus = 0; /* Disabled in the actual fixture. */
      assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) < 0);
      assert(f.operations == 0 && f.acquired == 0 && f.bsc.operations == 0 &&
             f.pin_writes == 0);
      closed(&f);
    }
  for (i = 0; i < 5; i++)
    {
      setup(&f);
      if (i == 0) f.range.minimum_hz = 0;
      if (i == 1) f.range.minimum_hz = f.range.maximum_hz + 1;
      if (i == 2) f.range.maximum_hz = f.range.minimum_hz = 1;
      if (i == 3) f.config.original[1].state.pull = BCM2711_PIN_PULL_UP;
      if (i == 4) f.gpio.reserved = PIN_MASK;
      assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) < 0);
      assert(f.acquired == 1 && f.released == 1 && f.pin_writes == 0 &&
             f.bsc.writes == 0);
      f.gpio.reserved = 0;
      closed(&f);
    }
}

static void external_change(void)
{
  struct fixture_s f;
  unsigned int n;
  setup(&f);
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == 0);
  assert(bcm2711_pinctrl_check(&f.bus.pins) == 0);
  f.pin_regs[0] ^= 1u << 6; /* Unexpected change to leased pin2. */
  n = f.pin_writes;
  assert(raspi4b_i2c_bus_close(&f.bus) == -EUCLEAN);
  assert(f.bus.master.identity == NULL && f.bus.pins.active &&
         f.bus.pins.fault && f.platform_held && f.released == 0 &&
         f.pin_writes == n);
  assert(bcm2711_pinctrl_check(&f.bus.pins) == -EUCLEAN);
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == -EBUSY);
  assert(raspi4b_i2c_bus_close(&f.bus) == -EUCLEAN);
  assert(raspi4b_i2c_bus_recover_close(&f.bus) == 0);
  closed(&f);

  setup(&f);
  /* The existing board's read-only writer must refuse a mux change. */
  f.pin_readonly = true;
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == -EPERM);
  assert(f.bsc.writes == 0 && f.released == 1);
  closed(&f);

  setup(&f);
  /* Already configured firmware pins may be adopted with zero pin writes;
   * this still requires the explicit platform and whole-group pin leases.
   */
  f.pin_readonly = true;
  f.pin_regs[0] |= (4u << 6) | (4u << 9);
  f.pin_regs[0xe4 / 4] |= (1u << 4) | (1u << 6);
  memcpy(f.original, f.pin_regs, sizeof(f.original));
  f.config.original[0].state.function = f.config.original[1].state.function = 4;
  f.config.original[0].state.pull = f.config.original[1].state.pull = 1;
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == 0);
  assert(transfer(&f) == 0 && raspi4b_i2c_bus_close(&f.bus) == 0);
  assert(f.pin_writes == 0);
  closed(&f);
}

static void unspecified_pull(void)
{
  struct fixture_s f;
  unsigned int size = blob_size + 1024;
  void *copy = malloc(size);
  int node;
  assert(copy != NULL && fdt_open_into(blob, copy, size) == 0);
  node = fdt_path_offset(copy, "/soc/gpio@7e200000/i2c1");
  assert(node >= 0 && fdt_delprop(copy, node, "brcm,pull") == 0);
  setup(&f);
  f.config.fdt = copy;
  f.config.fdt_size = size;
  f.config.original[0].state.pull = 1;
  f.config.original[1].state.pull = 2;
  f.pin_regs[0xe4 / 4] |= (1u << 4) | (2u << 6);
  memcpy(f.original, f.pin_regs, sizeof(f.original));
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == 0);
  assert(!f.bus.resources.pins[0].pull_present &&
         !f.bus.resources.pins[1].pull_present &&
         f.pin_regs[0xe4 / 4] == f.original[0xe4 / 4]);
  assert(raspi4b_i2c_bus_close(&f.bus) == 0);
  closed(&f);
  free(copy);
}

static void known_output(void)
{
  struct fixture_s f;
  setup(&f);
  f.config.original[0].state.function = BCM2711_PIN_OUTPUT;
  f.config.original[0].state.latch_known = true;
  f.config.original[0].state.latch_value = true;
  f.pin_regs[0] |= 1u << 6;
  f.latch = f.original_latch = 1u << 2;
  memcpy(f.original, f.pin_regs, sizeof(f.original));
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == 0);
  assert(f.latch == f.original_latch && transfer(&f) == 0);
  assert(raspi4b_i2c_bus_close(&f.bus) == 0);
  closed(&f);
}

static void faults(unsigned int total)
{
  struct fixture_s f;
  unsigned int mode;
  unsigned int n;
  for (mode = 0; mode < 4; mode++)
    {
      for (n = 1; n <= total; n++)
        {
          int ret;
          setup(&f);
          f.fail_at = n;
          f.persistent = mode == 2;
          f.after_write = mode == 1;
          f.drop_write = mode == 3;
          ret = raspi4b_i2c_bus_initialize(&f.bus, &f.config);
          if (ret == 0)
            {
              ret = transfer(&f);
              if (ret == 0)
                {
                  assert(raspi4b_i2c_bus_close(&f.bus) <= 0);
                }
            }
          assert(f.injected);
          if (f.bus.identity != NULL)
            {
              unsigned int before = f.operations;
              assert(f.platform_held && f.bus.platform_started);
              assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == -EBUSY);
              assert(f.operations == before);
              if (f.bus.master.identity != NULL || f.bus.pins.active)
                {
                  assert(f.released == 0);
                }
              f.fail_at = 0; /* Owner explicitly repairs the model failure. */
              if (f.bus.master.lock_fault)
                {
                  unsigned int before = f.operations;
                  assert(raspi4b_i2c_bus_recover_close(&f.bus) == -EUCLEAN);
                  assert(f.operations == before && f.platform_held);
                  /* A real unlock fault needs external OS/board reset.
                   * Discard only this independent simulated hardware/OS.
                   */
                  resets++;
                  fault_cases++;
                  continue;
                }
              assert(raspi4b_i2c_bus_recover_close(&f.bus) == 0);
            }
          closed(&f);
          fault_cases++;
        }
    }
}

static int positive_acquire(void *context,
                              const struct raspi4b_i2c_resources_s *resources,
                              struct raspi4b_i2c_clock_range_s *range)
{
  assert(platform_acquire(context, resources, range) == 0);
  return 1; /* Invalid provider result must never look like init success. */
}

static int positive_release(void *context)
{
  struct fixture_s *f = context;
  assert(f->platform_held);
  return f->positive_release ? 1 : platform_release(context);
}

static void provider_errors(void)
{
  struct fixture_s f;
  unsigned int i;
  setup(&f);
  f.config.platform.acquire = positive_acquire;
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(f.released == 1 && f.pin_writes == 0 && f.bsc.writes == 0);
  closed(&f);

  setup(&f);
  f.positive_release = true;
  f.config.platform.release = positive_release;
  assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == 0);
  assert(raspi4b_i2c_bus_close(&f.bus) == -EUCLEAN);
  assert(f.platform_held && f.bus.cleanup_error == -EIO);
  /* Repair the injected failure without replacing a live provider. */
  f.positive_release = false;
  assert(raspi4b_i2c_bus_recover_close(&f.bus) == 0);
  closed(&f);

  for (i = 0; i < 2; i++)
    {
      setup(&f);
      if (i == 0)
        {
          f.bsc.registers[0] = ENABLE;
          f.bsc.original[0] = ENABLE;
        }
      else
        {
          f.bsc.active = true; /* Existing TA must never be stopped by init. */
          f.bsc.hang = true;
        }
      assert(raspi4b_i2c_bus_initialize(&f.bus, &f.config) == -EBUSY);
      assert(f.released == 1 && f.pin_writes == 0 && f.bsc.writes == 0);
      closed(&f);
    }
}

int main(int argc, char **argv)
{
  FILE *input;
  long length;
  unsigned int total;
  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  length = ftell(input);
  assert(length > 0);
  rewind(input);
  blob = malloc(length);
  assert(blob != NULL && fread(blob, 1, length, input) == (size_t)length);
  assert(fclose(input) == 0 && fdt_check_header(blob) == 0);
  blob_size = length;
  total = normal();
  preflight();
  external_change();
  unspecified_pull();
  known_output();
  provider_errors();
  faults(total);
  free(blob);
  printf("I2C bus lifecycle: %u cross-resource fault cases (%u require "
         "simulated OS reset), real DTB/core/master/pinctrl, clock/pin "
         "retention, ordered close and explicit recovery passed.\n",
         fault_cases, resets);
  return 0;
}
