/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "bsp/arm64/raspi4b/src/raspi4b_i2c_board.h"

static uint32_t g_fake_regs[BCM2711_BSC_SIZE / sizeof(uint32_t)];
static struct bcm2711_gpio_s g_gpio;
static struct bcm2711_pinctrl_s g_pinctrl;
static struct bcm2711_cprman_s g_cprman;
static struct bcm2711_cprman_clock_info_s g_clock_info;
static struct raspi4b_i2c_resources_s g_resources;
static struct raspi4b_i2c_bus_config_s g_captured;
static const void *g_fdt = (const void *)0x1000u;
static int g_enable_error;
static int g_controller_error;
static int g_read_error;
static int g_resource_error;
static int g_bus_error;
static bool g_bus_retained;
static int g_close_error;
static int g_recover_error;
static int g_clock_error;
static int g_board_clock_error;
static unsigned int g_resource_calls;
static unsigned int g_mux_resource_calls;
static unsigned int g_mux_channel;
static unsigned int g_bus_calls;
static unsigned int g_close_calls;
static unsigned int g_recover_calls;
static unsigned int g_clock_calls;
static unsigned int g_relax_calls;
static unsigned int g_irq_enters;
static unsigned int g_irq_leaves;

const void *fdt_get(void) { return g_fdt; }
unsigned int fdt_get_size(void) { return 100u; }

uint32_t getreg32(unsigned long address)
{
  uintptr_t base = (uintptr_t)g_fake_regs;
  assert(address >= base && address + 4u <= base + sizeof(g_fake_regs) &&
         ((address - base) & 3u) == 0);
  return g_fake_regs[(address - base) / sizeof(uint32_t)];
}

void putreg32(uint32_t value, unsigned long address)
{
  uintptr_t base = (uintptr_t)g_fake_regs;
  assert(address >= base && address + 4u <= base + sizeof(g_fake_regs) &&
         ((address - base) & 3u) == 0);
  g_fake_regs[(address - base) / sizeof(uint32_t)] = value;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 1u);
  g_relax_calls++;
}

irqstate_t up_irq_save(void)
{
  g_irq_enters++;
  return (irqstate_t)0x55u;
}

void up_irq_restore(irqstate_t flags)
{
  assert(flags == (irqstate_t)0x55u);
  g_irq_leaves++;
}

int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman)
{
  if (g_board_clock_error < 0)
    {
      return g_board_clock_error;
    }
  *cprman = &g_cprman;
  return 0;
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
  assert(pinctrl == &g_pinctrl && state != NULL &&
         (pin == 0u || pin == 1u || pin == 2u || pin == 3u ||
          pin == 44u || pin == 45u));
  if (g_read_error < 0)
    {
      return g_read_error;
    }
  state->function = (pin == 0u || pin == 1u || pin == 2u) ? 4u : 5u;
  state->pull = pin == 2u ? 1u : 0u;
  state->latch_known = false;
  state->latch_value = false;
  return 0;
}

int raspi4b_i2c_resources(const void *fdt, unsigned int fdt_size,
                           unsigned int bus,
                           struct raspi4b_i2c_resources_s *resources)
{
  assert(fdt == g_fdt && fdt_size == 100u && bus == 1u && resources != NULL);
  g_resource_calls++;
  if (g_resource_error < 0)
    {
      return g_resource_error;
    }
  *resources = g_resources;
  return 0;
}

int raspi4b_i2c0mux_resources(const void *fdt, unsigned int fdt_size,
                              unsigned int channel,
                              struct raspi4b_i2c_resources_s *resources)
{
  assert(fdt == g_fdt && fdt_size == 100u && channel <= 1u &&
         resources != NULL);
  g_resource_calls++;
  g_mux_resource_calls++;
  g_mux_channel = channel;
  if (g_resource_error < 0)
    {
      return g_resource_error;
    }
  *resources = g_resources;
  resources->bus = 0u;
  resources->mux_node = 0x55;
  resources->mux_channel = channel;
  resources->pins[0] = (struct raspi4b_i2c_pin_s)
    { channel == 0u ? 0u : 44u, channel == 0u ? 4u : 5u, 0u, false };
  resources->pins[1] = (struct raspi4b_i2c_pin_s)
    { channel == 0u ? 1u : 45u, channel == 0u ? 4u : 5u, 0u, false };
  return 0;
}

int bcm2711_cprman_get_clock(const struct bcm2711_cprman_s *cprman,
                             unsigned int clock_id,
                             struct bcm2711_cprman_clock_info_s *info)
{
  assert(cprman == &g_cprman && cprman->identity == cprman &&
         clock_id == BCM2711_CPRMAN_CLOCK_VPU && info != NULL);
  g_clock_calls++;
  if (g_clock_error < 0)
    {
      return g_clock_error;
    }
  *info = g_clock_info;
  return 0;
}

int raspi4b_i2c_bus_initialize(struct raspi4b_i2c_bus_s *bus,
                               const struct raspi4b_i2c_bus_config_s *config)
{
  assert(bus != NULL && config != NULL);
  g_bus_calls++;
  g_captured = *config;
  if (g_bus_error < 0)
    {
      if (g_bus_retained)
        {
          bus->identity = bus;
          bus->error = g_bus_error;
        }
      return g_bus_error;
    }
  int ret = config->platform.acquire(config->platform.context, &g_resources,
                                     &bus->range);
  if (ret < 0)
    {
      return ret;
    }
  bus->identity = bus;
  bus->ready = true;
  return 0;
}

int raspi4b_i2c_bus_close(struct raspi4b_i2c_bus_s *bus)
{
  assert(bus != NULL && bus->identity == bus);
  g_close_calls++;
  if (g_close_error < 0)
    {
      bus->fault = true;
      return g_close_error;
    }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

int raspi4b_i2c_bus_recover_close(struct raspi4b_i2c_bus_s *bus)
{
  assert(bus != NULL && bus->identity == bus);
  g_recover_calls++;
  if (g_recover_error < 0)
    {
      bus->fault = true;
      return g_recover_error;
    }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

static void reset(void)
{
  memset(g_fake_regs, 0, sizeof(g_fake_regs));
  memset(&g_gpio, 0, sizeof(g_gpio));
  memset(&g_pinctrl, 0, sizeof(g_pinctrl));
  memset(&g_cprman, 0, sizeof(g_cprman));
  memset(&g_resources, 0, sizeof(g_resources));
  memset(&g_captured, 0, sizeof(g_captured));
  g_gpio.pinctrl = &g_pinctrl;
  g_pinctrl.gpio = &g_gpio;
  g_cprman.identity = &g_cprman;
  g_cprman.base = (volatile uint32_t *)0x12340000u;
  g_cprman.size = BCM2711_CPRMAN_MIN_SIZE;
  g_cprman.oscillator_hz = 54000000u;
  g_clock_info = (struct bcm2711_cprman_clock_info_s)
    { .enabled = true, .source = 5, .parent_hz = 500000000u,
      .rate_hz = 300000000u };
  g_resources = (struct raspi4b_i2c_resources_s)
    {
      .base = (uintptr_t)g_fake_regs,
      .size = 0x1000u,
      .gpio_base = 0xfe200000u,
      .gpio_size = 0xb4u,
      .frequency = 100000u,
      .bus = 1u,
      .irq = 149u,
      .clock_id = BCM2711_CPRMAN_CLOCK_VPU,
      .pins = { { 2u, 4u, 1u, true }, { 3u, 4u, 1u, true } }
    };
  g_enable_error = 0;
  g_controller_error = 0;
  g_read_error = 0;
  g_resource_error = 0;
  g_bus_error = 0;
  g_bus_retained = false;
  g_close_error = 0;
  g_recover_error = 0;
  g_clock_error = 0;
  g_board_clock_error = 0;
  g_resource_calls = 0;
  g_mux_resource_calls = 0;
  g_mux_channel = 0;
  g_bus_calls = 0;
  g_close_calls = 0;
  g_recover_calls = 0;
  g_clock_calls = 0;
  g_relax_calls = 0;
  g_irq_enters = 0;
  g_irq_leaves = 0;
}

static struct raspi4b_i2c_board_config_s config(void)
{
  return (struct raspi4b_i2c_board_config_s)
    {
      .fdt = g_fdt,
      .fdt_size = 100u,
      .bus = 1u,
      .cprman = &g_cprman,
      .parent_minimum_hz = 250000000u,
      .parent_maximum_hz = 500000000u,
      .poll_limit = 50000u,
      .timeout_us = 100000u,
      .mutex_timeout_ms = 100u
    };
}

int main(void)
{
  struct raspi4b_i2c_board_s board = { 0 };
  struct raspi4b_i2c_board_status_s status;
  struct raspi4b_i2c_board_status_s untouched;
  struct raspi4b_i2c_board_config_s cfg;
  uint32_t value = 0;

  reset();
  cfg = config();
  assert(raspi4b_i2c_board_initialize(NULL, &cfg) == -EINVAL);
  assert(raspi4b_i2c_board_initialize(&board, NULL) == -EINVAL);
  cfg.fdt = NULL;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.bus = 7u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.cprman = NULL;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.parent_minimum_hz = 0u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.parent_minimum_hz = 500000001u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.poll_limit = 0u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.poll_limit = 10000001u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.timeout_us = 0u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.timeout_us = 1000001u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.mutex_timeout_ms = 0u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.mutex_timeout_ms = 1001u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL);
  assert(g_resource_calls == 0);

  memset(&status, 0xaa, sizeof(status));
  untouched = status;
  assert(raspi4b_i2c_board_status(NULL, &status) == -ENODEV);
  assert(raspi4b_i2c_board_status(&board, NULL) == -EINVAL);
  assert(raspi4b_i2c_board_status(&board, &status) == -ENODEV);
  assert(memcmp(&status, &untouched, sizeof(status)) == 0);

  reset(); cfg = config(); g_resource_error = -ENOENT;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -ENOENT &&
         board.identity == NULL);
  reset(); cfg = config(); g_enable_error = -EBUSY;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EBUSY &&
         board.identity == NULL);
  reset(); cfg = config(); g_controller_error = -ENODEV;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -ENODEV &&
         board.identity == NULL);
  reset(); cfg = config(); g_read_error = -EIO;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EIO &&
         board.identity == NULL);
  reset(); cfg = config(); g_cprman.identity = NULL;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL &&
         board.identity == NULL);
  reset(); cfg = config(); g_bus_error = -EIO;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EIO &&
         board.identity == NULL);

  reset(); cfg = config(); g_bus_error = -EUCLEAN;
  g_bus_retained = true;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EUCLEAN);
  assert(board.identity == &board && board.ready && board.fault &&
         board.last_error == -EUCLEAN);
  assert(raspi4b_i2c_board_status(&board, &status) == 0);
  assert(status.open && !status.ready && status.fault &&
         status.last_error == -EUCLEAN);
  assert(raspi4b_i2c_board_close(&board) == -EUCLEAN &&
         g_close_calls == 0);
  assert(raspi4b_i2c_board_recover_close(&board) == 0 &&
         g_recover_calls == 1 && board.identity == NULL);

  reset(); cfg = config();
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == 0);
  assert(board.identity == &board && board.ready && !board.fault &&
         board.bus_number == 1u && board.clock.acquired &&
         board.clock.observed_hz == 300000000u);
  assert(g_bus_calls == 1 && g_clock_calls == 1);
  assert(g_captured.fdt == g_fdt && g_captured.fdt_size == 100u &&
         g_captured.bus == 1u &&
         g_captured.mmio_base == (uintptr_t)g_fake_regs &&
         g_captured.mmio_size == 0x1000u && g_captured.pinctrl == &g_pinctrl &&
         g_captured.poll_limit == 50000u &&
         g_captured.timeout_us == 100000u &&
         g_captured.mutex_timeout_ms == 100u);
  assert(g_captured.original[0].pin == 2u &&
         g_captured.original[0].state.function == 4u &&
         g_captured.original[0].state.pull == 1u &&
         g_captured.original[1].pin == 3u &&
         g_captured.original[1].state.function == 5u &&
         g_captured.original[1].state.pull == 0u);
  assert(g_captured.io.read != NULL && g_captured.io.write != NULL &&
         g_captured.io.barrier != NULL && g_captured.io.now_us != NULL &&
         g_captured.io.relax != NULL &&
         g_captured.io.enter_transition != NULL &&
         g_captured.io.leave_transition != NULL &&
         g_captured.io.context == (void *)g_fake_regs);
  assert(g_captured.platform.context == &board.clock &&
         board.bus.range.minimum_hz == 250000000u &&
         board.bus.range.maximum_hz == 500000000u);

  assert(g_captured.io.write(g_captured.io.context, 4u, 0x12345678u) == 0);
  assert(g_captured.io.read(g_captured.io.context, 4u, &value) == 0 &&
         value == 0x12345678u);
  assert(g_captured.io.read(g_captured.io.context, BCM2711_BSC_SIZE,
                            &value) == -EINVAL);
  assert(g_captured.io.write(g_captured.io.context, 1u, 0u) == -EINVAL);
  g_captured.io.barrier(g_captured.io.context);
  g_captured.io.relax(g_captured.io.context);
  assert(g_relax_calls == 1);
  assert(g_captured.io.now_us(g_captured.io.context) == 0);
  uintptr_t token =
    g_captured.io.enter_transition(g_captured.io.context);
  assert(token == (uintptr_t)0x55u && g_irq_enters == 1);
  g_captured.io.leave_transition(g_captured.io.context, token);
  assert(g_irq_leaves == 1);

  assert(raspi4b_i2c_board_status(&board, &status) == 0);
  assert(status.open && status.ready && status.acquired && !status.fault &&
         status.bus == 1u && status.parent_minimum_hz == 250000000u &&
         status.parent_maximum_hz == 500000000u &&
         status.observed_hz == 300000000u && status.last_error == 0);
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EBUSY);
  assert(raspi4b_i2c_board_recover_close(&board) == -EINVAL &&
         g_recover_calls == 0);
  assert(raspi4b_i2c_board_close(&board) == 0 &&
         g_close_calls == 1 && board.identity == NULL);

  reset(); cfg = config(); g_clock_info.rate_hz = 600000000u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -ERANGE &&
         board.identity == NULL);

  reset(); cfg = config();
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == 0);
  board.bus.fault = true;
  assert(raspi4b_i2c_board_close(&board) == -EUCLEAN &&
         g_close_calls == 0 && board.fault);
  board.bus.fault = false;
  assert(raspi4b_i2c_board_recover_close(&board) == 0 &&
         g_recover_calls == 1 && board.identity == NULL);

  reset(); cfg = config();
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == 0);
  g_close_error = -EIO;
  assert(raspi4b_i2c_board_close(&board) == -EIO &&
         board.identity == &board && board.fault &&
         board.last_error == -EIO);
  assert(raspi4b_i2c_board_close(&board) == -EUCLEAN &&
         g_close_calls == 1);
  g_close_error = 0;
  assert(raspi4b_i2c_board_recover_close(&board) == 0 &&
         g_recover_calls == 1 && board.identity == NULL);

  reset(); cfg = config();
  assert(raspi4b_i2c_board_initialize_board(&board, 1u,
                                             250000000u, 500000000u) == 0);
  assert(board.bus_number == 1u && board.clock.minimum_hz == 250000000u &&
         board.clock.maximum_hz == 500000000u &&
         g_captured.poll_limit == RASPI4B_I2C_BOARD_POLL_LIMIT &&
         g_captured.timeout_us == RASPI4B_I2C_BOARD_TIMEOUT_US &&
         g_captured.mutex_timeout_ms ==
           RASPI4B_I2C_BOARD_MUTEX_TIMEOUT_MS);
  assert(raspi4b_i2c_board_close(&board) == 0);
  reset(); g_board_clock_error = -ENODEV;
  assert(raspi4b_i2c_board_initialize_board(&board, 1u,
                                             250000000u, 500000000u) ==
         -ENODEV && board.identity == NULL);

  reset();
  assert(raspi4b_i2c_board_initialize_mux(&board, 0u, 250000000u,
                                          500000000u) == 0);
  assert(board.bus_number == 0u && board.resources.mux_node == 0x55 &&
         board.resources.mux_channel == 0u && g_mux_resource_calls == 1 &&
         g_mux_channel == 0u && g_captured.bus == 0u &&
         g_captured.original[0].pin == 0u &&
         g_captured.original[1].pin == 1u);
  assert(raspi4b_i2c_board_status(&board, &status) == 0 &&
         status.muxed && status.bus == 0u);
  assert(raspi4b_i2c_board_close(&board) == 0);
  reset();
  assert(raspi4b_i2c_board_initialize_mux(&board, 1u, 250000000u,
                                          500000000u) == 0);
  assert(board.resources.mux_channel == 1u && g_mux_channel == 1u &&
         g_captured.original[0].pin == 44u &&
         g_captured.original[1].pin == 45u &&
         raspi4b_i2c_board_close(&board) == 0);
  reset();
  assert(raspi4b_i2c_board_initialize_mux(&board, 2u, 250000000u,
                                          500000000u) == -EINVAL);
  reset(); cfg = config(); cfg.muxed = true;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL &&
         g_resource_calls == 0);
  reset(); cfg = config(); cfg.bus = 0u; cfg.muxed = true;
  cfg.mux_channel = 2u;
  assert(raspi4b_i2c_board_initialize(&board, &cfg) == -EINVAL &&
         g_resource_calls == 0);
  reset(); g_resource_error = -ENODEV;
  assert(raspi4b_i2c_board_initialize_mux(&board, 0u, 250000000u,
                                          500000000u) == -ENODEV &&
         board.identity == NULL);

  puts("Pi 4B I2C board provider tests passed.");
  return 0;
}
