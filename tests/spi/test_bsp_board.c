/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_spi_board.h"

static uint32_t g_fake_regs[BCM2711_SPI_SIZE / sizeof(uint32_t)];
static struct bcm2711_gpio_s g_gpio;
static struct bcm2711_pinctrl_s g_pinctrl;
static struct bcm2711_cprman_s g_cprman;
static struct bcm2711_cprman_clock_info_s g_clock_info;
static struct raspi4b_spi_resources_s g_resources;
static struct raspi4b_spi_bus_config_s g_captured;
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
static unsigned int g_fixed_calls;
static unsigned int g_ceiling_calls;
static unsigned int g_close_calls;
static unsigned int g_recover_calls;
static unsigned int g_clock_calls;
static unsigned int g_relax_calls;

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
  assert(pinctrl == &g_pinctrl && pin >= 7u && pin <= 11u && state != NULL);
  if (g_read_error < 0)
    {
      return g_read_error;
    }
  state->function = 4u;
  state->pull = pin == 9u ? 1u : 0u;
  state->latch_known = false;
  state->latch_value = false;
  return 0;
}

int raspi4b_spi_resources(const void *fdt, unsigned int fdt_size,
                           unsigned int bus,
                           struct raspi4b_spi_resources_s *resources)
{
  assert(fdt == g_fdt && fdt_size == 100u && bus == 0u && resources != NULL);
  g_resource_calls++;
  if (g_resource_error < 0)
    {
      return g_resource_error;
    }
  *resources = g_resources;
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

static int bus_initialize_common(struct raspi4b_spi_bus_s *bus,
                                 const struct raspi4b_spi_bus_config_s *config,
                                 bool ceiling)
{
  assert(bus != NULL && config != NULL);
  g_captured = *config;
  if (ceiling) g_ceiling_calls++;
  else g_fixed_calls++;
  if (g_bus_error < 0)
    {
      if (g_bus_retained)
        {
          bus->identity = bus;
          bus->error = g_bus_error;
          bus->parent_is_ceiling = ceiling;
        }
      return g_bus_error;
    }
  uint32_t parent = 0;
  int ret = config->platform.acquire(config->platform.context, &g_resources,
                                     &parent);
  if (ret < 0)
    {
      return ret;
    }
  bus->identity = bus;
  bus->ready = true;
  bus->parent_hz = parent;
  bus->parent_is_ceiling = ceiling;
  return 0;
}

int raspi4b_spi_bus_initialize(struct raspi4b_spi_bus_s *bus,
                               const struct raspi4b_spi_bus_config_s *config)
{
  return bus_initialize_common(bus, config, false);
}

int raspi4b_spi_bus_initialize_ceiling(
  struct raspi4b_spi_bus_s *bus,
  const struct raspi4b_spi_bus_config_s *config)
{
  return bus_initialize_common(bus, config, true);
}

int raspi4b_spi_bus_close(struct raspi4b_spi_bus_s *bus)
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

int raspi4b_spi_bus_recover_close(struct raspi4b_spi_bus_s *bus)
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
  g_resources = (struct raspi4b_spi_resources_s)
    {
      .base = (uintptr_t)g_fake_regs,
      .size = 0x200u,
      .gpio_base = 0xfe200000u,
      .gpio_size = 0xb4u,
      .bus = 0u,
      .irq = 118u,
      .clock_id = BCM2711_CPRMAN_CLOCK_VPU,
      .num_cs = 2u,
      .device_mask = 3u,
      .signal_mask = 0x1fu,
      .signals =
        {
          { 9u, 4u, 1u, true },
          { 10u, 4u, 0u, false },
          { 11u, 4u, 0u, false },
          { 7u, 4u, 0u, false },
          { 8u, 4u, 0u, false }
        },
      .devices =
        {
          { .node = 1, .maximum_frequency = 1000000u, .mode = 0 },
          { .node = 2, .maximum_frequency = 5000000u, .mode = 3 }
        }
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
  g_fixed_calls = 0;
  g_ceiling_calls = 0;
  g_close_calls = 0;
  g_recover_calls = 0;
  g_clock_calls = 0;
  g_relax_calls = 0;
}

static struct raspi4b_spi_board_config_s config(void)
{
  return (struct raspi4b_spi_board_config_s)
    {
      .fdt = g_fdt,
      .fdt_size = 100u,
      .bus = 0u,
      .cprman = &g_cprman,
      .parent_minimum_hz = 250000000u,
      .parent_maximum_hz = 500000000u,
      .device_id = { 0x23450007u, 0xabcdef03u },
      .poll_limit = 50000u,
      .timeout_us = 100000u,
      .mutex_timeout_ms = 100u
    };
}

int main(void)
{
  struct raspi4b_spi_board_s board = { 0 };
  struct raspi4b_spi_board_status_s status;
  struct raspi4b_spi_board_status_s untouched;
  struct raspi4b_spi_board_config_s cfg;
  uint32_t value = 0;

  reset();
  cfg = config();
  assert(raspi4b_spi_board_initialize(NULL, &cfg) == -EINVAL);
  assert(raspi4b_spi_board_initialize(&board, NULL) == -EINVAL);
  cfg.fdt = NULL;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.bus = 7u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.cprman = NULL;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.parent_minimum_hz = 0u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.parent_minimum_hz = 500000001u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.poll_limit = 31u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.poll_limit = 10000001u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.timeout_us = 0u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.timeout_us = 1000001u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.mutex_timeout_ms = 0u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  cfg = config(); cfg.mutex_timeout_ms = 1001u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL);
  assert(g_resource_calls == 0);

  memset(&status, 0xaa, sizeof(status));
  untouched = status;
  assert(raspi4b_spi_board_status(NULL, &status) == -ENODEV);
  assert(raspi4b_spi_board_status(&board, NULL) == -EINVAL);
  assert(raspi4b_spi_board_status(&board, &status) == -ENODEV);
  assert(memcmp(&status, &untouched, sizeof(status)) == 0);

  reset(); cfg = config(); g_resource_error = -ENOENT;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -ENOENT &&
         board.identity == NULL);
  reset(); cfg = config(); g_enable_error = -EBUSY;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EBUSY &&
         board.identity == NULL);
  reset(); cfg = config(); g_controller_error = -ENODEV;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -ENODEV &&
         board.identity == NULL);
  reset(); cfg = config(); g_read_error = -EIO;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EIO &&
         board.identity == NULL);
  reset(); cfg = config(); g_cprman.identity = NULL;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EINVAL &&
         board.identity == NULL);
  reset(); cfg = config(); g_bus_error = -EIO;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EIO &&
         board.identity == NULL);

  reset(); cfg = config(); g_bus_error = -EUCLEAN;
  g_bus_retained = true;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EUCLEAN);
  assert(board.identity == &board && board.ready && board.fault &&
         board.last_error == -EUCLEAN);
  assert(raspi4b_spi_board_status(&board, &status) == 0);
  assert(status.open && !status.ready && status.fault &&
         status.last_error == -EUCLEAN);
  assert(raspi4b_spi_board_close(&board) == -EUCLEAN &&
         g_close_calls == 0);
  assert(raspi4b_spi_board_recover_close(&board) == 0 &&
         g_recover_calls == 1 && board.identity == NULL);

  reset(); cfg = config();
  assert(raspi4b_spi_board_initialize(&board, &cfg) == 0);
  assert(board.identity == &board && board.ready && !board.fault &&
         board.bus_number == 0u && board.clock.acquired &&
         board.clock.observed_hz == 300000000u);
  assert(g_ceiling_calls == 1 && g_fixed_calls == 0 && g_clock_calls == 1);
  assert(g_captured.fdt == g_fdt && g_captured.fdt_size == 100u &&
         g_captured.bus == 0u &&
         g_captured.mmio_base == (uintptr_t)g_fake_regs &&
         g_captured.mmio_size == 0x200u && g_captured.pinctrl == &g_pinctrl &&
         g_captured.device_mask == 3u &&
         g_captured.device_id[0] == 0x23450007u &&
         g_captured.device_id[1] == 0xabcdef03u &&
         g_captured.poll_limit == 50000u &&
         g_captured.timeout_us == 100000u &&
         g_captured.mutex_timeout_ms == 100u);
  unsigned int pins[] = { 9u, 10u, 11u, 7u, 8u };
  for (unsigned int i = 0; i < RASPI4B_SPI_SIGNAL_COUNT; i++)
    {
      assert(g_captured.original[i].pin == pins[i] &&
             g_captured.original[i].state.function == 4u);
    }
  assert(g_captured.original[0].state.pull == 1u &&
         g_captured.original[1].state.pull == 0u);
  assert(g_captured.io.read != NULL && g_captured.io.write != NULL &&
         g_captured.io.barrier != NULL && g_captured.io.now_us != NULL &&
         g_captured.io.relax != NULL &&
         g_captured.io.context == (void *)g_fake_regs);
  assert(g_captured.platform.context == &board.clock &&
         board.bus.parent_hz == 500000000u && board.bus.parent_is_ceiling);

  assert(g_captured.io.write(g_captured.io.context, 4u, 0x12345678u) == 0);
  assert(g_captured.io.read(g_captured.io.context, 4u, &value) == 0 &&
         value == 0x12345678u);
  assert(g_captured.io.read(g_captured.io.context, BCM2711_SPI_SIZE,
                            &value) == -EINVAL);
  assert(g_captured.io.write(g_captured.io.context, 1u, 0u) == -EINVAL);
  g_captured.io.barrier(g_captured.io.context);
  g_captured.io.relax(g_captured.io.context);
  assert(g_relax_calls == 1);
  assert(g_captured.io.now_us(g_captured.io.context) == 0);

  assert(raspi4b_spi_board_status(&board, &status) == 0);
  assert(status.open && status.ready && status.acquired &&
         status.parent_is_ceiling && !status.fault && status.bus == 0u &&
         status.parent_minimum_hz == 250000000u &&
         status.parent_maximum_hz == 500000000u &&
         status.observed_hz == 300000000u && status.last_error == 0);
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -EBUSY);
  assert(raspi4b_spi_board_recover_close(&board) == -EINVAL &&
         g_recover_calls == 0);
  assert(raspi4b_spi_board_close(&board) == 0 &&
         g_close_calls == 1 && board.identity == NULL);

  reset(); cfg = config(); cfg.parent_minimum_hz = 400000000u;
  cfg.parent_maximum_hz = 400000000u; g_clock_info.rate_hz = 400000000u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == 0);
  assert(g_fixed_calls == 1 && g_ceiling_calls == 0 &&
         board.bus.parent_hz == 400000000u &&
         !board.bus.parent_is_ceiling);
  assert(raspi4b_spi_board_close(&board) == 0);

  reset(); cfg = config(); g_clock_info.rate_hz = 600000000u;
  assert(raspi4b_spi_board_initialize(&board, &cfg) == -ERANGE &&
         board.identity == NULL);

  reset(); cfg = config();
  assert(raspi4b_spi_board_initialize(&board, &cfg) == 0);
  board.bus.fault = true;
  assert(raspi4b_spi_board_close(&board) == -EUCLEAN &&
         g_close_calls == 0 && board.fault);
  board.bus.fault = false;
  assert(raspi4b_spi_board_recover_close(&board) == 0 &&
         g_recover_calls == 1 && board.identity == NULL);

  reset(); cfg = config();
  assert(raspi4b_spi_board_initialize(&board, &cfg) == 0);
  g_close_error = -EIO;
  assert(raspi4b_spi_board_close(&board) == -EIO &&
         board.identity == &board && board.fault &&
         board.last_error == -EIO);
  assert(raspi4b_spi_board_close(&board) == -EUCLEAN &&
         g_close_calls == 1);
  g_close_error = 0;
  assert(raspi4b_spi_board_recover_close(&board) == 0 &&
         g_recover_calls == 1 && board.identity == NULL);

  reset(); cfg = config();
  uint32_t ids[] = { 0x11111111u, 0x22222222u };
  assert(raspi4b_spi_board_initialize_board(&board, 0u, ids,
                                             250000000u, 500000000u) == 0);
  assert(board.bus_number == 0u && g_captured.device_id[0] == ids[0] &&
         g_captured.device_id[1] == ids[1] &&
         g_captured.poll_limit == RASPI4B_SPI_BOARD_POLL_LIMIT &&
         g_captured.timeout_us == RASPI4B_SPI_BOARD_TIMEOUT_US &&
         g_captured.mutex_timeout_ms == RASPI4B_SPI_BOARD_MUTEX_TIMEOUT_MS);
  assert(raspi4b_spi_board_close(&board) == 0);
  reset(); g_board_clock_error = -ENODEV;
  assert(raspi4b_spi_board_initialize_board(&board, 0u, ids,
                                             250000000u, 500000000u) ==
         -ENODEV && board.identity == NULL);

  puts("Pi 4B SPI board provider tests passed.");
  return 0;
}
