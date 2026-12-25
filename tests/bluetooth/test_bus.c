/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <libfdt.h>

#include "sinxos/arch/irq.h"
#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "bsp/arm64/raspi4b/src/raspi4b_bt_bus.h"

#define UART_IO 0x00u
#define UART_IER 0x04u
#define UART_LCR 0x0cu
#define UART_MCR 0x10u
#define UART_LSR 0x14u
#define UART_MSR 0x18u
#define UART_CNTL 0x20u
#define UART_BAUD 0x28u
#define PIN_WORDS (BCM2711_PINCTRL_SIZE / 4)
#define INITIAL_GATE 6u /* Preserve SPI1/SPI2 bits across miniuart control. */

struct model_s
{
  uint32_t uart[0x30 / 4];
  uint32_t uart_original[0x30 / 4];
  uint32_t tx[256], rx[256];
  unsigned int tx_count, rx_count, uart_reads, uart_writes;
  unsigned int relaxes;
  uint64_t now;
  uint32_t lsr, msr;
  int fail_read, fail_write, fail_read_once, fail_write_once;
  uint32_t pin_regs[PIN_WORDS], pin_original[PIN_WORDS];
  uint64_t latch, latch_original;
  unsigned int pin_operations, pin_writes, pin_barriers, pin_fail_after;
  bool pin_fail_writes, pin_persistent_writes;
  uint32_t gate;
  uint32_t aux_clock_hz;
  unsigned int acquire_calls, release_calls, power_on_calls, power_off_calls;
  int acquire_fail, release_fail, power_on_fail, power_off_fail;
  bool acquire_positive, release_positive, power_on_positive;
  bool platform_held, powered, interrupt;
};

struct fixture_s
{
  struct model_s model;
  struct bcm2711_gpio_s gpio;
  struct bcm2711_pinctrl_s pinctrl;
  struct raspi4b_bt_bus_s bus;
  struct raspi4b_bt_bus_config_s config;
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
  return current != NULL && current->model.interrupt;
}

irqstate_t up_irq_save(void)
{
  return 0;
}

void up_irq_restore(irqstate_t flags)
{
  (void)flags;
}

static void configure_pin(unsigned int pin, unsigned int function,
                          unsigned int pull)
{
  struct model_s *m = &current->model;
  unsigned int shift = (pin % 10) * 3;
  unsigned int pshift = (pin % 16) * 2;
  m->pin_regs[pin / 10] =
    (m->pin_regs[pin / 10] & ~(7u << shift)) | (function << shift);
  m->pin_regs[(0xe4 / 4) + pin / 16] =
    (m->pin_regs[(0xe4 / 4) + pin / 16] & ~(3u << pshift)) |
    (pull << pshift);
}

static unsigned int pin_function(unsigned int pin)
{
  return (current->model.pin_regs[pin / 10] >> ((pin % 10) * 3)) & 7u;
}

static int pin_read(void *context, unsigned int offset, uint32_t *value)
{
  struct model_s *m = &current->model;
  assert(context == m && locked && value != NULL && offset % 4 == 0 &&
         offset < BCM2711_PINCTRL_SIZE);
  m->pin_operations++;
  if (offset == 0x34 || offset == 0x38)
    {
      *value = 0;
      for (unsigned int pin = offset == 0x34 ? 0 : 32;
           pin < BCM2711_PIN_COUNT && pin < (offset == 0x34 ? 32u : 64u);
           pin++)
        {
          if (pin_function(pin) == BCM2711_PIN_OUTPUT &&
              (m->latch & (UINT64_C(1) << pin)) != 0)
            {
              *value |= 1u << (pin % 32);
            }
        }
    }
  else
    {
      assert(offset < 0x18 || offset >= 0xe4);
      *value = m->pin_regs[offset / 4];
    }
  return 0;
}

static int pin_write(void *context, unsigned int offset, uint32_t value)
{
  struct model_s *m = &current->model;
  assert(context == m && locked && m->platform_held && !m->powered &&
         offset % 4 == 0 && offset < BCM2711_PINCTRL_SIZE);
  m->pin_writes++;
  if (m->pin_fail_writes)
    {
      if (m->pin_fail_after)
        m->pin_fail_after--;
      else
        {
          if (!m->pin_persistent_writes)
            m->pin_fail_writes = false;
          return -EIO;
        }
    }
  if (offset == 0x1c || offset == 0x20)
    m->latch |= (uint64_t)value << (offset == 0x1c ? 0 : 32);
  else if (offset == 0x28 || offset == 0x2c)
    m->latch &= ~((uint64_t)value << (offset == 0x28 ? 0 : 32));
  else
    {
      assert(offset < 0x18 || offset >= 0xe4);
      m->pin_regs[offset / 4] = value;
    }
  return 0;
}

static void pin_barrier(void *context)
{
  assert(context == &current->model && locked);
  current->model.pin_barriers++;
}

static int uart_read(void *context, unsigned int offset, uint32_t *value)
{
  struct model_s *m = &current->model;
  assert(context == m && value != NULL && m->platform_held &&
         (m->gate & 1u) != 0 && offset < 0x30 && (offset & 3u) == 0);
  m->uart_reads++;
  if ((int)offset == m->fail_read || (int)offset == m->fail_read_once)
    {
      if ((int)offset == m->fail_read_once)
        m->fail_read_once = -1;
      return -EIO;
    }
  if (offset == UART_LSR)
    *value = m->lsr;
  else if (offset == UART_MSR)
    *value = m->msr;
  else if (offset == UART_IO)
    {
      assert(m->rx_count != 0);
      *value = m->rx[0];
      memmove(m->rx, m->rx + 1,
              --m->rx_count * sizeof(m->rx[0]));
    }
  else
    *value = m->uart[offset / 4];
  return 0;
}

static int uart_write(void *context, unsigned int offset, uint32_t value)
{
  struct model_s *m = &current->model;
  assert(context == m && m->platform_held && (m->gate & 1u) != 0 &&
         offset < 0x30 && (offset & 3u) == 0);
  m->uart_writes++;
  if ((int)offset == m->fail_write || (int)offset == m->fail_write_once)
    {
      if ((int)offset == m->fail_write_once)
        m->fail_write_once = -1;
      return -EIO;
    }
  if (offset == UART_IO)
    {
      assert((m->uart[UART_CNTL / 4] & 2u) != 0 && m->tx_count < 256);
      m->tx[m->tx_count++] = value & 0xffu;
    }
  else
    m->uart[offset / 4] = value;
  return 0;
}

static void uart_barrier(void *context)
{
  assert(context == &current->model && current->model.platform_held);
}

static uint64_t uart_now(void *context)
{
  assert(context == &current->model && current->model.platform_held);
  return current->model.now;
}

static void uart_relax(void *context)
{
  assert(context == &current->model && current->model.platform_held);
  current->model.relaxes++;
  current->model.now++;
}

static void assert_original(struct fixture_s *f)
{
  struct model_s *m = &f->model;
  assert(!memcmp(m->pin_regs, m->pin_original, sizeof(m->pin_regs)));
  assert(!memcmp(m->uart, m->uart_original, sizeof(m->uart)));
  assert(m->latch == m->latch_original);
  assert(m->gate == INITIAL_GATE);
}

static int platform_acquire(void *context,
                            const struct raspi4b_bt_resources_s *resources,
                            uint32_t *aux_clock_hz)
{
  struct model_s *m = context;
  assert(m == &current->model && !m->platform_held && !m->powered &&
         aux_clock_hz != NULL && resources->max_speed == 230400 &&
         resources->shutdown_gpio == 0 && resources->pin_mask ==
         (UINT64_C(15) << 30) && resources->aux_base == 0xfe215000 &&
         resources->aux_size == 8 && resources->irq == 93);
  m->acquire_calls++;
  if (m->acquire_fail == 1)
    {
      m->acquire_fail = 0;
      return -EIO;
    }
  m->platform_held = true;
  m->gate |= 1u;
  if (m->acquire_fail == 2)
    {
      m->acquire_fail = 0;
      return -EIO;
    }
  *aux_clock_hz = m->aux_clock_hz;
  if (m->acquire_positive)
    return 1;
  return 0;
}

static bool fail_power(int *failure, bool *powered, bool value)
{
  if (*failure == 0)
    return false;
  bool after = *failure == 2;
  *failure = 0;
  if (after)
    *powered = value;
  return true;
}

static int platform_power_on(void *context)
{
  struct model_s *m = context;
  assert(m == &current->model && m->platform_held &&
         (m->gate & 1u) != 0 && !m->powered && current->bus.pins.active);
  m->power_on_calls++;
  assert(pin_function(14) == BCM2711_PIN_ALT0 &&
         pin_function(15) == BCM2711_PIN_ALT0);
  for (unsigned int pin = 30; pin <= 33; pin++)
    assert(pin_function(pin) == BCM2711_PIN_ALT5);
  assert(m->uart[UART_CNTL / 4] == 15u &&
         m->uart[UART_IER / 4] == 0u &&
         m->uart[UART_LCR / 4] == 3u &&
         m->uart[UART_MCR / 4] == 0u &&
         m->uart[UART_BAUD / 4] == 25u);
  if (fail_power(&m->power_on_fail, &m->powered, true))
    return -EIO;
  m->powered = true;
  return m->power_on_positive ? 1 : 0;
}

static int platform_power_off(void *context)
{
  struct model_s *m = context;
  assert(m == &current->model && m->platform_held);
  m->power_off_calls++;
  if (fail_power(&m->power_off_fail, &m->powered, false))
    return -EIO;
  m->powered = false;
  return 0;
}

static int platform_release(void *context)
{
  struct model_s *m = context;
  assert(m == &current->model);
  m->release_calls++;
  if (!m->platform_held)
    return 0;
  assert(!m->powered && !current->bus.pins.active);
  if (m->release_fail)
    {
      m->release_fail--;
      return -EIO;
    }
  if (m->release_positive)
    return 1;
  assert(m->gate == (INITIAL_GATE | 1u));
  m->gate &= ~1u;
  assert_original(current);
  m->platform_held = false;
  return 0;
}

static void setup(struct fixture_s *f)
{
  memset(f, 0, sizeof(*f));
  current = f;
  assert(!fdt_open_into(fixture, blob, sizeof(blob)));
  struct model_s *m = &f->model;
  m->gate = INITIAL_GATE;
  m->aux_clock_hz = 48000000;
  m->uart[UART_IER / 4] = 2;
  m->uart[UART_LCR / 4] = 3;
  m->uart[UART_CNTL / 4] = 3;
  m->uart[UART_BAUD / 4] = 0x1234;
  m->lsr = 0x60;
  m->msr = 0x10;
  m->fail_read = m->fail_write = -1;
  m->fail_read_once = m->fail_write_once = -1;
  for (unsigned int i = 0; i < PIN_WORDS; i++)
    m->pin_regs[i] = 0x55555555;
  for (unsigned int pin = 14; pin <= 15; pin++)
    configure_pin(pin, BCM2711_PIN_ALT0, BCM2711_PIN_PULL_NONE);
  for (unsigned int pin = 30; pin <= 33; pin++)
    configure_pin(pin, BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE);
  memcpy(m->pin_original, m->pin_regs, sizeof(m->pin_regs));
  m->latch_original = m->latch;
  memcpy(m->uart_original, m->uart, sizeof(m->uart));
  f->gpio.base = (void *)0xfe200000;
  f->gpio.size = sizeof(m->pin_regs);
  struct bcm2711_pinctrl_ops_s pins =
    {pin_read, pin_write, pin_barrier, m};
  assert(!bcm2711_pinctrl_initialize(&f->pinctrl, &f->gpio, &pins));
  f->config = (struct raspi4b_bt_bus_config_s)
  {
    .fdt = blob,.fdt_size = sizeof(blob),.mmio_base = 0xfe215040,
    .mmio_size = 0x40,
    .io = {uart_read, uart_write, uart_barrier, uart_now, uart_relax, m},
    .pinctrl = &f->pinctrl,
    .platform = {platform_acquire, platform_power_on, platform_power_off,
                 platform_release, m}
  };
  for (unsigned int i = 0; i < RASPI4B_BT_CONSOLE_PINS; i++)
    f->config.original_console[i] = (struct bcm2711_pin_config_s)
      {.pin = 14 + i,.state =
       {BCM2711_PIN_ALT0, BCM2711_PIN_PULL_NONE, false, false}};
  for (unsigned int i = 0; i < RASPI4B_BT_PINS; i++)
    f->config.original_bt[i] = (struct bcm2711_pin_config_s)
      {.pin = 30 + i,.state =
       {BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE, false, false}};
}

static void initialized(struct fixture_s *f)
{
  assert(!raspi4b_bt_bus_initialize(&f->bus, &f->config));
  struct model_s *m = &f->model;
  assert(f->bus.identity == &f->bus && f->bus.ready &&
         f->bus.core.identity == &f->bus.core && f->bus.pins.active &&
         m->platform_held && m->powered && m->gate == (INITIAL_GATE | 1u));
  assert(f->gpio.claimed == ((UINT64_C(3) << 14) | (UINT64_C(15) << 30)));
  assert(m->uart[UART_CNTL / 4] == 15u &&
         m->uart[UART_BAUD / 4] == 25u);
  assert(pin_function(14) == BCM2711_PIN_ALT0 &&
         pin_function(15) == BCM2711_PIN_ALT0);
  for (unsigned int pin = 30; pin <= 33; pin++)
    assert(pin_function(pin) == BCM2711_PIN_ALT5);
  assert(m->pin_writes == 6); /* Console pins stayed untouched. */
}

static struct raspi4b_bt_bus_s *g_receive_bus;
static unsigned int g_receive_calls;
static int g_receive_fail_stop;

static int model_receive_initialize(void *context,
                                    struct bcm2835_aux_uart_s *uart)
{
  struct raspi4b_bt_bus_s *bus = context;
  assert(bus == g_receive_bus && uart == &bus->core);
  g_receive_calls |= 1u;
  return 0;
}

static int model_receive_start(void *context)
{
  struct raspi4b_bt_bus_s *bus = context;
  assert(bus == g_receive_bus && bus->receive.initialize != NULL);
  g_receive_calls |= 2u;
  return 0;
}

static int model_receive_read(void *context, uint8_t *bytes, size_t count,
                              unsigned int timeout_us)
{
  struct raspi4b_bt_bus_s *bus = context;
  assert(bus == g_receive_bus && bytes != NULL && count != 0 &&
         timeout_us != 0);
  memset(bytes, 0x3c, count);
  g_receive_calls |= 4u;
  return 0;
}

static int model_receive_stop(void *context)
{
  struct raspi4b_bt_bus_s *bus = context;
  assert(bus == g_receive_bus && (g_receive_calls & 3u) == 3u);
  g_receive_calls |= 8u;
  return g_receive_fail_stop ? -EIO : 0;
}

static int model_receive_recover(void *context)
{
  struct raspi4b_bt_bus_s *bus = context;
  assert(bus == g_receive_bus && (g_receive_calls & 3u) == 3u);
  g_receive_calls |= 16u;
  return 0;
}

static void closed(struct fixture_s *f)
{
  struct model_s *m = &f->model;
  assert(!f->bus.identity && !f->bus.ready && !m->platform_held &&
         !m->powered && !f->bus.pins.active && f->gpio.claimed == 0);
  assert_original(f);
  assert(m->pin_writes == m->pin_barriers && locked == false);
}

static void normal(void)
{
  struct fixture_s f;
  uint8_t tx[] = {0x01, 0x03, 0x0c, 0x00};
  uint8_t rx[4];
  setup(&f);
  initialized(&f);
  assert(!raspi4b_bt_bus_write(&f.bus, tx, sizeof(tx), 1000));
  assert(f.model.tx_count == 4 && f.model.tx[2] == 0x0c);
  f.model.rx[0] = 0x04; f.model.rx[1] = 0x0e;
  f.model.rx[2] = 0x04; f.model.rx[3] = 0x01; f.model.rx_count = 4;
  f.model.lsr = 0x61; f.model.msr = 0; /* CTS low must not block RX. */
  assert(!raspi4b_bt_bus_read(&f.bus, rx, sizeof(rx), 1000));
  assert(rx[0] == 0x04 && rx[1] == 0x0e && rx[2] == 0x04 && rx[3] == 1);
  f.model.lsr = 0x60; f.model.msr = 0x10;
  assert(!raspi4b_bt_bus_close(&f.bus));
  closed(&f);
  assert(f.model.acquire_calls == 1 && f.model.power_on_calls == 1 &&
         f.model.power_off_calls == 1 && f.model.release_calls == 1);
}

static void optional_receive(void)
{
  struct fixture_s f;
  uint8_t rx[2];

  setup(&f);
  g_receive_bus = &f.bus;
  g_receive_calls = 0;
  g_receive_fail_stop = 0;
  f.config.receive = (struct raspi4b_bt_receive_s)
    {model_receive_initialize, model_receive_start, model_receive_read,
     model_receive_stop, model_receive_recover, &f.bus};
  initialized(&f);
  assert(g_receive_calls == 3u);
  assert(!raspi4b_bt_bus_read(&f.bus, rx, sizeof(rx), 100));
  assert(rx[0] == 0x3c && rx[1] == 0x3c &&
         (g_receive_calls & 4u) != 0);
  assert(!raspi4b_bt_bus_close(&f.bus));
  assert(g_receive_calls == 15u);
  closed(&f);

  setup(&f);
  g_receive_bus = &f.bus;
  g_receive_calls = 0;
  g_receive_fail_stop = 1;
  f.config.receive = (struct raspi4b_bt_receive_s)
    {model_receive_initialize, model_receive_start, model_receive_read,
     model_receive_stop, model_receive_recover, &f.bus};
  initialized(&f);
  assert(raspi4b_bt_bus_close(&f.bus) == -EUCLEAN && f.bus.fault &&
         f.bus.receive.stop != NULL);
  g_receive_fail_stop = 0;
  assert(!raspi4b_bt_bus_recover_close(&f.bus));
  assert((g_receive_calls & 16u) != 0);
  closed(&f);
}

static void constraints(void)
{
  struct fixture_s f;
  uint8_t b[2] = {0};
  setup(&f);
  assert(raspi4b_bt_bus_write(&f.bus, b, 1, 100) == -ENODEV);
  assert(raspi4b_bt_bus_read(&f.bus, b, 1, 100) == -ENODEV);
  assert(raspi4b_bt_bus_close(&f.bus) == -ENODEV);
  initialized(&f);
  unsigned int reads = f.model.uart_reads, writes = f.model.uart_writes;
  assert(raspi4b_bt_bus_write(&f.bus, NULL, 1, 100) == -EINVAL);
  assert(raspi4b_bt_bus_write(&f.bus, b, 0, 100) == -EINVAL);
  assert(raspi4b_bt_bus_write(&f.bus, b, 1, 0) == -EINVAL);
  assert(raspi4b_bt_bus_write(&f.bus, b, 1, 1000001) == -EINVAL);
  assert(raspi4b_bt_bus_read(&f.bus, (void *)&f.bus, 1, 100) == -EINVAL);
  assert(raspi4b_bt_bus_write(&f.bus, (void *)(UINTPTR_MAX - 1), 2, 100)
         == -EINVAL);
  assert(f.model.uart_reads == reads && f.model.uart_writes == writes);
  f.model.interrupt = true;
  assert(raspi4b_bt_bus_write(&f.bus, b, 1, 100) == -EPERM);
  assert(raspi4b_bt_bus_read(&f.bus, b, 1, 100) == -EPERM);
  assert(raspi4b_bt_bus_close(&f.bus) == -EPERM);
  assert(raspi4b_bt_bus_recover_close(&f.bus) == -EPERM);
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EPERM);
  f.model.interrupt = false;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EBUSY);
  assert(!raspi4b_bt_bus_close(&f.bus));
  closed(&f);
}

static void invalid_config(void)
{
  struct fixture_s f;
  struct bcm2711_pinctrl_s other = {0};
  setup(&f);
  struct raspi4b_bt_bus_config_s bad = f.config;
  assert(raspi4b_bt_bus_initialize(NULL, &bad) == -EINVAL);
  assert(raspi4b_bt_bus_initialize(&f.bus, NULL) == -EINVAL);
  assert(raspi4b_bt_bus_initialize(&f.bus, (void *)&f.bus) == -EINVAL);
  for (unsigned int i = 0; i < 20; i++)
    {
      bad = f.config;
      if (i == 0) bad.platform.acquire = NULL;
      if (i == 1) bad.platform.power_on = NULL;
      if (i == 2) bad.platform.power_off = NULL;
      if (i == 3) bad.platform.release = NULL;
      if (i == 4) bad.pinctrl = NULL;
      if (i == 5) bad.pinctrl = &other;
      if (i == 6) bad.io.read = NULL;
      if (i == 7) bad.io.write = NULL;
      if (i == 8) bad.io.barrier = NULL;
      if (i == 9) bad.io.now_us = NULL;
      if (i == 10) bad.io.relax = NULL;
      if (i == 11) bad.mmio_base++;
      if (i == 12) bad.mmio_size--;
      if (i == 13) bad.original_console[0].pin++;
      if (i == 14) bad.original_console[1].state.function = 2;
      if (i == 15) bad.original_bt[0].pin++;
      if (i == 16) bad.original_bt[1].state.pull = 3;
      if (i == 17) bad.original_bt[2].state.function = 8;
      if (i == 18) bad.original_bt[3].state.function = BCM2711_PIN_OUTPUT;
      if (i == 19) bad.fdt = NULL;
      assert(raspi4b_bt_bus_initialize(&f.bus, &bad) < 0);
      assert(!f.bus.identity && f.model.acquire_calls == 0 &&
             f.model.pin_writes == 0);
    }
  f.model.interrupt = true;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EPERM);
  f.model.interrupt = false;
  assert(!bcm2711_pinctrl_uninitialize(&f.pinctrl));
}

static void runtime_faults(void)
{
  struct fixture_s f;
  uint8_t byte = 0x55, rx[4];

  setup(&f); initialized(&f); f.model.msr = 0;
  assert(raspi4b_bt_bus_write(&f.bus, &byte, 1, 100) == -ETIMEDOUT);
  assert(f.bus.fault && f.bus.core.fault &&
         f.model.uart[UART_CNTL / 4] == 0);
  assert(raspi4b_bt_bus_close(&f.bus) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.model.powered);
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);

  setup(&f); initialized(&f); f.model.fail_write_once = UART_IO;
  assert(raspi4b_bt_bus_write(&f.bus, &byte, 1, 100) == -EIO && f.bus.fault);
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);

  setup(&f); initialized(&f); f.model.lsr = 0x05; memset(rx, 0xa5, 4);
  assert(raspi4b_bt_bus_read(&f.bus, rx, 4, 100) == -EIO && f.bus.fault);
  for (unsigned int i = 0; i < 4; i++) assert(rx[i] == 0);
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);

  setup(&f); initialized(&f); f.model.uart[UART_BAUD / 4] = 77;
  assert(raspi4b_bt_bus_close(&f.bus) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.bus.core.fault &&
         f.model.powered && f.bus.pins.active);
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);

  setup(&f); initialized(&f);
  configure_pin(30, BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE);
  assert(raspi4b_bt_bus_close(&f.bus) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.bus.pins.active &&
         !f.model.powered && f.model.platform_held);
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);

  for (int mode = 1; mode <= 2; mode++)
    {
      setup(&f); initialized(&f); f.model.power_off_fail = mode;
      assert(raspi4b_bt_bus_close(&f.bus) == -EUCLEAN);
      assert(f.bus.identity == &f.bus && f.bus.fault &&
             f.model.platform_held && f.bus.pins.active &&
             f.model.powered == (mode == 1));
      assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);
    }

  setup(&f); initialized(&f);
  f.model.pin_fail_writes = f.model.pin_persistent_writes = true;
  assert(raspi4b_bt_bus_close(&f.bus) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.bus.pins.active &&
         f.bus.pins.fault && !f.model.powered && f.model.platform_held);
  f.model.pin_fail_writes = f.model.pin_persistent_writes = false;
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);

  setup(&f); initialized(&f); f.model.release_fail = 1;
  assert(raspi4b_bt_bus_close(&f.bus) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.model.platform_held &&
         !f.model.powered && !f.bus.pins.active);
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);

  setup(&f); initialized(&f); f.model.release_positive = true;
  assert(raspi4b_bt_bus_close(&f.bus) == -EUCLEAN);
  assert(f.model.platform_held && f.bus.fault);
  f.model.release_positive = false;
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);
}

static void initialization_faults(void)
{
  struct fixture_s f;
  setup(&f); f.model.acquire_fail = 1;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.model.platform_held &&
         f.model.release_calls == 1 && f.model.pin_writes == 0);

  setup(&f); f.model.acquire_fail = 2;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.model.platform_held &&
         f.model.release_calls == 1);

  setup(&f); f.model.acquire_fail = 2; f.model.release_fail = 1;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.model.platform_held &&
         (f.model.gate & 1u) != 0 && !f.bus.core.identity);
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);

  setup(&f); f.model.aux_clock_hz = 0;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -ERANGE);
  assert(!f.bus.identity && !f.model.platform_held);

  setup(&f); f.model.acquire_positive = true;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.model.platform_held);

  setup(&f); f.model.fail_read_once = UART_IER;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.model.platform_held && f.gpio.claimed == 0);

  setup(&f); f.model.pin_fail_writes = true;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.model.platform_held && f.gpio.claimed == 0);
  assert_original(&f);

  setup(&f); f.model.pin_fail_writes = f.model.pin_persistent_writes = true;
  f.model.pin_fail_after = 1;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.model.platform_held &&
         f.bus.pins.active && !f.bus.core.identity && !f.model.powered);
  f.model.pin_fail_writes = f.model.pin_persistent_writes = false;
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);

  setup(&f); f.model.fail_write_once = UART_BAUD;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.bus.core.fault &&
         f.bus.pins.active && f.model.platform_held && !f.model.powered);
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);

  for (int mode = 1; mode <= 2; mode++)
    {
      setup(&f); f.model.power_on_fail = mode;
      assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EIO);
      assert(!f.bus.identity && !f.model.platform_held &&
             !f.model.powered);
      assert_original(&f);
    }

  setup(&f); f.model.power_on_fail = 2; f.model.power_off_fail = 1;
  assert(raspi4b_bt_bus_initialize(&f.bus, &f.config) == -EUCLEAN);
  assert(f.bus.identity == &f.bus && f.bus.fault && f.model.powered &&
         f.bus.pins.active && f.model.platform_held);
  assert(!raspi4b_bt_bus_recover_close(&f.bus)); closed(&f);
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
  optional_receive();
  constraints();
  invalid_config();
  runtime_faults();
  initialization_faults();
  assert(!locked);
  puts("Bluetooth board bus passed: console coexistence, BT pins, AUX gate/clock, "
       "BT_ON ordering, retained faults and recovery.");
  return 0;
}
