/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_pwm_device.h"

static struct bcm2711_gpio_s g_gpio;
static struct bcm2711_pinctrl_s g_pinctrl;
static struct raspi4b_pwm_clock_s *g_clock;
static struct raspi4b_pwm_bus_config_s g_bus;
static struct raspi4b_pwm_bus_s *g_bus_owner;
static const void *g_fdt;
static int g_enable_error;
static int g_controller_error;
static int g_read_error;
static int g_resource_error;
static int g_clock_error;
static int g_bus_error;
static bool g_bus_retained;
static int g_apply_error;
static int g_restore_error;
static int g_close_error;
static int g_recover_error;
static unsigned int g_applies;
static unsigned int g_restores;
static unsigned int g_closes;
static unsigned int g_recovers;
static struct bcm2711_cprman_s *g_board_cprman;
static int g_board_clock_error;

const void *fdt_get(void) { return g_fdt; }
unsigned int fdt_get_size(void) { return 100u; }

uint32_t getreg32(unsigned long address)
{
  (void)address;
  return 0;
}

void putreg32(uint32_t value, unsigned long address)
{
  (void)value; (void)address;
}

int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman)
{
  if (g_board_clock_error < 0)
    {
      return g_board_clock_error;
    }
  *cprman = g_board_cprman;
  return 0;
}

struct bcm2711_gpio_s *raspi4b_gpio_controller(void)
{
  return &g_gpio;
}

int raspi4b_pinctrl_enable_writes(void) { return g_enable_error; }

int raspi4b_pinctrl_controller(struct bcm2711_pinctrl_s **controller)
{
  if (g_controller_error < 0)
    {
      return g_controller_error;
    }
  *controller = &g_pinctrl;
  return 0;
}

int bcm2711_pinctrl_read(struct bcm2711_pinctrl_s *pinctrl,
                         unsigned int pin, struct bcm2711_pin_state_s *state)
{
  assert(pinctrl == &g_pinctrl && state != NULL);
  if (g_read_error < 0)
    {
      return g_read_error;
    }
  state->function = pin == 12 ? 4 : 5;
  state->pull = pin == 12 ? 1 : 0;
  state->latch_known = true;
  state->latch_value = (pin & 1u) != 0;
  return 0;
}

int raspi4b_pwm_resources(const void *fdt, unsigned int fdt_size,
                          unsigned int instance,
                          struct raspi4b_pwm_resources_s *resources)
{
  assert(fdt == g_fdt && fdt_size == 100u && instance <= 1u);
  if (g_resource_error < 0)
    {
      return g_resource_error;
    }
  *resources = (struct raspi4b_pwm_resources_s)
    {
      .base = instance == 0 ? 0xfe20c000u : 0xfe20c800u, .size = 0x28u,
      .gpio_base = 0xfe200000u, .gpio_size = 0xb4u,
      .instance = instance, .clock_id = 30u,
      .channel_mask = 3u,
      .pins = { { .pin = 12, .function = 4, .pull = 0 },
                { .pin = 13, .function = 4, .pull = 0 } }
    };
  return 0;
}

static int platform_acquire(void *context,
                            const struct raspi4b_pwm_resources_s *resources,
                            uint32_t *parent_hz)
{
  (void)context; (void)resources; (void)parent_hz;
  return 0;
}

static int platform_release(void *context)
{
  (void)context;
  return 0;
}

static int io_read(void *context, unsigned int offset, uint32_t *value)
{
  (void)context; (void)offset; *value = 0; return 0;
}

static int io_write(void *context, unsigned int offset, uint32_t value)
{
  (void)context; (void)offset; (void)value; return 0;
}

static void io_barrier(void *context)
{
  (void)context;
}

int raspi4b_pwm_clock_initialize(struct raspi4b_pwm_clock_s *adapter,
                                 struct bcm2711_cprman_s *cprman,
                                 uint32_t max_rate_hz)
{
  if (g_clock_error < 0)
    {
      return g_clock_error;
    }
  memset(adapter, 0, sizeof(*adapter));
  adapter->identity = adapter;
  adapter->cprman = cprman;
  adapter->max_rate_hz = max_rate_hz;
  adapter->platform.acquire = platform_acquire;
  adapter->platform.release = platform_release;
  g_clock = adapter;
  return 0;
}

int raspi4b_pwm_bus_initialize(struct raspi4b_pwm_bus_s *bus,
                               const struct raspi4b_pwm_bus_config_s *config)
{
  g_bus = *config;
  g_bus_owner = bus;
  if (g_bus_error < 0)
    {
      if (g_bus_retained) bus->identity = bus;
      return g_bus_error;
    }
  bus->identity = bus;
  return 0;
}

int raspi4b_pwm_bus_apply(struct raspi4b_pwm_bus_s *bus,
                          const struct bcm2711_pwm_config_s *config)
{
  assert(bus == g_bus_owner && config != NULL);
  g_applies++;
  return g_apply_error;
}

int raspi4b_pwm_bus_restore(struct raspi4b_pwm_bus_s *bus)
{
  assert(bus == g_bus_owner);
  g_restores++;
  return g_restore_error;
}

int raspi4b_pwm_bus_close(struct raspi4b_pwm_bus_s *bus)
{
  assert(bus == g_bus_owner);
  g_closes++;
  if (g_close_error == 0) bus->identity = NULL;
  return g_close_error;
}

int raspi4b_pwm_bus_recover_close(struct raspi4b_pwm_bus_s *bus)
{
  assert(bus == g_bus_owner);
  g_recovers++;
  if (g_recover_error == 0) bus->identity = NULL;
  return g_recover_error;
}

static void reset(void)
{
  memset(&g_gpio, 0, sizeof(g_gpio));
  memset(&g_pinctrl, 0, sizeof(g_pinctrl));
  memset(&g_bus, 0, sizeof(g_bus));
  g_gpio.base = (volatile uint32_t *)(uintptr_t)0xfe200000u;
  g_gpio.size = 0xf4u;
  g_fdt = (const void *)0x1000u;
  g_clock = NULL; g_bus_owner = NULL;
  g_enable_error = g_controller_error = g_read_error = g_resource_error = 0;
  g_clock_error = g_bus_error = g_apply_error = g_restore_error = 0;
  g_close_error = g_recover_error = 0;
  g_bus_retained = false;
  g_applies = g_restores = g_closes = g_recovers = 0;
  g_board_cprman = NULL;
  g_board_clock_error = 0;
}

static struct raspi4b_pwm_device_config_s config(void)
{
  static struct bcm2711_cprman_s cprman = { .oscillator_hz = 54000000u };
  return (struct raspi4b_pwm_device_config_s)
    { .cprman = &cprman, .max_clock_hz = 27000000u,
      .mmio_base = 0xfe20c000u, .mmio_size = 0x28u,
      .io = { io_read, io_write, io_barrier, (void *)0x55u } };
}

int main(void)
{
  struct raspi4b_pwm_device_s device;
  struct bcm2711_pwm_config_s pwm = { 0 };
  struct raspi4b_pwm_device_config_s cfg;
  memset(&device, 0, sizeof(device));
  reset();
  cfg = config();
  assert(raspi4b_pwm_device_initialize(NULL, 0, &cfg) == -EINVAL);
  cfg.max_clock_hz = 0;
  assert(raspi4b_pwm_device_initialize(&device, 0, &cfg) == -EINVAL);
  cfg = config();
  assert(raspi4b_pwm_device_initialize(&device, 2, &cfg) == -EINVAL);

  g_enable_error = -EBUSY;
  assert(raspi4b_pwm_device_initialize(&device, 0, &cfg) == -EBUSY &&
         device.identity == NULL);
  reset(); cfg = config(); g_controller_error = -ENODEV;
  assert(raspi4b_pwm_device_initialize(&device, 0, &cfg) == -ENODEV &&
         device.identity == NULL);
  reset(); cfg = config(); g_read_error = -EIO;
  assert(raspi4b_pwm_device_initialize(&device, 0, &cfg) == -EIO &&
         device.identity == NULL);
  reset(); cfg = config(); g_clock_error = -ENOSPC;
  assert(raspi4b_pwm_device_initialize(&device, 0, &cfg) == -ENOSPC &&
         device.identity == NULL);
  reset(); cfg = config(); g_bus_error = -EIO; g_bus_retained = true;
  assert(raspi4b_pwm_device_initialize(&device, 0, &cfg) == -EIO &&
         device.identity == &device && device.fault && !device.ready);
  g_bus_error = 0;
  assert(raspi4b_pwm_device_close(&device) == -EUCLEAN);
  assert(raspi4b_pwm_device_recover_close(&device) == 0 &&
         g_recovers == 1 && device.identity == NULL);

  reset(); cfg = config();
  assert(raspi4b_pwm_device_initialize(&device, 0, &cfg) == 0);
  assert(device.identity == &device && device.ready && !device.fault);
  assert(g_clock == &device.clock && g_bus_owner == &device.bus);
  assert(g_bus.mmio_base == 0xfe20c000u && g_bus.pinctrl == &g_pinctrl &&
         g_bus.platform.acquire == platform_acquire &&
         g_bus.original[0].pin == 12 && g_bus.original[0].state.function == 4 &&
         g_bus.original[1].pin == 13 && g_bus.original[1].state.function == 5);
  assert(raspi4b_pwm_device_initialize(&device, 1, &cfg) == -EBUSY);
  assert(raspi4b_pwm_device_apply(&device, &pwm) == 0 && g_applies == 1);
  assert(raspi4b_pwm_device_restore(&device) == 0 && g_restores == 1);
  g_close_error = -EIO;
  assert(raspi4b_pwm_device_close(&device) == -EIO && device.fault &&
         device.identity == &device && g_closes == 1);
  assert(raspi4b_pwm_device_apply(&device, &pwm) == -EUCLEAN);
  g_close_error = 0;
  assert(raspi4b_pwm_device_recover_close(&device) == 0 &&
         g_recovers == 1 && device.identity == NULL);
  assert(raspi4b_pwm_device_apply(&device, &pwm) == -ENODEV);

  reset();
  g_board_cprman = cfg.cprman;
  assert(raspi4b_pwm_device_initialize_board(&device, 1, 27000000u) == 0);
  assert(g_clock->cprman == g_board_cprman &&
         g_bus.mmio_base == 0xfe20c800u && g_bus.mmio_size == 0x28u &&
         g_bus.io.read != NULL && g_bus.io.write != NULL &&
         g_bus.io.barrier != NULL && g_bus.io.context == (void *)0xfe20c800u);
  assert(raspi4b_pwm_device_close(&device) == 0);
  g_board_clock_error = -ENODEV;
  assert(raspi4b_pwm_device_initialize_board(&device, 0, 27000000u) ==
         -ENODEV);

  puts("Pi 4B PWM device composition tests passed.");
  return 0;
}
