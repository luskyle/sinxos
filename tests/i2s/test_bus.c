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
#include "bsp/arm64/raspi4b/src/raspi4b_i2s_bus.h"
#include "bsp/arm64/raspi4b/src/raspi4b_i2s_device.h"

enum { CS_A, FIFO_A, MODE_A, RXC_A, TXC_A, DREQ_A, INTEN_A, INTSTC_A, GRAY };
#define CS_STBY (1u << 25)
#define CS_SYNC (1u << 24)
#define CS_TXE (1u << 21)
#define CS_RXD (1u << 20)
#define CS_TXCLR (1u << 3)
#define CS_RXCLR (1u << 4)
#define CS_TXON (1u << 2)
#define CS_RXON (1u << 1)
#define CS_EN 1u
#define CS_CONTROL_MASK (0x020003ffu)
#define PIN_WORDS (BCM2711_PINCTRL_SIZE / 4)

struct i2s_model_s
{
  uint32_t regs[9];
  uint32_t fifo[64];
  unsigned int fifo_count;
  unsigned int reads;
  unsigned int writes;
  unsigned int sync_delay;
  unsigned int desired_sync;
  int fail_read;
  int fail_write;
  int fail_at;
  uint64_t now_us;
  bool txe;
  bool rxd;
  bool frozen;
};

struct fixture_s
{
  struct i2s_model_s i2s;
  struct bcm2711_gpio_s gpio;
  struct bcm2711_pinctrl_s pinctrl;
  struct raspi4b_i2s_bus_s bus;
  struct raspi4b_i2s_bus_config_s config;
  uint32_t regs[PIN_WORDS];
  uint32_t original_regs[PIN_WORDS];
  unsigned int pin_ops;
  unsigned int pin_writes;
  unsigned int pin_barriers;
  unsigned int acquire_calls;
  unsigned int release_calls;
  unsigned int set_rate_calls;
  uint32_t clock_hz;
  int acquire_fail;
  int release_fail;
  int set_rate_fail;
  bool platform_held;
  bool acquire_positive;
  bool release_positive;
  bool set_rate_positive;
  bool wrong_rate;
  bool pin_fail_write;
  bool pin_persistent;
  bool pin_effect;
  bool interrupt;
};

static struct fixture_s *current;
static bool locked;
static bool allow_unheld_io;
static unsigned char fixture[262144];
static unsigned char blob[262144];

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

int raspi4b_pinctrl_enable_writes(void) { return -ENOSYS; }
int raspi4b_pinctrl_controller(struct bcm2711_pinctrl_s **p)
{ *p = NULL; return -ENOSYS; }
int raspi4b_clock_cprman(struct bcm2711_cprman_s **p)
{ *p = NULL; return -ENODEV; }
const void *fdt_get(void) { return NULL; }
unsigned int fdt_get_size(void) { return 0; }
void up_udelay(unsigned int us) { (void)us; assert(0); }

struct pcm_model_s { uint32_t ctl, div; unsigned pending, writes; };
static struct pcm_model_s pcm_model;
static int pcm_read(void *c,unsigned o,uint32_t *v)
{ assert(c==&pcm_model);*v=o==0x98?pcm_model.ctl:pcm_model.div;return 0; }
static int pcm_write(void *c,unsigned o,uint32_t v)
{
  assert(c==&pcm_model && (v&0xff000000u)==0x5a000000u);v&=0xffffff;
  pcm_model.writes++;
  if(o==0x9c){assert((pcm_model.ctl&(0x10|0x80))==0);pcm_model.div=v;}
  else {uint32_t old=pcm_model.ctl;pcm_model.ctl=v&~0x180;
    if(((old^v)&0x10)!=0)pcm_model.pending=2;}
  return 0;
}
static void pcm_barrier(void *c){assert(c==&pcm_model);}
static void pcm_relax(void *c)
{
  assert(c == &pcm_model);
  if (pcm_model.pending && !--pcm_model.pending)
    {
      pcm_model.ctl |= (pcm_model.ctl & 0x10) ? 0x80 : 0;
    }
}
static uint32_t pcm_parent(void *c)
{
  struct bcm2711_cprman_s *p = c;
  uint32_t h = 0;
  assert(bcm2711_cprman_pcm_parent_hz(p, 1, &h) == 0);
  return h;
}
static struct bcm2711_pcm_clock_ops_s pcm_ops=
  {pcm_read,pcm_write,pcm_barrier,pcm_relax,&pcm_model,pcm_parent,NULL};

static void model_reset(struct i2s_model_s *model)
{
  memset(model, 0, sizeof(*model));
  model->regs[CS_A] = CS_STBY;
  model->fail_read = -1;
  model->fail_write = -1;
  model->fail_at = -1;
}

static int model_read(struct i2s_model_s *model, unsigned int offset,
                      uint32_t *value)
{
  model->reads++;
  if (offset == (unsigned int)model->fail_read ||
      (model->fail_at && model->reads == (unsigned int)model->fail_at))
    {
      return -EIO;
    }
  assert(offset <= GRAY * 4);
  *value = model->regs[offset / 4];
  if (offset == CS_A * 4)
    {
      if (model->txe)
        {
          *value |= CS_TXE;
        }
      if (model->rxd)
        {
          *value |= CS_RXD;
        }
      if (model->sync_delay)
        {
          model->sync_delay--;
          if (model->sync_delay == 0)
            {
              *value = (model->regs[CS_A] & ~CS_SYNC) |
                       model->desired_sync;
              model->regs[CS_A] = *value;
            }
        }
    }
  else if (offset == FIFO_A * 4)
    {
      assert(model->rxd && model->fifo_count);
      *value = model->fifo[0];
      memmove(model->fifo, model->fifo + 1,
              --model->fifo_count * sizeof(model->fifo[0]));
      model->rxd = model->fifo_count != 0;
    }
  return 0;
}

static int model_write(struct i2s_model_s *model, unsigned int offset,
                       uint32_t value)
{
  model->writes++;
  if (offset == (unsigned int)model->fail_write ||
      (model->fail_at && model->writes == (unsigned int)model->fail_at))
    {
      return -EIO;
    }
  assert(offset <= GRAY * 4);
  if (offset == FIFO_A * 4)
    {
      assert((model->regs[CS_A] & CS_TXON) && model->fifo_count < 64);
      model->fifo[model->fifo_count++] = value;
    }
  else if (offset == CS_A * 4)
    {
      uint32_t control = value & CS_CONTROL_MASK;
      uint32_t sync = model->regs[CS_A] & CS_SYNC;
      if ((control & (CS_TXCLR | CS_RXCLR)) != 0 &&
          (value & CS_SYNC) != sync)
        {
          model->desired_sync = value & CS_SYNC;
          model->sync_delay = 2;
        }
      model->regs[CS_A] = control | sync;
    }
  else
    {
      model->regs[offset / 4] = value;
    }
  return 0;
}

static void model_relax(struct i2s_model_s *model)
{
  if (!model->frozen)
    {
      model->now_us++;
      if (model->sync_delay)
        {
          model->sync_delay--;
          if (model->sync_delay == 0)
            {
              model->regs[CS_A] = model->desired_sync |
                (model->regs[CS_A] & ~CS_SYNC);
            }
        }
    }
}

static void configure_pin(unsigned int pin, unsigned int function,
                          unsigned int pull)
{
  struct fixture_s *f = current;
  unsigned int shift = (pin % 10) * 3;
  unsigned int pull_shift = (pin % 16) * 2;
  f->regs[pin / 10] =
    (f->regs[pin / 10] & ~(7u << shift)) | (function << shift);
  f->regs[0xe4 / 4 + pin / 16] =
    (f->regs[0xe4 / 4 + pin / 16] & ~(3u << pull_shift)) |
    (pull << pull_shift);
}

static int pin_read(void *context, unsigned int offset, uint32_t *value)
{
  struct fixture_s *f = context;
  assert(f == current && locked && offset % 4 == 0 &&
         offset < BCM2711_PINCTRL_SIZE);
  f->pin_ops++;
  *value = f->regs[offset / 4];
  return 0;
}

static int pin_write(void *context, unsigned int offset, uint32_t value)
{
  struct fixture_s *f = context;
  assert(f == current && locked &&
         (f->platform_held || allow_unheld_io) &&
         (f->i2s.regs[CS_A] & (CS_EN | CS_TXON | CS_RXON)) == 0);
  f->pin_writes++;
  bool fail = f->pin_fail_write;
  if (fail && !f->pin_persistent)
    {
      f->pin_fail_write = false;
    }
  if (fail && !f->pin_effect)
    {
      return -EIO;
    }
  assert(offset < 0x18 || offset >= 0xe4);
  f->regs[offset / 4] = value;
  return fail ? -EIO : 0;
}

static void pin_barrier(void *context)
{
  struct fixture_s *f = context;
  assert(f == current && locked);
  f->pin_barriers++;
}

static int io_read(void *context, unsigned int offset, uint32_t *value)
{
  struct fixture_s *f = context;
  assert(f == current && (f->platform_held || allow_unheld_io));
  return model_read(&f->i2s, offset, value);
}

static int io_write(void *context, unsigned int offset, uint32_t value)
{
  struct fixture_s *f = context;
  assert(f == current && (f->platform_held || allow_unheld_io));
  return model_write(&f->i2s, offset, value);
}

static void io_barrier(void *context)
{
  struct fixture_s *f = context;
  assert(f == current && (f->platform_held || allow_unheld_io));
}

static uint64_t io_now(void *context)
{
  struct fixture_s *f = context;
  assert(f == current && (f->platform_held || allow_unheld_io));
  return f->i2s.now_us;
}

static void io_relax(void *context)
{
  struct fixture_s *f = context;
  assert(f == current && (f->platform_held || allow_unheld_io));
  model_relax(&f->i2s);
}

static int platform_acquire(void *context,
                            const struct raspi4b_i2s_resources_s *resources)
{
  struct fixture_s *f = context;
  assert(f == current && resources->clock_id == 31);
  f->acquire_calls++;
  if (f->acquire_fail == 1)
    {
      return -EIO;
    }
  assert(!f->platform_held);
  f->platform_held = true;
  if (f->acquire_fail == 2)
    {
      return -EIO;
    }
  return f->acquire_positive ? 1 : 0;
}

static int platform_set_rate(void *context, uint32_t requested,
                             uint32_t *actual)
{
  struct fixture_s *f = context;
  assert(f == current && f->platform_held && actual != NULL);
  f->set_rate_calls++;
  if (f->set_rate_fail)
    {
      f->set_rate_fail--;
      return -EIO;
    }
  if (f->set_rate_positive)
    {
      return 1;
    }
  *actual = f->wrong_rate ? requested + 1u : requested;
  f->clock_hz = *actual;
  return 0;
}

static int platform_release(void *context)
{
  struct fixture_s *f = context;
  assert(f == current);
  f->release_calls++;
  if (!f->platform_held)
    {
      return 0;
    }
  if (f->release_fail)
    {
      f->release_fail--;
      return -EIO;
    }
  if (f->release_positive)
    {
      return 1;
    }
  f->platform_held = false;
  f->clock_hz = 0;
  return 0;
}

static uint32_t group_phandle(const char *path)
{
  int node = fdt_path_offset(blob, path);
  assert(node >= 0);
  uint32_t handle = fdt_get_phandle(blob, node);
  if (!handle)
    {
      handle = fdt_get_max_phandle(blob) + 1;
      fdt32_t value = cpu_to_fdt32(handle);
      assert(!fdt_setprop(blob, node, "phandle", &value, 4));
    }
  return handle;
}

static void prepare_dtb(bool tx_only)
{
  assert(!fdt_open_into(fixture, blob, sizeof(blob)));
  if (tx_only)
    {
      uint32_t handle = group_phandle(
        "/soc/gpio@7e200000/i2s-tx-only");
      int i2s = fdt_path_offset(blob, "/soc/i2s@7e203000");
      assert(i2s >= 0);
      fdt32_t value = cpu_to_fdt32(handle);
      assert(!fdt_setprop(blob, i2s, "pinctrl-0", &value, 4));
    }
}

static void setup(struct fixture_s *f, bool tx_only)
{
  memset(f, 0, sizeof(*f));
  current = f;
  prepare_dtb(tx_only);
  model_reset(&f->i2s);
  for (unsigned int i = 0; i < PIN_WORDS; i++)
    {
      f->regs[i] = 0x55555555;
    }
  for (unsigned int pin = 18; pin <= 21; pin++)
    {
      configure_pin(pin, BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE);
    }
  memcpy(f->original_regs, f->regs, sizeof(f->regs));
  f->gpio.base = (void *)0xfe200000;
  f->gpio.size = sizeof(f->regs);
  struct bcm2711_pinctrl_ops_s ops =
    {pin_read, pin_write, pin_barrier, f};
  assert(!bcm2711_pinctrl_initialize(&f->pinctrl, &f->gpio, &ops));
  f->config = (struct raspi4b_i2s_bus_config_s)
    {
      .fdt = blob, .fdt_size = sizeof(blob),
      .mmio_base = 0xfe203000, .mmio_size = 0x24,
      .io = {io_read, io_write, io_barrier, io_now, io_relax, f},
      .pinctrl = &f->pinctrl,
      .platform = {platform_acquire, platform_set_rate, platform_release, f}
    };
  struct raspi4b_i2s_resources_s discovered;
  assert(raspi4b_i2s_resources(blob, sizeof(blob), &discovered) == 0);
  struct bcm2711_pin_config_s captured[4];
  memset(captured, 0xaa, sizeof(captured));
  assert(raspi4b_i2s_bus_snapshot_pins(&f->pinctrl, &discovered,
                                       captured) == 0);
  for (unsigned int role = 0; role < 4; role++)
    {
      if (discovered.signal_mask & (1u << role))
        {
          assert(captured[role].pin == 18 + role &&
                 captured[role].state.function == BCM2711_PIN_INPUT &&
                 captured[role].state.pull == BCM2711_PIN_PULL_NONE);
        }
      else
        {
          assert(captured[role].pin == 0);
        }
    }
  assert(raspi4b_i2s_bus_snapshot_pins(NULL, &discovered, captured) ==
         -EINVAL);
  assert(raspi4b_i2s_bus_snapshot_pins(&f->pinctrl, NULL, captured) ==
         -EINVAL);
  for (unsigned int role = 0; role < 4; role++)
    {
      f->config.original[role] = (struct bcm2711_pin_config_s)
        {
          .pin = 18 + role,
          .state = {BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE, false, false}
        };
    }
}

static void init(struct fixture_s *f)
{
  assert(!raspi4b_i2s_bus_initialize(&f->bus, &f->config));
  assert(f->bus.ready && f->bus.core.identity && f->platform_held &&
         f->bus.pins.active && f->bus.bit_clock_hz == 0);
}

static void closed(struct fixture_s *f)
{
  assert(!f->platform_held && !f->bus.identity && !f->bus.pins.active &&
         f->gpio.claimed == 0 && !locked);
  assert(!memcmp(f->regs, f->original_regs, sizeof(f->regs)));
  assert(f->pin_writes == f->pin_barriers);
}

static struct bcm2835_i2s_config_s tx_config(uint32_t rate, uint8_t bits)
{
  return (struct bcm2835_i2s_config_s)
    {rate, bits, BCM2835_I2S_TX};
}

static struct bcm2835_i2s_config_s rx_config(uint32_t rate, uint8_t bits)
{
  return (struct bcm2835_i2s_config_s)
    {rate, bits, BCM2835_I2S_RX};
}

static void normal(void)
{
  struct fixture_s f;
  setup(&f, false);
  init(&f);
  struct bcm2835_i2s_config_s config = tx_config(48000, 16);
  assert(!raspi4b_i2s_bus_apply(&f.bus, &config));
  assert(f.bus.bit_clock_hz == 1536000 && f.clock_hz == 1536000 &&
         f.set_rate_calls == 1);
  assert((f.i2s.regs[CS_A] & CS_TXON) && !(f.i2s.regs[CS_A] & CS_RXON));
  assert(((f.regs[1] >> 24) & 7) == 4);
  f.i2s.txe = true;
  const uint32_t tx[2] = {0x11223344u, 0x55667788u};
  assert(!raspi4b_i2s_bus_write(&f.bus, tx, 2, 1000));
  assert(f.i2s.fifo_count == 2 && f.i2s.fifo[0] == tx[0] &&
         f.i2s.fifo[1] == tx[1]);
  assert(!raspi4b_i2s_bus_restore(&f.bus));
  assert(!f.bus.core.programmed && f.bus.bit_clock_hz == 1536000 &&
         ((f.regs[1] >> 24) & 7) == 4);
  assert(!raspi4b_i2s_bus_apply(&f.bus, &config));
  assert(f.set_rate_calls == 1 && f.bus.bit_clock_hz == 1536000);
  assert(!raspi4b_i2s_bus_restore(&f.bus));

  config = rx_config(44100, 24);
  assert(!raspi4b_i2s_bus_apply(&f.bus, &config));
  assert(f.bus.bit_clock_hz == 2116800 && f.clock_hz == 2116800 &&
         f.set_rate_calls == 2);
  assert((f.i2s.regs[CS_A] & CS_RXON) && !(f.i2s.regs[CS_A] & CS_TXON));
  f.i2s.fifo[0] = 0xdeadbeefu;
  f.i2s.fifo[1] = 0xcafebabeu;
  f.i2s.fifo_count = 2;
  f.i2s.rxd = true;
  uint32_t rx[2] = {0, 0};
  assert(!raspi4b_i2s_bus_read(&f.bus, rx, 2, 1000));
  assert(rx[0] == 0xdeadbeefu && rx[1] == 0xcafebabeu);
  assert(!raspi4b_i2s_bus_close(&f.bus));
  closed(&f);

  setup(&f, true);
  init(&f);
  config = rx_config(48000, 16);
  assert(raspi4b_i2s_bus_apply(&f.bus, &config) == -ENODEV);
  assert(f.set_rate_calls == 0 && !f.bus.fault);
  config = tx_config(192000, 32);
  assert(!raspi4b_i2s_bus_apply(&f.bus, &config));
  assert(f.bus.bit_clock_hz == 12288000 && f.set_rate_calls == 1);
  assert(!raspi4b_i2s_bus_close(&f.bus));
  closed(&f);
}

static void constraints(void)
{
  struct fixture_s f;
  setup(&f, false);
  struct bcm2835_i2s_config_s config = tx_config(48000, 16);
  assert(raspi4b_i2s_bus_apply(NULL, &config) == -ENODEV);
  assert(raspi4b_i2s_bus_restore(NULL) == -ENODEV);
  assert(raspi4b_i2s_bus_close(NULL) == -ENODEV);
  init(&f);
  assert(raspi4b_i2s_bus_initialize(&f.bus, &f.config) == -EBUSY);
  assert(raspi4b_i2s_bus_apply(&f.bus, NULL) == -EINVAL);
  assert(raspi4b_i2s_bus_apply(&f.bus, (void *)&f.bus) == -EINVAL);
  config.data_bits = 20;
  assert(raspi4b_i2s_bus_apply(&f.bus, &config) == -EINVAL);
  assert(f.set_rate_calls == 0);
  config = tx_config(48000, 16);
  assert(!raspi4b_i2s_bus_apply(&f.bus, &config));
  struct bcm2835_i2s_config_s other = rx_config(44100, 24);
  assert(raspi4b_i2s_bus_apply(&f.bus, &other) == -EBUSY);
  assert(f.set_rate_calls == 1 && f.bus.bit_clock_hz == 1536000 &&
         f.clock_hz == 1536000);
  uint32_t word = 0;
  assert(raspi4b_i2s_bus_write(&f.bus, NULL, 1, 10) == -EINVAL);
  assert(raspi4b_i2s_bus_write(&f.bus, &word, 0, 10) == -EINVAL);
  assert(raspi4b_i2s_bus_write(&f.bus, &word, 1, 0) == -EINVAL);
  assert(raspi4b_i2s_bus_write(&f.bus, &word,
                               SIZE_MAX / sizeof(word) + 1u, 10) == -EINVAL);
  f.i2s.txe = true;
  assert(!raspi4b_i2s_bus_write(&f.bus, &word, 1, 10));
  assert(raspi4b_i2s_bus_read(&f.bus, &word, 1, 10) == -EINVAL);
  assert(raspi4b_i2s_bus_write(&f.bus,
         (uint32_t *)&f.bus, 1, 10) == -EINVAL);
  f.interrupt = true;
  assert(raspi4b_i2s_bus_apply(&f.bus, &config) == -EPERM);
  assert(raspi4b_i2s_bus_write(&f.bus, &word, 1, 10) == -EPERM);
  assert(raspi4b_i2s_bus_read(&f.bus, &word, 1, 10) == -EPERM);
  assert(raspi4b_i2s_bus_restore(&f.bus) == -EPERM);
  assert(raspi4b_i2s_bus_close(&f.bus) == -EPERM);
  assert(raspi4b_i2s_bus_recover_close(&f.bus) == -EPERM);
  f.interrupt = false;
  assert(!raspi4b_i2s_bus_close(&f.bus));
  closed(&f);
}

static void invalid_config(void)
{
  struct fixture_s f;
  setup(&f, false);
  struct bcm2711_pinctrl_s bad_pinctrl = {0};
  struct raspi4b_i2s_bus_config_s bad = f.config;
  assert(raspi4b_i2s_bus_initialize(NULL, &bad) == -EINVAL);
  assert(raspi4b_i2s_bus_initialize(&f.bus, NULL) == -EINVAL);
  assert(raspi4b_i2s_bus_initialize(&f.bus, (void *)&f.bus) == -EINVAL);
  for (unsigned int i = 0; i < 18; i++)
    {
      bad = f.config;
      if (i == 0)
        bad.platform.acquire = NULL;
      if (i == 1)
        bad.platform.set_rate = NULL;
      if (i == 2)
        bad.platform.release = NULL;
      if (i == 3)
        bad.pinctrl = NULL;
      if (i == 4)
        bad.pinctrl = &bad_pinctrl;
      if (i == 5)
        bad.io.read = NULL;
      if (i == 6)
        bad.io.write = NULL;
      if (i == 7)
        bad.io.barrier = NULL;
      if (i == 8)
        bad.io.now_us = NULL;
      if (i == 9)
        bad.io.relax = NULL;
      if (i == 10)
        bad.mmio_base++;
      if (i == 11)
        bad.mmio_size--;
      if (i == 12)
        bad.original[0].pin++;
      if (i == 13)
        bad.original[1].state.function = 8;
      if (i == 14)
        bad.original[2].state.pull = 3;
      if (i == 15)
        bad.original[3].state.function = BCM2711_PIN_OUTPUT;
      if (i == 16)
        bad.original[3].state.latch_known = false;
      if (i == 16)
        bad.original[3].state.function = BCM2711_PIN_OUTPUT;
      if (i == 17)
        bad.mmio_size = 0;
      assert(raspi4b_i2s_bus_initialize(&f.bus, &bad) < 0);
      assert(!f.bus.identity && f.acquire_calls == 0 &&
             f.pin_writes == 0 && !f.platform_held);
    }
  assert(!bcm2711_pinctrl_uninitialize(&f.pinctrl));
}

static void faults(void)
{
  struct fixture_s f;
  struct bcm2835_i2s_config_s config = tx_config(48000, 16);
  const uint32_t word = 0x12345678u;

  setup(&f, false);
  f.acquire_fail = 2;
  assert(raspi4b_i2s_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.platform_held && f.release_calls == 1);

  setup(&f, false);
  f.acquire_fail = 1;
  assert(raspi4b_i2s_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && f.release_calls == 1);

  setup(&f, false);
  f.acquire_positive = true;
  assert(raspi4b_i2s_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(f.release_calls == 1);

  setup(&f, false);
  f.i2s.regs[CS_A] |= CS_EN;
  assert(raspi4b_i2s_bus_initialize(&f.bus, &f.config) == -EBUSY);
  assert(!f.bus.identity && !f.platform_held && f.pin_writes == 0 &&
         f.release_calls == 1);

  setup(&f, false);
  f.pin_fail_write = true;
  assert(raspi4b_i2s_bus_initialize(&f.bus, &f.config) == -EIO);
  assert(!f.bus.identity && !f.platform_held && f.release_calls == 1);

  setup(&f, false);
  f.pin_fail_write = f.pin_persistent = f.pin_effect = true;
  assert(raspi4b_i2s_bus_initialize(&f.bus, &f.config) == -EUCLEAN);
  assert(f.bus.fault && f.platform_held && f.bus.pins.active);
  f.pin_fail_write = f.pin_persistent = f.pin_effect = false;
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  init(&f);
  f.set_rate_fail = 1;
  unsigned int writes = f.i2s.writes;
  assert(raspi4b_i2s_bus_apply(&f.bus, &config) == -EIO);
  assert(f.bus.fault && f.i2s.writes == writes &&
         !f.bus.core.programmed && f.platform_held);
  assert(raspi4b_i2s_bus_close(&f.bus) == -EUCLEAN);
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  init(&f);
  f.wrong_rate = true;
  assert(raspi4b_i2s_bus_apply(&f.bus, &config) == -ERANGE);
  assert(f.bus.fault && f.set_rate_calls == 1 && !f.bus.core.programmed);
  f.wrong_rate = false;
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  init(&f);
  f.set_rate_positive = true;
  assert(raspi4b_i2s_bus_apply(&f.bus, &config) == -EIO && f.bus.fault);
  f.set_rate_positive = false;
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  init(&f);
  f.i2s.fail_write = RXC_A * 4;
  assert(raspi4b_i2s_bus_apply(&f.bus, &config) == -EIO);
  assert(f.bus.fault && f.bus.core.fault && f.platform_held);
  f.i2s.fail_write = -1;
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  init(&f);
  assert(!raspi4b_i2s_bus_apply(&f.bus, &config));
  f.i2s.txe = true;
  f.i2s.fail_write = FIFO_A * 4;
  assert(raspi4b_i2s_bus_write(&f.bus, &word, 1, 1000) == -EIO);
  assert(f.bus.fault && f.bus.core.fault);
  f.i2s.fail_write = -1;
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  init(&f);
  assert(!raspi4b_i2s_bus_apply(&f.bus, &config));
  f.i2s.fail_write = CS_A * 4;
  assert(raspi4b_i2s_bus_restore(&f.bus) == -EUCLEAN);
  assert(f.bus.fault && f.bus.core.fault);
  f.i2s.fail_write = -1;
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  init(&f);
  f.pin_fail_write = true;
  assert(raspi4b_i2s_bus_close(&f.bus) == -EUCLEAN);
  assert(f.bus.fault && f.platform_held && f.bus.pins.active &&
         !f.bus.core.identity);
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  init(&f);
  f.release_positive = true;
  assert(raspi4b_i2s_bus_close(&f.bus) == -EUCLEAN);
  assert(f.platform_held && f.bus.fault);
  f.release_positive = false;
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  init(&f);
  configure_pin(18, BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE);
  unsigned int mmio_writes = f.i2s.writes;
  assert(raspi4b_i2s_bus_apply(&f.bus, &config) == -EUCLEAN);
  assert(f.bus.fault && f.i2s.writes == mmio_writes &&
         f.set_rate_calls == 0);
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);

  setup(&f, false);
  init(&f);
  assert(!raspi4b_i2s_bus_apply(&f.bus, &config));
  configure_pin(19, BCM2711_PIN_INPUT, BCM2711_PIN_PULL_NONE);
  f.i2s.txe = true;
  assert(raspi4b_i2s_bus_write(&f.bus, &word, 1, 1000) == -EUCLEAN);
  assert(f.bus.fault && f.i2s.fifo_count == 0);
  assert(!raspi4b_i2s_bus_recover_close(&f.bus));
  closed(&f);
}

static void device_composition(void)
{
  struct fixture_s f;
  static uint32_t cprman_regs[BCM2711_CPRMAN_MIN_SIZE / 4];
  static struct bcm2711_cprman_s provider;
  struct raspi4b_i2s_device_s device;
  memset(&device, 0, sizeof(device));
  memset(cprman_regs, 0, sizeof(cprman_regs));
  memset(&provider, 0, sizeof(provider));
  assert(bcm2711_cprman_initialize(&provider, cprman_regs,
                                   sizeof(cprman_regs), 54000000) == 0);
  setup(&f, false);
  memset(&pcm_model, 0, sizeof(pcm_model));
  pcm_model.ctl = 6;
  pcm_model.div = 0x3000;
  struct raspi4b_i2s_device_config_s config =
    {.fdt = blob, .fdt_size = sizeof(blob), .parent_hz = 54000000,
     .source = 1, .cprman = &provider, .pinctrl = &f.pinctrl,
     .io = f.config.io, .pcm_ops = pcm_ops};
  allow_unheld_io = true;
  struct raspi4b_i2s_device_config_s bad = config;
  bad.io.relax = NULL;
  assert(raspi4b_i2s_device_initialize(&device, &bad) == -EINVAL &&
         !device.ready);
  bad = config;
  bad.pcm_ops.relax = NULL;
  assert(raspi4b_i2s_device_initialize(&device, &bad) == -EINVAL &&
         !device.ready);
  assert(raspi4b_i2s_device_initialize_board(&device, 1) == -ENODEV &&
         !device.ready);
  assert(raspi4b_i2s_device_initialize(&device, &config) == 0 &&
         device.ready && device.bus.ready);
  struct raspi4b_i2s_device_s second;
  memset(&second, 0, sizeof(second));
  assert(raspi4b_i2s_device_initialize(&second, &config) == -EBUSY &&
         !second.ready);
  assert(raspi4b_i2s_device_initialize_board(NULL, 1) == -EINVAL);
  assert(raspi4b_i2s_device_initialize_board(&device, 7) == -EINVAL);
  struct bcm2835_i2s_config_s audio = tx_config(48000, 16);
  assert(raspi4b_i2s_device_apply(&device, &audio) == 0);
  f.i2s.txe = true;
  const uint32_t words[2] = {0x12345678u, 0x9abcdef0u};
  assert(raspi4b_i2s_device_write(&device, words, 2, 1000) == 0);
  assert(raspi4b_i2s_device_close(&device) == 0);
  assert(!device.ready && !device.bus.identity);
  assert(pcm_model.ctl == 6 && pcm_model.div == 0x3000);
  assert(!f.platform_held && f.gpio.claimed == 0 &&
         f.pin_writes == f.pin_barriers &&
         !memcmp(f.regs, f.original_regs, sizeof(f.regs)));

  setup(&f, false);
  memset(&pcm_model, 0, sizeof(pcm_model));
  pcm_model.ctl = 6;
  pcm_model.div = 0x3000;
  f.pin_fail_write = f.pin_persistent = f.pin_effect = true;
  config.parent_hz = 54000000;
  int ret = raspi4b_i2s_device_initialize(&device, &config);
  assert(ret == -EUCLEAN && device.ready && device.bus.fault);
  memset(&second, 0, sizeof(second));
  assert(raspi4b_i2s_device_initialize(&second, &config) == -EBUSY);
  f.pin_fail_write = f.pin_persistent = f.pin_effect = false;
  assert(raspi4b_i2s_device_recover_close(&device) == 0 && !device.ready);

  setup(&f, false);
  memset(&pcm_model, 0, sizeof(pcm_model));
  pcm_model.ctl = 6;
  pcm_model.div = 0x3000;
  config.parent_hz = 54000001;
  assert(raspi4b_i2s_device_initialize(&device, &config) == -EAGAIN &&
         !device.ready && pcm_model.writes == 0);
  allow_unheld_io = false;
}

static void load(const char *path)
{
  FILE *file = fopen(path, "rb");
  assert(file && !fseek(file, 0, SEEK_END));
  long length = ftell(file);
  assert(length > 0 && (size_t)length < sizeof(fixture));
  rewind(file);
  assert(fread(fixture, 1, length, file) == (size_t)length &&
         !fclose(file) && !fdt_check_full(fixture, length));
}

int main(int argc, char **argv)
{
  assert(argc == 2);
  load(argv[1]);
  normal();
  constraints();
  invalid_config();
  faults();
  device_composition();
  assert(!locked);
  puts("I2S board lifecycle passed: real resources/core, shared pinctrl, "
       "exact rate contract, FIFO I/O, retained faults and recovery.");
  return 0;
}
