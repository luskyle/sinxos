/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_aux_spi_board.h"

static uint32_t g_aux_regs[2];
static uint32_t g_spi_regs[BCM2711_AUX_SPI_SIZE / sizeof(uint32_t)];
static struct bcm2711_gpio_s g_gpio;
static struct bcm2711_pinctrl_s g_pinctrl;
static struct bcm2711_cprman_s g_cprman;
static struct bcm2711_cprman_clock_info_s g_clock_info;
static struct raspi4b_aux_spi_resources_s g_resources;
static struct raspi4b_aux_spi_bus_config_s g_captured;
static const void *g_fdt = (const void *)0x1000u;
static int g_enable_error;
static int g_controller_error;
static int g_read_error;
static int g_resource_error;
static int g_bus_error;
static int g_bus_cleanup_error;
static bool g_bus_retained;
static int g_close_error;
static int g_recover_error;
static int g_clock_error;
static int g_board_clock_error;
static int g_timing_result;
static unsigned int g_resource_calls;
static unsigned int g_fixed_calls;
static unsigned int g_ceiling_calls;
static unsigned int g_close_calls;
static unsigned int g_recover_calls;
static unsigned int g_clock_calls;
static unsigned int g_relax_calls;
static unsigned int g_timing_calls;
static unsigned int g_last_timing_cs;
static bool g_last_timing_asserted;

const void *fdt_get(void) { return g_fdt; }
unsigned int fdt_get_size(void) { return 100u; }

static bool in_range(uintptr_t address, const void *base, size_t size)
{
  uintptr_t start = (uintptr_t)base;
  return address >= start && address + sizeof(uint32_t) <= start + size &&
         ((address - start) & 3u) == 0;
}

uint32_t getreg32(unsigned long address)
{
  if (in_range(address, g_aux_regs, sizeof(g_aux_regs)))
    {
      return g_aux_regs[((uintptr_t)address - (uintptr_t)g_aux_regs) / 4u];
    }
  assert(in_range(address, g_spi_regs, sizeof(g_spi_regs)));
  return g_spi_regs[((uintptr_t)address - (uintptr_t)g_spi_regs) / 4u];
}

void putreg32(uint32_t value, unsigned long address)
{
  if (in_range(address, g_aux_regs, sizeof(g_aux_regs)))
    {
      g_aux_regs[((uintptr_t)address - (uintptr_t)g_aux_regs) / 4u] = value;
      return;
    }
  assert(in_range(address, g_spi_regs, sizeof(g_spi_regs)));
  g_spi_regs[((uintptr_t)address - (uintptr_t)g_spi_regs) / 4u] = value;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 1u);
  g_relax_calls++;
}

int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman)
{
  if (g_board_clock_error < 0) return g_board_clock_error;
  *cprman = &g_cprman;
  return 0;
}

int raspi4b_pinctrl_enable_writes(void) { return g_enable_error; }

int raspi4b_pinctrl_controller(struct bcm2711_pinctrl_s **controller)
{
  if (g_controller_error < 0) return g_controller_error;
  *controller = &g_pinctrl;
  return 0;
}

int bcm2711_pinctrl_read(struct bcm2711_pinctrl_s *pinctrl,
                         unsigned int pin, struct bcm2711_pin_state_s *state)
{
  assert(pinctrl == &g_pinctrl && state != NULL);
  assert((pin >= 19u && pin <= 21u) || pin == 7u || pin == 8u);
  if (g_read_error < 0) return g_read_error;
  memset(state, 0, sizeof(*state));
  return 0;
}

int raspi4b_aux_spi_resources(const void *fdt, unsigned int fdt_size,
                               unsigned int bus,
                               struct raspi4b_aux_spi_resources_s *resources)
{
  assert(fdt == g_fdt && fdt_size == 100u && bus == 1u && resources != NULL);
  g_resource_calls++;
  if (g_resource_error < 0) return g_resource_error;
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
  if (g_clock_error < 0) return g_clock_error;
  *info = g_clock_info;
  return 0;
}

static int bus_initialize_common(struct raspi4b_aux_spi_bus_s *bus,
                                 const struct raspi4b_aux_spi_bus_config_s *config,
                                 bool ceiling)
{
  assert(bus != NULL && config != NULL);
  g_captured = *config;
  bus->platform = config->platform;
  bus->resources = g_resources;
  bus->io = config->io;
  bus->platform_started = true;
  if (ceiling) g_ceiling_calls++; else g_fixed_calls++;
  uint32_t parent = 0;
  int ret = config->platform.acquire(config->platform.context, &g_resources,
                                     &parent);
  if (ret < 0) return ret;
  if (g_bus_error < 0)
    {
      if (g_bus_retained)
        {
          bus->identity = bus;
          bus->error = g_bus_error;
          return g_bus_error;
        }
      ret = config->platform.release(config->platform.context);
      return ret < 0 ? ret : g_bus_error;
    }
  bus->identity = bus;
  bus->ready = true;
  bus->parent_hz = parent;
  bus->parent_is_ceiling = ceiling;
  return 0;
}

int raspi4b_aux_spi_bus_initialize(
  struct raspi4b_aux_spi_bus_s *bus,
  const struct raspi4b_aux_spi_bus_config_s *config)
{
  return bus_initialize_common(bus, config, false);
}

int raspi4b_aux_spi_bus_initialize_ceiling(
  struct raspi4b_aux_spi_bus_s *bus,
  const struct raspi4b_aux_spi_bus_config_s *config)
{
  return bus_initialize_common(bus, config, true);
}

int raspi4b_aux_spi_bus_close(struct raspi4b_aux_spi_bus_s *bus)
{
  assert(bus != NULL && bus->identity == bus);
  g_close_calls++;
  if (g_close_error < 0)
    {
      bus->fault = true;
      return g_close_error;
    }
  int ret = bus->platform.release(bus->platform.context);
  if (ret < 0)
    {
      bus->fault = true;
      return ret;
    }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

int raspi4b_aux_spi_bus_recover_close(struct raspi4b_aux_spi_bus_s *bus)
{
  assert(bus != NULL && bus->identity == bus);
  g_recover_calls++;
  if (g_recover_error < 0)
    {
      bus->fault = true;
      return g_recover_error;
    }
  int ret = bus->platform.release(bus->platform.context);
  if (ret < 0)
    {
      bus->fault = true;
      return ret;
    }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

static int timing(void *context, unsigned int chip_select, bool asserted)
{
  assert(context == (void *)0x5678u);
  g_timing_calls++;
  g_last_timing_cs = chip_select;
  g_last_timing_asserted = asserted;
  return g_timing_result;
}

static void reset(void)
{
  memset(g_aux_regs, 0, sizeof(g_aux_regs));
  memset(g_spi_regs, 0, sizeof(g_spi_regs));
  memset(&g_gpio, 0, sizeof(g_gpio));
  memset(&g_pinctrl, 0, sizeof(g_pinctrl));
  memset(&g_cprman, 0, sizeof(g_cprman));
  memset(&g_resources, 0, sizeof(g_resources));
  memset(&g_captured, 0, sizeof(g_captured));
  g_aux_regs[1] = 0x5u; /* mini UART + SPI2 set, SPI1 clear. */
  g_gpio.pinctrl = &g_pinctrl;
  g_pinctrl.gpio = &g_gpio;
  g_cprman.identity = &g_cprman;
  g_cprman.base = (volatile uint32_t *)0x12340000u;
  g_cprman.size = BCM2711_CPRMAN_MIN_SIZE;
  g_cprman.oscillator_hz = 54000000u;
  g_clock_info = (struct bcm2711_cprman_clock_info_s)
    { .enabled = true, .source = 5, .parent_hz = 500000000u,
      .rate_hz = 300000000u };
  g_resources = (struct raspi4b_aux_spi_resources_s)
    {
      .base = (uintptr_t)g_spi_regs,
      .size = BCM2711_AUX_SPI_SIZE,
      .aux_base = (uintptr_t)g_aux_regs,
      .aux_size = 2u * sizeof(uint32_t),
      .gpio_base = 0xfe200000u,
      .gpio_size = 0xb4u,
      .bus = 1u,
      .irq = 93u,
      .clock_id = BCM2835_AUX_SPI1_GATE,
      .aux_enable_mask = 1u << BCM2835_AUX_SPI1_GATE,
      .chip_select_mask = 3u,
      .cs_pin_mask = (UINT64_C(1) << 7) | (UINT64_C(1) << 8),
      .num_cs = 2u,
      .device_mask = 3u,
      .signal_mask = 7u,
      .cs_gpios = { 7u, 8u, 0 },
      .signals = { { 19u, 4u, 0u, false }, { 20u, 4u, 0u, false },
                   { 21u, 4u, 0u, false } },
      .devices = { { .node = 1, .maximum_frequency = 1000000u,
                     .gpio_pin = 7u, .mode = 0 },
                   { .node = 2, .maximum_frequency = 4000000u,
                     .gpio_pin = 8u, .mode = 2 } }
    };
  g_enable_error = 0;
  g_controller_error = 0;
  g_read_error = 0;
  g_resource_error = 0;
  g_bus_error = 0;
  g_bus_cleanup_error = 0;
  g_bus_retained = false;
  g_close_error = 0;
  g_recover_error = 0;
  g_clock_error = 0;
  g_board_clock_error = 0;
  g_timing_result = 0;
  g_resource_calls = 0;
  g_fixed_calls = 0;
  g_ceiling_calls = 0;
  g_close_calls = 0;
  g_recover_calls = 0;
  g_clock_calls = 0;
  g_relax_calls = 0;
  g_timing_calls = 0;
  g_last_timing_cs = 99u;
  g_last_timing_asserted = false;
}

static struct raspi4b_aux_spi_board_config_s config(void)
{
  return (struct raspi4b_aux_spi_board_config_s)
    {
      .fdt = g_fdt,
      .fdt_size = 100u,
      .bus = 1u,
      .cprman = &g_cprman,
      .parent_minimum_hz = 250000000u,
      .parent_maximum_hz = 500000000u,
      .poll_limit = 50000u,
      .cs_latch_known_mask = 3u,
      .cs_latch_value_mask = 2u,
      .select_timing = timing,
      .timing_context = (void *)0x5678u
    };
}

int main(void)
{
  struct raspi4b_aux_spi_board_s board = { 0 };
  struct raspi4b_aux_spi_board_status_s status;
  struct raspi4b_aux_spi_board_status_s untouched;
  struct raspi4b_aux_spi_board_config_s cfg;
  uint32_t value = 0;

  reset(); cfg = config();
  assert(raspi4b_aux_spi_board_initialize(NULL, &cfg) == -EINVAL);
  assert(raspi4b_aux_spi_board_initialize(&board, NULL) == -EINVAL);
  cfg.fdt = NULL; assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL);
  cfg=config(); cfg.bus=2u; assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL);
  cfg=config(); cfg.cprman=NULL; assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL);
  cfg=config(); cfg.parent_minimum_hz=0u; assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL);
  cfg=config(); cfg.parent_minimum_hz=500000001u; assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL);
  cfg=config(); cfg.poll_limit=31u; assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL);
  cfg=config(); cfg.poll_limit=10000001u; assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL);
  cfg=config(); cfg.select_timing=NULL; assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL);
  assert(g_resource_calls == 0);

  memset(&status,0xaa,sizeof(status)); untouched=status;
  assert(raspi4b_aux_spi_board_status(NULL,&status)==-ENODEV);
  assert(raspi4b_aux_spi_board_status(&board,NULL)==-EINVAL);
  assert(raspi4b_aux_spi_board_status(&board,&status)==-ENODEV);
  assert(memcmp(&status,&untouched,sizeof(status))==0);

  reset(); cfg=config(); cfg.cs_latch_known_mask=1u;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL);
  reset(); cfg=config(); cfg.cs_latch_value_mask=4u;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL);
  reset(); cfg=config(); g_resources.aux_enable_mask=1u;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL &&
         board.identity==NULL);
  reset(); cfg=config(); g_resources.clock_id=BCM2835_AUX_SPI2_GATE;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EINVAL &&
         board.identity==NULL);
  reset(); cfg=config(); g_resource_error=-ENOENT;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-ENOENT);
  reset(); cfg=config(); g_enable_error=-EBUSY;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EBUSY);
  reset(); cfg=config(); g_controller_error=-ENODEV;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-ENODEV);
  reset(); cfg=config(); g_read_error=-EIO;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EIO &&
         g_aux_regs[1]==0x5u);

  reset(); cfg=config(); g_clock_error=-EAGAIN;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EAGAIN &&
         board.identity==NULL && g_aux_regs[1]==0x5u);

  reset(); cfg=config(); g_bus_error=-EIO;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EIO &&
         board.identity==NULL && g_aux_regs[1]==0x5u);

  reset(); cfg=config(); g_bus_error=-EUCLEAN; g_bus_retained=true;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EUCLEAN);
  assert(board.identity==&board && board.fault && board.ready);
  assert(g_aux_regs[1]==0x7u);
  assert(raspi4b_aux_spi_board_status(&board,&status)==0);
  assert(status.open && !status.ready && status.fault && status.acquired &&
         status.gate_enabled);
  assert(raspi4b_aux_spi_board_close(&board)==-EUCLEAN);
  assert(raspi4b_aux_spi_board_recover_close(&board)==0);
  assert(g_recover_calls==1 && board.identity==NULL && g_aux_regs[1]==0x5u);

  reset(); cfg=config();
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==0);
  assert(board.identity==&board && board.ready && !board.fault &&
         board.vpu_acquired && board.gate.enabled);
  assert(g_aux_regs[1]==0x7u && g_ceiling_calls==1 && g_fixed_calls==0);
  assert(g_captured.fdt==g_fdt && g_captured.fdt_size==100u &&
         g_captured.bus==1u &&
         g_captured.mmio_base==(uintptr_t)g_spi_regs &&
         g_captured.mmio_size==BCM2711_AUX_SPI_SIZE &&
         g_captured.pinctrl==&g_pinctrl && g_captured.cs_mask==3u &&
         g_captured.poll_limit==50000u);
  assert(g_captured.original_cs[0].pin==7u &&
         g_captured.original_cs[0].state.latch_known &&
         !g_captured.original_cs[0].state.latch_value &&
         g_captured.original_cs[1].pin==8u &&
         g_captured.original_cs[1].state.latch_known &&
         g_captured.original_cs[1].state.latch_value);
  assert(g_captured.original[0].pin==19u &&
         g_captured.original[1].pin==20u &&
         g_captured.original[2].pin==21u);
  assert(g_captured.io.read!=NULL && g_captured.io.write!=NULL &&
         g_captured.io.barrier!=NULL && g_captured.io.now_us!=NULL &&
         g_captured.io.relax!=NULL &&
         g_captured.io.context==(void*)g_spi_regs);
  assert(g_captured.platform.acquire!=NULL &&
         g_captured.platform.release!=NULL &&
         g_captured.platform.select_timing!=NULL &&
         g_captured.platform.context==&board);
  assert(board.bus.parent_hz==500000000u && board.bus.parent_is_ceiling);

  assert(g_captured.io.write(g_captured.io.context,4u,0x12345678u)==0);
  assert(g_captured.io.read(g_captured.io.context,4u,&value)==0 &&
         value==0x12345678u);
  assert(g_captured.io.read(g_captured.io.context,BCM2711_AUX_SPI_SIZE,
                            &value)==-EINVAL);
  assert(g_captured.io.write(g_captured.io.context,1u,0)==-EINVAL);
  g_captured.io.barrier(g_captured.io.context);
  g_captured.io.relax(g_captured.io.context);
  assert(g_relax_calls==1 && g_captured.io.now_us(g_captured.io.context)==0);

  assert(g_captured.platform.acquire(g_captured.platform.context,
                                     &g_resources,&value)==-EBUSY);
  assert(g_captured.platform.select_timing(g_captured.platform.context,
                                           1u,true)==0);
  assert(g_timing_calls==1 && g_last_timing_cs==1u &&
         g_last_timing_asserted);
  g_timing_result=-EAGAIN;
  assert(g_captured.platform.select_timing(g_captured.platform.context,
                                           0u,false)==-EAGAIN);
  g_timing_result=1;
  assert(g_captured.platform.select_timing(g_captured.platform.context,
                                           0u,false)==-EIO);
  g_timing_result=0;
  assert(g_captured.platform.select_timing(g_captured.platform.context,
                                           2u,false)==-EINVAL);

  assert(raspi4b_aux_spi_board_status(&board,&status)==0);
  assert(status.open && status.ready && status.acquired && status.gate_enabled &&
         status.parent_is_ceiling && !status.fault && status.bus==1u &&
         status.parent_minimum_hz==250000000u &&
         status.parent_maximum_hz==500000000u &&
         status.observed_hz==300000000u);
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-EBUSY);
  assert(raspi4b_aux_spi_board_recover_close(&board)==-EINVAL &&
         g_recover_calls==0);
  assert(raspi4b_aux_spi_board_close(&board)==0 &&
         board.identity==NULL && g_aux_regs[1]==0x5u && g_close_calls==1);

  reset(); cfg=config(); cfg.parent_minimum_hz=400000000u;
  cfg.parent_maximum_hz=400000000u; g_clock_info.rate_hz=400000000u;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==0);
  assert(g_fixed_calls==1 && g_ceiling_calls==0 &&
         board.bus.parent_hz==400000000u && !board.bus.parent_is_ceiling);
  assert(raspi4b_aux_spi_board_close(&board)==0);

  reset(); cfg=config(); g_clock_info.rate_hz=600000000u;
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==-ERANGE &&
         board.identity==NULL && g_aux_regs[1]==0x5u);

  reset(); cfg=config();
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==0);
  g_aux_regs[1] ^= 1u << BCM2835_AUX_SPI2_GATE;
  assert(raspi4b_aux_spi_board_close(&board)==-EUCLEAN);
  assert(board.identity==&board && board.fault && g_aux_regs[1]==0x3u);
  g_aux_regs[1] ^= 1u << BCM2835_AUX_SPI2_GATE;
  assert(raspi4b_aux_spi_board_recover_close(&board)==0);
  assert(board.identity==NULL && g_aux_regs[1]==0x5u);

  reset(); cfg=config();
  assert(raspi4b_aux_spi_board_initialize(&board,&cfg)==0);
  g_close_error=-EIO;
  assert(raspi4b_aux_spi_board_close(&board)==-EIO && board.fault &&
         g_aux_regs[1]==0x7u);
  assert(raspi4b_aux_spi_board_close(&board)==-EUCLEAN);
  g_close_error=0;
  assert(raspi4b_aux_spi_board_recover_close(&board)==0 &&
         board.identity==NULL && g_aux_regs[1]==0x5u);

  reset();
  assert(raspi4b_aux_spi_board_initialize_board(&board,250000000u,500000000u,
                                                 3u,2u,timing,(void*)0x5678u)==0);
  assert(board.bus_number==1u &&
         g_captured.poll_limit==RASPI4B_AUX_SPI_BOARD_POLL_LIMIT &&
         g_captured.cs_mask==3u);
  assert(raspi4b_aux_spi_board_close(&board)==0);
  reset(); g_board_clock_error=-ENODEV;
  assert(raspi4b_aux_spi_board_initialize_board(&board,250000000u,500000000u,
                                                 3u,2u,timing,(void*)0x5678u)==
         -ENODEV);

  puts("Pi 4B AUX SPI board provider tests passed.");
  return 0;
}
