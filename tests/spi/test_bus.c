/****************************************************************************
 * tests/spi/test_bus.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <libfdt.h>
#include "spi_model.h"
#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "bsp/arm64/raspi4b/src/raspi4b_spi_bus.h"

#define PIN_WORDS (BCM2711_PINCTRL_SIZE / 4)

/* Independent table, not derived from the production resource parser. */
static const unsigned int routes[5][5] =
  {{9,10,11,8,7}, {1,2,3,0,24}, {5,6,7,4,25},
   {13,14,15,12,26}, {19,20,21,18,27}};
static const unsigned int buses[] = {0,3,4,5,6};
static const unsigned int addresses[] =
  {0xfe204000,0xfe204600,0xfe204800,0xfe204a00,0xfe204c00};

struct fixture_s
{
  struct model_s spi;
  struct bcm2711_spi_ops_s hal;
  struct bcm2711_gpio_s gpio;
  struct bcm2711_pinctrl_s pinctrl;
  struct raspi4b_spi_bus_s bus;
  struct raspi4b_spi_bus_config_s config;
  uint32_t pin_regs[PIN_WORDS], original[PIN_WORDS];
  uint64_t latch, original_latch, mask;
  unsigned int operations, fail_at, pin_writes, acquired, released;
  unsigned int scheduled, allocations, route;
  uint32_t parent;
  bool platform_held, locked, persistent, after_write, drop_write;
  bool pin_readonly, positive_release, injected, interrupt;
  bool positive_pin_read, positive_pin_write;
};

static struct fixture_s *current;
static void *blob;
static unsigned int blob_size, fault_cases, resets, cases;

static bool ceiling_mode;
static int initialize_bus(struct raspi4b_spi_bus_s *b,
                           const struct raspi4b_spi_bus_config_s *c)
{
  return ceiling_mode ? raspi4b_spi_bus_initialize_ceiling(b, c) :
                        raspi4b_spi_bus_initialize(b, c);
}

static bool step(struct fixture_s *f)
{
  f->operations++;
  if (f->fail_at && (f->operations == f->fail_at ||
      (f->persistent && f->operations >= f->fail_at)))
    { f->injected = true; return true; }
  return false;
}

bool up_interrupt_context(void) { return current->interrupt; }
int sched_lock(void)
{ assert(!current->scheduled); current->scheduled++; return 0; }
int sched_unlock(void)
{ assert(current->scheduled == 1); current->scheduled--; return 0; }
bool nxmutex_is_hold(mutex_t *m) { return m->held; }
irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock == &g_bcm2711_gpio_lock && !current->locked);
  current->locked = true; return 42;
}
void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock == &g_bcm2711_gpio_lock && flags == 42 && current->locked);
  current->locked = false;
}
int nxmutex_init(mutex_t *m)
{
  assert(!m->initialized);
  if (step(current)) { return -EIO; }
  m->initialized = true; return 0;
}
int nxmutex_timedlock(mutex_t *m, unsigned int ms)
{
  assert(m->initialized && ms == 100 && !current->scheduled);
  if (step(current) || m->held) { return -ETIMEDOUT; }
  m->held = true; return 0;
}
int nxmutex_unlock(mutex_t *m)
{
  assert(m->initialized && m->held && current->scheduled == 1);
  if (step(current)) { return -EIO; }
  m->held = false; return 0;
}
int nxmutex_destroy(mutex_t *m)
{
  assert(m->initialized && !m->held && !current->scheduled);
  if (step(current)) { return -EIO; }
  m->initialized = false; return 0;
}
void *kmm_malloc(size_t size)
{
  assert(current->bus.master.mutex.held && size && size <= 65535);
  if (step(current)) { return NULL; }
  void *p = malloc(size); assert(p); current->allocations++; return p;
}
void kmm_free(void *p)
{
  assert(current->bus.master.mutex.held && current->allocations && p);
  current->allocations--; free(p);
}

static int pin_read(void *context, unsigned int offset, uint32_t *value)
{
  struct fixture_s *f = context;
  assert(f->locked && offset % 4 == 0 && offset < BCM2711_PINCTRL_SIZE);
  if (step(f)) { return -EIO; }
  if (f->positive_pin_read) { return 1; }
  if (offset == 0x34 || offset == 0x38)
    {
      uint64_t levels = 0;
      for (unsigned int p = 0; p < 58; p++)
        if (((f->pin_regs[p / 10] >> ((p % 10) * 3)) & 7) == 1)
          { levels |= f->latch & (UINT64_C(1) << p); }
      *value = levels >> (offset == 0x34 ? 0 : 32);
    }
  else { *value = f->pin_regs[offset / 4]; }
  return 0;
}
static int pin_write(void *context, unsigned int offset, uint32_t value)
{
  struct fixture_s *f = context;
  assert(f->locked && f->platform_held && !(f->spi.registers[0] & 0x80));
  assert(f->gpio.claimed == f->mask && f->bus.pins.active);
  /* Once transactions have run, all restoration follows full master detach. */
  assert(!f->spi.starts || f->bus.master.identity == NULL);
  assert(offset <= 0x14 || (offset >= 0xe4 && offset <= 0xf0) ||
         offset == 0x1c || offset == 0x20 || offset == 0x28 || offset == 0x2c);
  bool set = offset == 0x1c || offset == 0x20;
  bool clear = offset == 0x28 || offset == 0x2c;
  uint64_t bits = (uint64_t)value << ((offset == 0x20 || offset == 0x2c) ? 32 : 0);
  if (set || clear)
    {
      assert(!(bits & ~f->mask));
      for (unsigned int i = 0; i < 5; i++)
        if (bits & (UINT64_C(1) << f->config.original[i].pin))
          { assert(f->config.original[i].state.latch_known); }
    }
  f->pin_writes++;
  if (f->pin_readonly) { return -EPERM; }
  if (f->positive_pin_write) { return 1; }
  bool bad = step(f);
  if (!bad || f->after_write)
    {
      if (set) { f->latch |= bits; }
      else if (clear) { f->latch &= ~bits; }
      else { f->pin_regs[offset / 4] = value; }
    }
  return bad && !f->drop_write ? -EIO : 0;
}
static void pin_barrier(void *context)
{ assert(((struct fixture_s *)context)->locked); }

static int spi_read(void *context, unsigned int offset, uint32_t *value)
{
  struct fixture_s *f = context;
  assert(f->platform_held && !f->locked);
  if (step(f)) { return -EIO; }
  return f->hal.read(f->hal.context, offset, value);
}
static int spi_write(void *context, unsigned int offset, uint32_t value)
{
  struct fixture_s *f = context;
  assert(f->platform_held && f->bus.pins.active &&
         f->gpio.claimed == f->mask && f->bus.master.mutex.held);
  bool bad = step(f);
  int ret = 0;
  if (!bad || f->after_write) { ret = f->hal.write(f->hal.context, offset, value); }
  return bad && !f->drop_write ? -EIO : ret;
}
static void spi_barrier(void *context)
{ struct fixture_s *f = context; f->hal.barrier(f->hal.context); }
static uint64_t spi_now(void *context)
{ struct fixture_s *f = context; return f->hal.now_us(f->hal.context); }
static void spi_relax(void *context)
{ struct fixture_s *f = context; f->hal.relax(f->hal.context); }

static int platform_acquire(void *context,
                            const struct raspi4b_spi_resources_s *resources,
                            uint32_t *parent)
{
  struct fixture_s *f = context;
  assert(!f->platform_held && !f->bus.master.identity &&
         !f->bus.pins.active && !f->spi.writes && !f->pin_writes);
  assert(resources->bus == buses[f->route] && resources->clock_id == 20 &&
         resources->base == addresses[f->route] && resources->gpio_base == 0xfe200000);
  f->platform_held = true; f->acquired++;
  if (step(f)) { return -EIO; } /* Partial acquisition also needs release. */
  assert(f->bus.parent_is_ceiling == ceiling_mode);
  *parent = f->parent; return 0;
}
static int platform_release(void *context)
{
  struct fixture_s *f = context;
  assert(f->platform_held && !f->bus.master.identity &&
         !f->bus.pins.active && (!f->spi.writes || !(f->spi.registers[0] & 0x80)));
  f->released++;
  if (step(f)) { return -EIO; }
  f->platform_held = false; return 0;
}
static void fixture(struct fixture_s *f, unsigned int route)
{
  memset(f, 0, sizeof(*f)); current = f; f->route = route;
  f->hal = setup(&f->spi); f->parent = 250000000;
  f->gpio.base = (volatile uint32_t *)(uintptr_t)0xfe200000;
  f->gpio.size = BCM2711_PINCTRL_SIZE;
  f->pin_regs[2] = 5u << 24; /* Unleased pin28 survives shared RMW. */
  f->pin_regs[0xe8 / 4] = 1u << 24;
  memcpy(f->original, f->pin_regs, sizeof(f->original));
  struct bcm2711_pinctrl_ops_s ops =
    {.read = pin_read, .write = pin_write, .barrier = pin_barrier, .context = f};
  assert(!bcm2711_pinctrl_initialize(&f->pinctrl, &f->gpio, &ops));
  f->config = (struct raspi4b_spi_bus_config_s)
    {.fdt = blob, .fdt_size = blob_size, .bus = buses[route],
     .mmio_base = addresses[route], .mmio_size = 0x200,
     .io = {spi_read, spi_write, spi_barrier, spi_now, spi_relax, f},
     .pinctrl = &f->pinctrl, .device_mask = 3,
     .device_id = {0x23450007, 0xabcdef03},
     .platform = {platform_acquire, platform_release, f},
     .poll_limit = 50000, .timeout_us = 100000, .mutex_timeout_ms = 100};
  for (unsigned int i = 0; i < 5; i++)
    {
      f->config.original[i].pin = routes[route][i];
      f->mask |= UINT64_C(1) << routes[route][i];
    }
}
static struct spi_sequence_s sequence(struct fixture_s *f, struct spi_trans_s *t,
                                      unsigned int cs)
{
  return (struct spi_sequence_s)
    {.dev = f->config.device_id[cs], .mode = cs && !f->route ? 3 : 0,
     .nbits = 8, .frequency = cs ? 5000000 : 1000000, .ntrans = 1, .trans = t};
}
static int transfer_one(struct fixture_s *f, unsigned int cs)
{
  uint8_t tx[8] = {0x71,0x92,3,4,5,6,7,8}, rx[8] = {0};
  struct spi_trans_s t = {.txbuffer = tx, .rxbuffer = rx, .nwords = 8, .deselect = true};
  struct spi_sequence_s s = sequence(f, &t, cs);
  f->spi.expected_length = 8;
  f->spi.expected_control = cs | (s.mode == 3 ? 0xc : 0);
  f->spi.expected_divider = cs ? 50 : 250;
  int ret = raspi4b_spi_bus_transfer(&f->bus, &s);
  if (!ret)
    {
      assert(!memcmp(tx, f->spi.sent, 8));
      for (unsigned int i = 0; i < 8; i++) { assert(rx[i] == source(i)); }
      assert(f->bus.master.last.completed_groups == 1);
      assert(f->bus.parent_is_ceiling == ceiling_mode &&
             f->bus.master.core.parent_is_ceiling == ceiling_mode &&
             f->bus.master.last.group.frequency_is_ceiling == ceiling_mode &&
             f->bus.master.last.group.actual_frequency ==
               (ceiling_mode ? 0 : f->parent / f->spi.expected_divider));
    }
  return ret;
}
static int transfer(struct fixture_s *f)
{ int ret = transfer_one(f, 0); return ret ? ret : transfer_one(f, 1); }
static void closed(struct fixture_s *f)
{
  assert(!f->bus.identity && !f->gpio.claimed && !f->pinctrl.leases &&
         !f->platform_held && !f->locked && !f->scheduled && !f->allocations);
  assert(!memcmp(f->pin_regs, f->original, sizeof(f->original)));
  assert(f->latch == f->original_latch);
  assert(!memcmp(f->spi.registers, f->spi.original, sizeof(f->spi.original)));
  assert(!bcm2711_pinctrl_uninitialize(&f->pinctrl)); cases++;
}
static unsigned int normal_case(void)
{
  struct fixture_s f;
  fixture(&f, 0);
  assert(!initialize_bus(&f.bus, &f.config));
  assert(f.bus.ready && f.bus.parent_hz == 250000000 && !f.spi.writes && !f.spi.starts);
  assert(f.gpio.claimed == f.mask && f.platform_held);
  unsigned int n = f.operations;
  struct raspi4b_spi_bus_s copy = f.bus;
  assert(initialize_bus(&f.bus, &f.config) == -EBUSY);
  assert(raspi4b_spi_bus_close(&copy) == -ENODEV);
  assert(raspi4b_spi_bus_transfer(&f.bus, NULL) == -EINVAL);
  f.interrupt = true;
  assert(initialize_bus(NULL, NULL) == -EPERM);
  assert(raspi4b_spi_bus_transfer(NULL, NULL) == -EPERM);
  assert(raspi4b_spi_bus_close(NULL) == -EPERM);
  assert(raspi4b_spi_bus_recover_close(NULL) == -EPERM);
  f.interrupt = false;
  assert(f.operations == n);
  assert(bcm2711_gpio_output(&f.gpio, 9, true) == -EBUSY);
  assert(!transfer(&f) && f.spi.starts == 2 && f.spi.stops == 2);
  assert(!raspi4b_spi_bus_close(&f.bus));
  n = f.operations; closed(&f); return n;
}
static void preflight(void)
{
  struct fixture_s f;
  for (unsigned int i = 0; i < 20; i++)
    {
      fixture(&f, 0);
      if (i == 0) f.config.platform.acquire = NULL;
      if (i == 1) f.config.platform.release = NULL;
      if (i == 2) f.config.mmio_base += 4;
      if (i == 3) f.config.mmio_size -= 4;
      if (i == 4) f.config.original[1].pin = 9;
      if (i == 5) f.config.original[1].state.function = BCM2711_PIN_OUTPUT;
      if (i == 6) f.config.original[1].state.function = 8;
      if (i == 7) f.config.original[1].state.pull = 3;
      if (i == 8) f.config.timeout_us = 0;
      if (i == 9) f.config.io.write = NULL;
      if (i == 10) f.config.io.now_us = NULL;
      if (i == 11) f.config.poll_limit = 0;
      if (i == 12) f.config.mutex_timeout_ms = 0;
      if (i == 13) f.gpio.size = 0xb4;
      if (i == 14) f.config.bus = 3; /* Disabled. */
      if (i == 15) f.config.device_mask = 1;
      if (i == 16) f.config.device_id[1] = f.config.device_id[0];
      if (i == 17) f.gpio.pinctrl = NULL;
      if (i == 18) f.gpio.base++;
      if (i == 19) f.config.pinctrl = NULL;
      assert(initialize_bus(&f.bus, &f.config) < 0);
      assert(!f.operations && !f.acquired && !f.spi.operations && !f.pin_writes);
      f.gpio.pinctrl = &f.pinctrl;
      closed(&f);
    }
  for (unsigned int i = 0; i < 4; i++)
    {
      fixture(&f, 0);
      void *copy = NULL;
      if (i == 0) f.parent = 0;
      if (i == 1)
        {
          copy = malloc(blob_size + 1024);
          assert(copy && !fdt_open_into(blob, copy, blob_size + 1024));
          int node = fdt_path_offset(copy, "/soc/spi@7e204000/device@0");
          assert(node >= 0 && !fdt_setprop_u32(copy, node, "spi-max-frequency", 1));
          f.config.fdt = copy; f.config.fdt_size = blob_size + 1024;
        }
      if (i == 2) f.config.original[0].state.pull = BCM2711_PIN_PULL_UP;
      if (i == 3) f.gpio.reserved = f.mask;
      assert(initialize_bus(&f.bus, &f.config) < 0);
      assert(f.acquired == 1 && f.released == 1 && !f.pin_writes && !f.spi.writes);
      f.gpio.reserved = 0; closed(&f); free(copy);
    }
}
static void aliases(void)
{
  struct fixture_s f;
  fixture(&f, 0); assert(!initialize_bus(&f.bus, &f.config));
  unsigned int n = f.operations;
  uint8_t byte = 0;
  struct spi_trans_s t = {.nwords = 1, .deselect = true, .txbuffer = &byte};
  struct spi_sequence_s s = sequence(&f, &t, 0);
  void *targets[] = {&f.bus, &f.bus.platform, &f.bus.resources, &f.bus.pins,
                     &f.bus.ready, &f.bus.parent_hz};
  for (unsigned int i = 0; i < sizeof(targets) / sizeof(*targets); i++)
    {
      t.rxbuffer = targets[i];
      assert(raspi4b_spi_bus_transfer(&f.bus, &s) == -EINVAL);
      t.rxbuffer = NULL; t.txbuffer = targets[i];
      assert(raspi4b_spi_bus_transfer(&f.bus, &s) == -EINVAL);
      t.txbuffer = &byte;
    }
  assert(raspi4b_spi_bus_transfer(&f.bus, (void *)&f.bus.resources) == -EINVAL);
  s.trans = (void *)&f.bus.platform;
  assert(raspi4b_spi_bus_transfer(&f.bus, &s) == -EINVAL);
  s.trans = &t; t.rxbuffer = (void *)(UINTPTR_MAX - 1); t.nwords = 8;
  assert(raspi4b_spi_bus_transfer(&f.bus, &s) == -EOVERFLOW);
  s.trans = (void *)(UINTPTR_MAX - 1);
  assert(raspi4b_spi_bus_transfer(&f.bus, &s) == -EOVERFLOW);
  assert(f.operations == n && !f.spi.writes);
  assert(!raspi4b_spi_bus_close(&f.bus)); closed(&f);
}
static void external_change(void)
{
  struct fixture_s f;
  fixture(&f, 0); assert(!initialize_bus(&f.bus, &f.config));
  f.pin_regs[0] ^= 1u << 27; /* Unexpected leased MISO9 change. */
  unsigned int n = f.pin_writes;
  assert(raspi4b_spi_bus_close(&f.bus) == -EUCLEAN);
  assert(!f.bus.master.identity && f.bus.pins.active && f.bus.pins.fault &&
         f.platform_held && !f.released && f.pin_writes == n);
  assert(initialize_bus(&f.bus, &f.config) == -EBUSY);
  assert(raspi4b_spi_bus_close(&f.bus) == -EUCLEAN);
  assert(raspi4b_spi_bus_transfer(&f.bus, NULL) == -EUCLEAN);
  assert(!raspi4b_spi_bus_recover_close(&f.bus)); closed(&f);
  fixture(&f, 0); f.pin_readonly = true;
  assert(initialize_bus(&f.bus, &f.config) == -EPERM);
  assert(!f.spi.writes && f.released == 1); closed(&f);
  fixture(&f, 0); f.pin_readonly = true;
  static const unsigned int pull[] = {0,2,0,1,1};
  for (unsigned int i = 0; i < 5; i++)
    {
      unsigned int p = routes[0][i];
      f.pin_regs[p / 10] |= 4u << ((p % 10) * 3);
      f.pin_regs[(0xe4 + p / 16 * 4) / 4] |= pull[i] << ((p % 16) * 2);
      f.config.original[i].state.function = 4;
      f.config.original[i].state.pull = pull[i];
    }
  memcpy(f.original, f.pin_regs, sizeof(f.original));
  assert(!initialize_bus(&f.bus, &f.config));
  assert(!transfer(&f) && !raspi4b_spi_bus_close(&f.bus) && !f.pin_writes); closed(&f);
}
static void unspecified_pull(void)
{
  struct fixture_s f;
  unsigned int size = blob_size + 1024;
  void *copy = malloc(size); assert(copy && !fdt_open_into(blob, copy, size));
  int node = fdt_path_offset(copy, "/soc/gpio@7e200000/spi0");
  assert(node >= 0 && !fdt_delprop(copy, node, "brcm,pull"));
  fixture(&f, 0); f.config.fdt = copy; f.config.fdt_size = size;
  for (unsigned int i = 0; i < 5; i++)
    {
      unsigned int p = routes[0][i];
      f.config.original[i].state.pull = i % 3;
      f.pin_regs[(0xe4 + p / 16 * 4) / 4] |= (i % 3) << ((p % 16) * 2);
    }
  memcpy(f.original, f.pin_regs, sizeof(f.original));
  assert(!initialize_bus(&f.bus, &f.config));
  assert(!memcmp(f.original + 0xe4 / 4, f.pin_regs + 0xe4 / 4, 16));
  assert(!raspi4b_spi_bus_close(&f.bus)); closed(&f); free(copy);
}
static void known_output(void)
{
  struct fixture_s f; fixture(&f, 0);
  f.config.original[0].state = (struct bcm2711_pin_state_s)
    {.function = BCM2711_PIN_OUTPUT, .latch_known = true, .latch_value = true};
  f.pin_regs[0] |= 1u << 27; f.latch = f.original_latch = 1u << 9;
  memcpy(f.original, f.pin_regs, sizeof(f.original));
  assert(!initialize_bus(&f.bus, &f.config) && !transfer(&f));
  assert(!raspi4b_spi_bus_close(&f.bus)); closed(&f);
}
static int positive_acquire(void *context,
                            const struct raspi4b_spi_resources_s *r, uint32_t *hz)
{ assert(!platform_acquire(context, r, hz)); return 1; }
static int positive_release(void *context)
{
  struct fixture_s *f = context; assert(f->platform_held);
  return f->positive_release ? 1 : platform_release(context);
}
static void provider_errors(void)
{
  struct fixture_s f; fixture(&f, 0);
  f.config.platform.acquire = positive_acquire;
  assert(initialize_bus(&f.bus, &f.config) == -EIO);
  assert(f.released == 1 && !f.pin_writes && !f.spi.writes); closed(&f);
  fixture(&f, 0); f.positive_release = true; f.config.platform.release = positive_release;
  assert(!initialize_bus(&f.bus, &f.config));
  assert(raspi4b_spi_bus_close(&f.bus) == -EUCLEAN);
  assert(f.platform_held && f.bus.cleanup_error == -EIO);
  f.positive_release = false; assert(!raspi4b_spi_bus_recover_close(&f.bus)); closed(&f);
  for (unsigned int i = 0; i < 2; i++)
    {
      fixture(&f, 0); f.spi.registers[0] |= i ? 0x100 : 0x80;
      f.spi.original[0] = f.spi.registers[0];
      assert(initialize_bus(&f.bus, &f.config) == -EBUSY);
      assert(f.released == 1 && !f.pin_writes && !f.spi.writes); closed(&f);
    }
}
static void device_policy(void)
{
  struct fixture_s f;
  fixture(&f, 0); assert(!initialize_bus(&f.bus, &f.config));
  uint8_t byte = 0;
  struct spi_trans_s t = {.txbuffer = &byte, .nwords = 1, .deselect = true};
  struct spi_sequence_s s = sequence(&f, &t, 0);
  unsigned int n = f.spi.operations;
  s.dev &= 0xffff; /* Full OS IDs must never be truncated to native CS. */
  assert(raspi4b_spi_bus_transfer(&f.bus, &s) == -ENODEV);
  s = sequence(&f, &t, 0); s.mode = 3;
  assert(raspi4b_spi_bus_transfer(&f.bus, &s) == -ENOTSUP);
  s = sequence(&f, &t, 0); s.frequency++;
  assert(raspi4b_spi_bus_transfer(&f.bus, &s) == -ERANGE);
  assert(f.spi.operations == n && !f.spi.writes);
  assert(!raspi4b_spi_bus_close(&f.bus)); closed(&f);

  unsigned int size = blob_size + 1024;
  void *copy = malloc(size); assert(copy && !fdt_open_into(blob, copy, size));
  int node = fdt_path_offset(copy, "/soc/spi@7e204000/device@0");
  assert(node >= 0 && !fdt_setprop_string(copy, node, "status", "disabled"));
  node = fdt_path_offset(copy, "/soc/gpio@7e200000/spi0");
  const uint32_t pins[] = {cpu_to_fdt32(9),cpu_to_fdt32(10),
                           cpu_to_fdt32(11),cpu_to_fdt32(7)};
  const uint32_t pulls[] = {0,cpu_to_fdt32(1),0,cpu_to_fdt32(2)};
  assert(node >= 0 && !fdt_setprop(copy, node, "brcm,pins", pins, sizeof(pins)));
  assert(!fdt_setprop(copy, node, "brcm,pull", pulls, sizeof(pulls)));
  fixture(&f, 0); f.config.fdt = copy; f.config.fdt_size = size;
  f.config.device_mask = 2; f.config.device_id[0] = f.config.device_id[1];
  f.config.original[3].state.function = 255; /* Absent CS0 is not consulted. */
  f.mask &= ~(UINT64_C(1) << 8);
  assert(!initialize_bus(&f.bus, &f.config));
  assert(f.bus.master.device_count == 1 && f.bus.resources.signal_mask == 23);
  assert(!transfer_one(&f, 1) && !raspi4b_spi_bus_close(&f.bus)); closed(&f); free(copy);

  for (unsigned int i = 0; i < 2; i++)
    {
      fixture(&f, 0); f.positive_pin_read = i == 0; f.positive_pin_write = i == 1;
      assert(initialize_bus(&f.bus, &f.config) == -EIO);
      assert(f.released == 1 && !f.spi.writes); closed(&f);
    }
}
static void other_routes(void)
{
  unsigned int size = blob_size + 1024;
  for (unsigned int r = 1; r < 5; r++)
    {
      void *copy = malloc(size); assert(copy && !fdt_open_into(blob, copy, size));
      char path[48]; snprintf(path, sizeof(path), "/soc/spi@%x", addresses[r] - 0x80000000u);
      int node = fdt_path_offset(copy, path);
      assert(node >= 0 && !fdt_setprop_string(copy, node, "status", "okay"));
      node = fdt_path_offset(copy, "/soc/spi@7e204000");
      assert(node >= 0 && !fdt_setprop_string(copy, node, "status", "disabled"));
      struct fixture_s f; fixture(&f, r); f.config.fdt = copy; f.config.fdt_size = size;
      if (ceiling_mode)
        {
          f.spi.parent_rate_count = 3;
          f.spi.parent_rates[0] = 125000000; f.spi.parent_rates[1] = 250000000;
          f.spi.parent_rates[2] = 62500000;
        }
      assert(!initialize_bus(&f.bus, &f.config));
      for (unsigned int i = 0; i < 5; i++)
        {
          unsigned int p = routes[r][i];
          assert(((f.pin_regs[p / 10] >> ((p % 10) * 3)) & 7) == (i == 4 ? 2 : 7));
        }
      assert(!transfer(&f) && !raspi4b_spi_bus_close(&f.bus)); closed(&f); free(copy);
    }
}
static void clock_changes(void)
{
  struct fixture_s f; fixture(&f, 0);
  assert(!initialize_bus(&f.bus, &f.config));
  f.spi.parent_rate_count = 3;
  f.spi.parent_rates[0] = 125000000; f.spi.parent_rates[1] = 250000000;
  f.spi.parent_rates[2] = 62500000;
  assert(!transfer(&f));
  assert(f.spi.parent_edges == 16 * 16 && f.spi.fastest_sclk_ceiling == 5000000 &&
         !f.bus.master.last.group.actual_frequency && f.bus.master.last.group.frequency_is_ceiling);
  assert(!raspi4b_spi_bus_close(&f.bus)); closed(&f);

  fixture(&f, 0); assert(!initialize_bus(&f.bus, &f.config));
  f.spi.parent_rate_count = 2;
  f.spi.parent_rates[0] = 250000000; f.spi.parent_rates[1] = 100;
  assert(transfer(&f) == -ETIMEDOUT);
  assert(f.spi.starts == 1 && f.bus.master.last.rx_bytes == 0 &&
         f.platform_held && f.bus.pins.active &&
         !f.bus.master.last.group.actual_frequency && f.bus.master.last.group.frequency_is_ceiling);
  assert(!raspi4b_spi_bus_close(&f.bus)); closed(&f);
}
static void faults(unsigned int total)
{
  for (unsigned int mode = 0; mode < 4; mode++)
    for (unsigned int n = 1; n <= total; n++)
      {
        struct fixture_s f; fixture(&f, 0); f.fail_at = n;
        f.persistent = mode == 2; f.after_write = mode == 1; f.drop_write = mode == 3;
        int ret = initialize_bus(&f.bus, &f.config);
        if (!ret)
          {
            ret = transfer(&f);
            if (!ret) { assert(raspi4b_spi_bus_close(&f.bus) <= 0); }
          }
        assert(f.injected && !f.locked && !f.scheduled && !f.allocations);
        if (f.bus.identity)
          {
            unsigned int before = f.operations;
            assert(f.platform_held && f.bus.platform_started);
            assert(initialize_bus(&f.bus, &f.config) == -EBUSY);
            assert(f.operations == before);
            if (f.bus.master.identity || f.bus.pins.active) { assert(!f.released); }
            f.fail_at = 0;
            if (f.bus.master.lock_fault)
              {
                before = f.operations;
                assert(raspi4b_spi_bus_recover_close(&f.bus) == -EUCLEAN);
                assert(f.operations == before && f.platform_held);
                /* External OS recovery required. Discard only this independent
                 * simulated hardware/OS; no software unlock or resumed client. */
                resets++; fault_cases++; continue;
              }
            assert(!raspi4b_spi_bus_recover_close(&f.bus));
          }
        closed(&f); fault_cases++;
      }
}
int main(int argc, char **argv)
{
  assert(argc == 2); FILE *input = fopen(argv[1], "rb");
  assert(input && !fseek(input, 0, SEEK_END)); long length = ftell(input);
  assert(length > 0); rewind(input); blob = malloc(length);
  assert(blob && fread(blob, 1, length, input) == (size_t)length);
  assert(!fclose(input) && !fdt_check_header(blob)); blob_size = length;
  unsigned int total = 0;
  for (unsigned int clock = 0; clock < 2; clock++)
    {
      ceiling_mode = clock != 0;
      total = normal_case();
      preflight(); aliases(); external_change(); unspecified_pull(); known_output();
      provider_errors(); device_policy(); other_routes(); faults(total);
    }
  clock_changes(); free(blob);
  printf("SPI bus lifecycle: %u cross-resource faults (%u isolated OS failures), "
         "%u closed fixtures, %u baseline boundaries, real DTB/core/master/"
         "GPIO/pinctrl passed.\n", fault_cases, resets, cases, total);
  return 0;
}
