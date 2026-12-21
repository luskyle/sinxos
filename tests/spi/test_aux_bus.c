/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>

#include "sinxos/arch/irq.h"
#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "bsp/arm64/raspi4b/src/raspi4b_aux_spi_bus.h"
#include "aux_model.h"

#define PIN_WORDS (BCM2711_PINCTRL_SIZE / 4)

struct fixture_s
{
  struct aux_model_s aux;
  struct bcm2711_gpio_s gpio;
  struct bcm2711_pinctrl_s pinctrl;
  struct raspi4b_aux_spi_bus_s bus;
  struct raspi4b_aux_spi_bus_config_s config;
  uint32_t pin_regs[PIN_WORDS], original_regs[PIN_WORDS];
  uint64_t latch, original_latch;
  unsigned int pin_operations, pin_writes, pin_barriers;
  unsigned int acquire_calls, release_calls, select_calls, deselect_calls;
  uint32_t gate, parent_hz;
  int acquire_fail, release_fail;
  bool platform_held, acquire_positive, release_positive;
  bool timing_fail, timing_persistent, interrupt;
  bool pin_fail_writes, pin_persistent_writes;
};

static struct fixture_s *current;
static bool locked;
static unsigned char fixture[262144], blob[262144];

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock == &g_bcm2711_gpio_lock && !locked);
  locked = true;
  return 42;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock == &g_bcm2711_gpio_lock && flags == 42 && locked);
  locked = false;
}

bool up_interrupt_context(void)
{
  return current != NULL && current->interrupt;
}

static void configure(unsigned int pin, unsigned int function,
                      unsigned int pull)
{
  struct fixture_s *f = current;
  unsigned int shift = (pin % 10) * 3;
  unsigned int pshift = (pin % 16) * 2;
  f->pin_regs[pin / 10] =
    (f->pin_regs[pin / 10] & ~(7u << shift)) | (function << shift);
  f->pin_regs[(0xe4 / 4) + pin / 16] =
    (f->pin_regs[(0xe4 / 4) + pin / 16] & ~(3u << pshift)) |
    (pull << pshift);
}

static int pin_read(void *context, unsigned int offset, uint32_t *value)
{
  struct fixture_s *f = context;
  assert(f == current && locked && value != NULL && offset % 4 == 0 &&
         offset < BCM2711_PINCTRL_SIZE);
  f->pin_operations++;
  if (offset == 0x34 || offset == 0x38)
    {
      *value = 0;
      for (unsigned int pin = offset == 0x34 ? 0 : 32;
           pin < BCM2711_PIN_COUNT && pin < (offset == 0x34 ? 32u : 64u);
           pin++)
        {
          unsigned int fn = (f->pin_regs[pin / 10] >>
                             ((pin % 10) * 3)) & 7u;
          if (fn == BCM2711_PIN_OUTPUT &&
              (f->latch & (UINT64_C(1) << pin)) != 0)
            {
              *value |= 1u << (pin % 32);
            }
        }
    }
  else
    {
      assert(offset < 0x18 || offset >= 0xe4);
      *value = f->pin_regs[offset / 4];
    }
  return 0;
}

static int pin_write(void *context, unsigned int offset, uint32_t value)
{
  struct fixture_s *f = context;
  assert(f == current && locked && f->platform_held &&
         offset % 4 == 0 && offset < BCM2711_PINCTRL_SIZE);
  f->pin_writes++;
  if (f->pin_fail_writes)
    {
      if (!f->pin_persistent_writes)
        {
          f->pin_fail_writes = false;
        }
      return -EIO;
    }
  if (offset == 0x1c || offset == 0x20)
    {
      f->latch |= (uint64_t)value << (offset == 0x1c ? 0 : 32);
    }
  else if (offset == 0x28 || offset == 0x2c)
    {
      f->latch &= ~((uint64_t)value << (offset == 0x28 ? 0 : 32));
    }
  else
    {
      assert(offset < 0x18 || offset >= 0xe4);
      f->pin_regs[offset / 4] = value;
    }
  return 0;
}

static void pin_barrier(void *context)
{
  struct fixture_s *f = context;
  assert(f == current && locked);
  f->pin_barriers++;
}

static int aux_io_read(void *context, unsigned int offset, uint32_t *value)
{
  struct fixture_s *f = context;
  assert(f == current && f->platform_held);
  return aux_read(&f->aux, offset, value);
}

static int aux_io_write(void *context, unsigned int offset, uint32_t value)
{
  struct fixture_s *f = context;
  assert(f == current && f->platform_held);
  return aux_write(&f->aux, offset, value);
}

static void aux_io_barrier(void *context)
{
  struct fixture_s *f = context;
  assert(f == current && f->platform_held);
  aux_barrier(&f->aux);
}

static uint64_t aux_io_now(void *context)
{
  struct fixture_s *f = context;
  assert(f == current && f->platform_held);
  return aux_now(&f->aux);
}

static void aux_io_relax(void *context)
{
  struct fixture_s *f = context;
  assert(f == current && f->platform_held);
  aux_relax(&f->aux);
}

static int platform_acquire(void *context,
                            const struct raspi4b_aux_spi_resources_s *r,
                            uint32_t *parent)
{
  struct fixture_s *f = context;
  assert(f == current && r->bus == 1 && r->aux_base == 0xfe215000 &&
         r->aux_size == 8 && r->aux_enable_mask == 2 && parent != NULL);
  f->acquire_calls++;
  if (f->acquire_fail == 1)
    {
      return -EIO;
    }
  assert(!f->platform_held);
  f->platform_held = true;
  f->gate |= r->aux_enable_mask;
  assert((f->gate & 1u) != 0); /* mini UART bit preserved */
  *parent = f->parent_hz;
  if (f->acquire_fail == 2)
    {
      return -EIO;
    }
  return f->acquire_positive ? 1 : 0;
}

static int platform_release(void *context)
{
  struct fixture_s *f = context;
  assert(f == current);
  f->release_calls++;
  if (!f->platform_held)
    {
      return 0; /* Release is required after every acquire attempt. */
    }
  if (f->release_fail)
    {
      f->release_fail--;
      return -EIO;
    }
  if (f->release_positive)
    {
      return 1; /* Reported failure must retain the live lease. */
    }
  assert((f->gate & 2u) != 0);
  f->gate &= ~2u;
  assert((f->gate & 1u) != 0);
  f->platform_held = false;
  return 0;
}

static int platform_timing(void *context, unsigned chip, bool asserted)
{
  struct fixture_s *f = context;
  unsigned int low = 0, low_chip = 0;
  const struct raspi4b_aux_spi_bus_s *bus = &f->bus;
  assert(f == current && f->platform_held && bus->pins.active);
  f->select_calls++;
  for (unsigned int cs = 0; cs < bus->resources.num_cs; cs++)
    {
      unsigned pin = bus->resources.cs_gpios[cs];
      unsigned fn = (f->pin_regs[pin / 10] >> ((pin % 10) * 3)) & 7u;
      assert(fn == BCM2711_PIN_OUTPUT);
      if ((f->latch & (UINT64_C(1) << pin)) == 0)
        {
          low++;
          low_chip = cs;
        }
    }
  if (asserted)
    {
      assert(low == 1 && low_chip == chip);
      assert(chip == f->aux.expected_chip && !f->aux.selected &&
             !f->aux.tx_count && !f->aux.rx_count && !aux_busy(&f->aux));
      uint32_t expected = (f->aux.expected_speed << 20) |
        (f->aux.expected_mode == 2 ? 0xe49c0 : 0xe4c40);
      unsigned hold = f->aux.expected_hold == 7 ? 3 :
        f->aux.expected_hold == 4 ? 2 : f->aux.expected_hold;
      expected |= hold << 12;
      assert(f->aux.control[0] == expected && f->aux.control[1] == 2);
      f->aux.selected = true;
      f->aux.selects++;
      f->aux.gpio_edges++;
      f->aux.cs_calls++;
    }
  else
    {
      assert(low == 0);
      assert(!(f->aux.control[0] & 0x800) &&
             (f->aux.control[0] & 0x200) && !aux_busy(&f->aux));
      if (f->aux.selected)
        {
          f->aux.selected = false;
          f->aux.deselects++;
          f->aux.gpio_edges++;
          f->aux.cs_calls++;
        }
      f->deselect_calls++;
    }
  if (f->timing_fail)
    {
      if (!f->timing_persistent)
        {
          f->timing_fail = false;
        }
      return -EIO;
    }
  return 0;
}

static void prepare_dtb(bool disable_device1)
{
  assert(!fdt_open_into(fixture, blob, sizeof(blob)));
  if (disable_device1)
    {
      int node = fdt_path_offset(blob, "/soc/spi@7e215080/device@1");
      assert(node >= 0);
      assert(!fdt_setprop_string(blob, node, "status", "disabled"));
    }
}

static void setup(struct fixture_s *f, bool disable_device1)
{
  memset(f, 0, sizeof(*f));
  current = f;
  prepare_dtb(disable_device1);
  (void)aux_setup(&f->aux);
  f->gate = 1; /* mini UART remains enabled while AUX SPI1 is off. */
  f->parent_hz = 250000000;
  for (unsigned int i = 0; i < PIN_WORDS; i++)
    {
      f->pin_regs[i] = 0x55555555;
    }
  for (unsigned int pin = 19; pin <= 21; pin++)
    {
      configure(pin, BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE);
    }
  for (unsigned int pin = 22; pin <= 23; pin++)
    {
      configure(pin, BCM2711_PIN_OUTPUT, BCM2711_PIN_PULL_NONE);
    }
  f->latch = (UINT64_C(1) << 22) | (UINT64_C(1) << 23);
  memcpy(f->original_regs, f->pin_regs, sizeof(f->pin_regs));
  f->original_latch = f->latch;
  f->gpio.base = (void *)0xfe200000; /* Validated physical mapping only. */
  f->gpio.size = sizeof(f->pin_regs);
  struct bcm2711_pinctrl_ops_s pins =
    {pin_read, pin_write, pin_barrier, f};
  assert(!bcm2711_pinctrl_initialize(&f->pinctrl, &f->gpio, &pins));
  f->config = (struct raspi4b_aux_spi_bus_config_s)
  {
    .fdt = blob, .fdt_size = sizeof(blob), .bus = 1,
    .mmio_base = 0xfe215080, .mmio_size = 0x40,
    .io = {aux_io_read, aux_io_write, aux_io_barrier, aux_io_now,
           aux_io_relax, f},
    .pinctrl = &f->pinctrl, .cs_mask = 3,
    .platform = {platform_acquire, platform_release, platform_timing, f},
    .poll_limit = 1000000
  };
  for (unsigned int i = 0; i < RASPI4B_AUX_SPI_SIGNAL_COUNT; i++)
    {
      f->config.original[i] = (struct bcm2711_pin_config_s)
        {.pin = 19 + i, .state =
          {BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE, false, false}};
    }
  for (unsigned int cs = 0; cs < 2; cs++)
    {
      f->config.original_cs[cs] = (struct bcm2711_pin_config_s)
        {.pin = 22 + cs, .state =
          {BCM2711_PIN_OUTPUT, BCM2711_PIN_PULL_NONE, true, true}};
    }
}

static void initialized(struct fixture_s *f, bool ceiling)
{
  int ret = ceiling ?
    raspi4b_aux_spi_bus_initialize_ceiling(&f->bus, &f->config) :
    raspi4b_aux_spi_bus_initialize(&f->bus, &f->config);
  if (ret)
    {
      fprintf(stderr, "AUX bus init ret=%d acquire=%u release=%u\n",
              ret, f->acquire_calls, f->release_calls);
    }
  assert(!ret && f->bus.ready && f->bus.identity == &f->bus &&
         f->bus.core.identity == &f->bus.core && f->platform_held &&
         f->gate == 3 && f->bus.pins.active && f->gpio.claimed != 0 &&
         f->bus.parent_is_ceiling == ceiling);
  assert((f->latch & (UINT64_C(1) << 22)) != 0 &&
         (f->latch & (UINT64_C(1) << 23)) != 0);
}

static void closed(struct fixture_s *f)
{
  assert(!f->platform_held && f->gate == 1 && !f->bus.identity &&
         !f->bus.pins.active && f->gpio.claimed == 0 && !locked);
  assert(!memcmp(f->pin_regs, f->original_regs, sizeof(f->pin_regs)));
  assert(f->latch == f->original_latch && f->pin_writes == f->pin_barriers);
}

static unsigned int speed_for(uint32_t parent, uint32_t rate)
{
  uint64_t n = ((uint64_t)parent + (uint64_t)rate * 2 - 1) /
               ((uint64_t)rate * 2);
  return (unsigned int)n - 1;
}

static int transfer(struct fixture_s *f, unsigned cs, uint32_t rate,
                    unsigned mode, size_t length, struct bcm2711_aux_spi_result_s *r)
{
  static uint8_t tx[65535], rx[65535];
  for (size_t i = 0; i < length; i++)
    {
      tx[i] = (uint8_t)(i * 17 + 3);
      rx[i] = 0;
    }
  f->aux.expected_speed = speed_for(f->parent_hz, rate);
  f->aux.expected_mode = mode;
  f->aux.expected_chip = cs;
  f->aux.expected_hold = 0;
  f->aux.expected_length = length;
  assert(!f->aux.active_word && !f->aux.tx_count && !f->aux.rx_count &&
         !f->aux.idle_tail && !f->aux.selected);
  f->aux.clocks = f->aux.words = 0;
  f->aux.tx_head = f->aux.tx_count = f->aux.rx_head = f->aux.rx_count = 0;
  f->aux.peak_rx = f->aux.peak_pending = 0;
  struct bcm2711_aux_spi_transfer_s t =
    {tx, rx, length, rate, cs, mode, 0};
  int ret = raspi4b_aux_spi_bus_transfer(&f->bus, &t, 1000000, r);
  if (ret == 0)
    {
      for (size_t i = 0; i < length; i++)
        {
          assert(tx[i] == (uint8_t)(i * 17 + 3));
          assert(rx[i] == aux_source((unsigned)i));
        }
      assert((f->latch & (UINT64_C(1) << 22)) != 0 &&
             (f->latch & (UINT64_C(1) << 23)) != 0 &&
             !f->aux.selected);
    }
  return ret;
}

static void normal(void)
{
  struct fixture_s f;
  struct bcm2711_aux_spi_result_s r;
  setup(&f, false);
  initialized(&f, false);
  assert(!transfer(&f, 0, 1000000, 0, 13, &r));
  assert(r.actual_frequency == 1000000 && r.frequency_ceiling == 1000000 &&
         !r.frequency_is_ceiling && r.restored && f.aux.selects == 1 &&
         f.aux.deselects == 1 && f.aux.clocks == 13);
  assert(!transfer(&f, 1, 5000000, 2, 257, &r));
  assert(r.actual_frequency == 5000000 && r.frequency_ceiling == 5000000 &&
         r.restored && f.aux.selects == 2 && f.aux.deselects == 2 &&
         f.aux.clocks == 257 && f.gate == 3 && f.platform_held);
  assert(!raspi4b_aux_spi_bus_close(&f.bus));
  closed(&f);
  assert(f.aux.late_at == 0 && f.aux.operations > 0);

  setup(&f, false);
  initialized(&f, true);
  assert(!transfer(&f, 0, 1000000, 0, 11, &r));
  assert(!r.actual_frequency && r.frequency_is_ceiling &&
         r.frequency_ceiling == 1000000 && r.restored);
  assert(!raspi4b_aux_spi_bus_close(&f.bus));
  closed(&f);
}

static void constraints(void)
{
  struct fixture_s f;
  struct bcm2711_aux_spi_result_s r;
  uint8_t b[32] = {0};
  struct bcm2711_aux_spi_transfer_s t =
    {.tx = b, .rx = b, .length = 1, .frequency = 1000000,
     .chip_select = 0, .mode = 0};
  setup(&f, false);
  initialized(&f, false);
  unsigned ops = f.aux.operations, writes = f.pin_writes;
  t.mode = 2;
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, &r) == -EINVAL);
  t.mode = 0; t.frequency = 1000001;
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, &r) == -ERANGE);
  t.frequency = 0;
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, &r) == -EINVAL);
  t.frequency = 1000000; t.chip_select = 2;
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, &r) == -ENODEV);
  t.chip_select = 0;
  assert(raspi4b_aux_spi_bus_transfer(NULL, &t, 1000, &r) == -ENODEV);
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, NULL, 1000, &r) == -EINVAL);
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, NULL) == -EINVAL);
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, (void *)&f.bus, 1000, &r)
         == -EINVAL);
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, (void *)&f.bus)
         == -EINVAL);
  t.tx = (uint8_t *)&f.bus;
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, &r) == -EINVAL);
  t.tx = b; t.rx = (uint8_t *)&f.bus;
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, &r) == -EINVAL);
  t.tx = b; t.rx = b + 1; t.length = 2;
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, &r) == -EINVAL);
  t.tx = t.rx = b; t.length = 1;
  assert(f.aux.operations == ops && f.pin_writes == writes);
  f.interrupt = true;
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, &r) == -EPERM);
  assert(raspi4b_aux_spi_bus_close(&f.bus) == -EPERM);
  f.interrupt = false;
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, &f.config) == -EBUSY);
  assert(!raspi4b_aux_spi_bus_close(&f.bus));
  closed(&f);

  setup(&f, true);
  initialized(&f, false);
  ops = f.aux.operations;
  assert(transfer(&f, 1, 5000000, 2, 1, &r) == -ENODEV);
  assert(f.aux.operations == ops);
  assert(!raspi4b_aux_spi_bus_close(&f.bus));
  closed(&f);
}

static void invalid_config(void)
{
  struct fixture_s f;
  struct bcm2711_pinctrl_s other_pinctrl = {0};
  setup(&f, false);
  struct raspi4b_aux_spi_bus_config_s bad = f.config;
  assert(raspi4b_aux_spi_bus_initialize(NULL, &bad) == -EINVAL);
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, NULL) == -EINVAL);
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, (void *)&f.bus) == -EINVAL);
  for (unsigned int i = 0; i < 16; i++)
    {
      bad = f.config;
      if (i == 0) bad.platform.acquire = NULL;
      if (i == 1) bad.platform.release = NULL;
      if (i == 2) bad.platform.select_timing = NULL;
      if (i == 3) bad.pinctrl = NULL;
      if (i == 4) bad.pinctrl = &other_pinctrl;
      if (i == 5) bad.io.read = NULL;
      if (i == 6) bad.io.write = NULL;
      if (i == 7) bad.io.barrier = NULL;
      if (i == 8) bad.io.now_us = NULL;
      if (i == 9) bad.io.relax = NULL;
      if (i == 10) bad.poll_limit = 31;
      if (i == 11) bad.poll_limit = 10000001;
      if (i == 12) bad.mmio_base++;
      if (i == 13) bad.mmio_size--;
      if (i == 14) bad.cs_mask = 1;
      if (i == 15) bad.original_cs[1].state.latch_known = false;
      assert(raspi4b_aux_spi_bus_initialize(&f.bus, &bad) < 0);
      assert(!f.bus.identity && f.acquire_calls == 0 && f.pin_writes == 0);
    }
  for (unsigned int i = 0; i < 6; i++)
    {
      bad = f.config;
      if (i == 0) bad.bus = 2;
      if (i == 1) bad.original[0].pin++;
      if (i == 2) bad.original[1].state.function = 8;
      if (i == 3) bad.original[2].state.pull = 3;
      if (i == 4) bad.original_cs[0].pin++;
      if (i == 5) bad.original_cs[1].state.pull = 3;
      assert(raspi4b_aux_spi_bus_initialize(&f.bus, &bad) < 0);
      assert(!f.bus.identity && f.acquire_calls == 0);
    }
  f.interrupt = true;
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, &f.config) == -EPERM);
  f.interrupt = false;
  assert(!bcm2711_pinctrl_uninitialize(&f.pinctrl));
}

static void initialization_faults(void)
{
  struct fixture_s f;
  struct bcm2711_aux_spi_result_s r;
  setup(&f, false);
  f.acquire_fail = 2;
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.platform_held && f.gate == 1 &&
         f.release_calls == 1 && f.pin_writes == 0);

  setup(&f, false);
  f.acquire_fail = 2; f.release_fail = 1;
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, &f.config) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.platform_held &&
         f.gate == 3 && !f.bus.ready);
  assert(!raspi4b_aux_spi_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false); f.parent_hz = 0;
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, &f.config) == -ERANGE);
  assert(!f.bus.identity && !f.platform_held && f.gate == 1 &&
         f.release_calls == 1);

  setup(&f, false); f.acquire_positive = true;
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.platform_held && f.release_calls == 1);

  setup(&f, false); f.aux.fail_at = f.aux.operations + 1;
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.platform_held && f.gpio.claimed == 0 &&
         f.release_calls == 1);

  setup(&f, false); f.pin_fail_writes = true;
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.platform_held && f.gpio.claimed == 0 &&
         f.release_calls == 1);
  assert(!memcmp(f.pin_regs, f.original_regs, sizeof(f.pin_regs)));

  setup(&f, false); f.pin_fail_writes = true;
  f.pin_persistent_writes = true;
  assert(raspi4b_aux_spi_bus_initialize(&f.bus, &f.config) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.platform_held &&
         f.bus.core.identity == NULL && f.bus.pins.active && f.gate == 3);
  f.pin_fail_writes = false; f.pin_persistent_writes = false;
  assert(!raspi4b_aux_spi_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  initialized(&f, false);
  configure(19, BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE);
  assert(raspi4b_aux_spi_bus_close(&f.bus) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.platform_held &&
         f.bus.pins.active && f.bus.core.identity == NULL && f.gate == 3);
  assert(!raspi4b_aux_spi_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  initialized(&f, false);
  f.pin_fail_writes = true;
  assert(raspi4b_aux_spi_bus_close(&f.bus) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.platform_held &&
         f.bus.pins.active && f.bus.pins.fault && f.gate == 3 &&
         f.bus.core.identity == NULL);
  assert(!raspi4b_aux_spi_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  initialized(&f, false);
  f.release_fail = 1;
  assert(raspi4b_aux_spi_bus_close(&f.bus) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.platform_held &&
         f.bus.core.identity == NULL && !f.bus.pins.active && f.gate == 3);
  assert(!raspi4b_aux_spi_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  initialized(&f, false);
  f.release_positive = true;
  assert(raspi4b_aux_spi_bus_close(&f.bus) == -EUCLEAN);
  assert(f.platform_held && f.gate == 3 && f.bus.fault);
  f.release_positive = false;
  assert(!raspi4b_aux_spi_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  initialized(&f, false);
  f.aux.expected_chip = 0; f.aux.expected_mode = 0;
  f.aux.expected_speed = speed_for(f.parent_hz, 1000000);
  f.aux.expected_length = 1;
  f.timing_fail = true; f.timing_persistent = true;
  uint8_t b[2] = {0, 0};
  struct bcm2711_aux_spi_transfer_s t =
    {.tx = b, .rx = b, .length = 1, .frequency = 1000000, .mode = 0};
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, &r)
         == -EUCLEAN);
  assert(f.bus.fault && f.bus.core.fault && f.platform_held &&
         f.bus.pins.active && f.gate == 3);
  f.timing_fail = false; f.timing_persistent = false;
  assert(!raspi4b_aux_spi_bus_recover_close(&f.bus));
  closed(&f);

  /* A pinctrl lease FAULT prevents CS deassertion. The bus must retain all
   * resources and the core until explicit external pinctrl repair. The test
   * repairs the known-stopped core's pin lease, then recover_close completes.
   */
  setup(&f, false);
  initialized(&f, false);
  f.pin_fail_writes = true; f.pin_persistent_writes = true;
  f.aux.expected_chip = 0; f.aux.expected_mode = 0;
  f.aux.expected_speed = speed_for(f.parent_hz, 1000000);
  f.aux.expected_length = 1;
  assert(raspi4b_aux_spi_bus_transfer(&f.bus, &t, 1000, &r)
         == -EUCLEAN);
  assert(f.bus.fault && f.bus.core.fault && f.bus.core.cs_pending &&
         f.bus.pins.fault && f.platform_held && f.gate == 3);
  f.pin_fail_writes = false; f.pin_persistent_writes = false;
  assert(raspi4b_aux_spi_bus_recover_close(&f.bus) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.platform_held && f.bus.pins.active &&
         f.gate == 3);
  assert(!bcm2711_pinctrl_restore(&f.bus.pins));
  assert(!raspi4b_aux_spi_bus_recover_close(&f.bus));
  closed(&f);
}

static void load_fixture(const char *path)
{
  FILE *file = fopen(path, "rb");
  assert(file && !fseek(file, 0, SEEK_END));
  long length = ftell(file);
  assert(length > 0 && (size_t)length < sizeof(fixture));
  rewind(file);
  assert(fread(fixture, 1, length, file) == (size_t)length && !fclose(file));
  assert(!fdt_check_header(fixture));
}

int main(int argc, char **argv)
{
  assert(argc == 2);
  load_fixture(argv[1]);
  normal();
  constraints();
  invalid_config();
  initialization_faults();
  assert(!locked);
  puts("AUX SPI board lifecycle passed: pinctrl GPIO CS, shared gate bit, "
       "device limits, fixed/ceiling clocks, retained faults and recovery.");
  return 0;
}
