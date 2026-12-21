/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_board.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/arm64/barriers.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_clock.h"
#include "raspi4b_i2c_board.h"
#include "raspi4b_pinctrl.h"

static bool valid(const struct raspi4b_i2c_board_s *board)
{
  return board != NULL && board->identity == board;
}

static bool bus_faulted(const struct raspi4b_i2c_board_s *board)
{
  return board->bus.fault || board->bus.master.core.fault ||
         board->bus.master.lock_fault || board->clock.fault;
}

static int direct_read(void *context, unsigned int offset, uint32_t *value)
{
  uintptr_t base = (uintptr_t)context;
  if (base == 0 || value == NULL || (offset & 3u) != 0 ||
      offset > BCM2711_BSC_SIZE - sizeof(uint32_t))
    {
      return -EINVAL;
    }
  *value = getreg32(base + offset);
  return 0;
}

static int direct_write(void *context, unsigned int offset, uint32_t value)
{
  uintptr_t base = (uintptr_t)context;
  if (base == 0 || (offset & 3u) != 0 ||
      offset > BCM2711_BSC_SIZE - sizeof(uint32_t))
    {
      return -EINVAL;
    }
  putreg32(value, base + offset);
  return 0;
}

static void direct_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static uint64_t direct_now_us(void *context)
{
  (void)context;
#if defined(__aarch64__)
  uint64_t count;
  uint64_t frequency;
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (count));
  __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (frequency));
  if (frequency == 0)
    {
      return 0;
    }
  return (count / frequency) * 1000000u +
         ((count % frequency) * 1000000u) / frequency;
#else
  return 0;
#endif
}

static void direct_relax(void *context)
{
  (void)context;
  up_udelay(1);
}

static uintptr_t direct_enter_transition(void *context)
{
  (void)context;
  return (uintptr_t)up_irq_save();
}

static void direct_leave_transition(void *context, uintptr_t token)
{
  (void)context;
  up_irq_restore((irqstate_t)token);
}

int raspi4b_i2c_board_initialize(
  struct raspi4b_i2c_board_s *board,
  const struct raspi4b_i2c_board_config_s *config)
{
  struct raspi4b_i2c_resources_s resources;
  struct raspi4b_i2c_bus_config_s bus;
  struct bcm2711_pinctrl_s *pinctrl;
  int ret;

  if (board == NULL || config == NULL || config->fdt == NULL ||
      config->fdt_size == 0 || config->bus > 6u ||
      config->cprman == NULL || config->parent_minimum_hz == 0 ||
      config->parent_minimum_hz > config->parent_maximum_hz ||
      config->poll_limit == 0 || config->poll_limit > 10000000u ||
      config->timeout_us == 0 || config->timeout_us > 1000000u ||
      config->mutex_timeout_ms == 0 || config->mutex_timeout_ms > 1000u ||
      (config->muxed &&
       (config->bus != 0u || config->mux_channel > 1u)))
    {
      return -EINVAL;
    }
  if (board->identity != NULL)
    {
      return -EBUSY;
    }
  memset(board, 0, sizeof(*board));

  ret = config->muxed ?
        raspi4b_i2c0mux_resources(config->fdt, config->fdt_size,
                                  config->mux_channel, &resources) :
        raspi4b_i2c_resources(config->fdt, config->fdt_size, config->bus,
                              &resources);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_pinctrl_enable_writes();
  if (ret == 0)
    {
      ret = raspi4b_pinctrl_controller(&pinctrl);
    }
  if (ret < 0 || pinctrl == NULL)
    {
      memset(board, 0, sizeof(*board));
      return ret < 0 ? ret : -ENODEV;
    }
  if (pinctrl->gpio == NULL || pinctrl->gpio->pinctrl != pinctrl ||
      resources.clock_id != BCM2711_CPRMAN_CLOCK_VPU)
    {
      memset(board, 0, sizeof(*board));
      return -EINVAL;
    }

  bus = (struct raspi4b_i2c_bus_config_s)
    {
      .fdt = config->fdt,
      .fdt_size = config->fdt_size,
      .bus = config->bus,
      .mmio_base = resources.base,
      .mmio_size = resources.size,
      .io =
        {
          direct_read, direct_write, direct_barrier, direct_now_us,
          direct_relax, direct_enter_transition, direct_leave_transition,
          (void *)resources.base
        },
      .pinctrl = pinctrl,
      .poll_limit = config->poll_limit,
      .timeout_us = config->timeout_us,
      .mutex_timeout_ms = config->mutex_timeout_ms
    };
  for (unsigned int i = 0; i < 2u; i++)
    {
      bus.original[i].pin = resources.pins[i].pin;
      ret = bcm2711_pinctrl_read(pinctrl, resources.pins[i].pin,
                                 &bus.original[i].state);
      if (ret < 0)
        {
          memset(board, 0, sizeof(*board));
          return ret;
        }
    }

  board->resources = resources;
  board->bus_number = config->bus;
  ret = raspi4b_i2c_vpu_clock_initialize(&board->clock, config->cprman,
                                         config->parent_minimum_hz,
                                         config->parent_maximum_hz);
  if (ret < 0)
    {
      memset(board, 0, sizeof(*board));
      return ret;
    }
  bus.platform = board->clock.platform;

  board->identity = board;
  ret = raspi4b_i2c_bus_initialize(&board->bus, &bus);
  if (ret < 0)
    {
      board->last_error = ret;
      if (board->bus.identity != NULL)
        {
          board->ready = true;
          board->fault = true;
          return ret;
        }
      memset(board, 0, sizeof(*board));
      return ret;
    }
  board->ready = true;
  return 0;
}

int raspi4b_i2c_board_close(struct raspi4b_i2c_board_s *board)
{
  int ret;
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault || bus_faulted(board))
    {
      board->fault = true;
      return -EUCLEAN;
    }
  ret = raspi4b_i2c_bus_close(&board->bus);
  if (ret < 0)
    {
      board->last_error = ret;
      board->fault = true;
      return ret;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int raspi4b_i2c_board_recover_close(struct raspi4b_i2c_board_s *board)
{
  int ret;
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (!board->fault && !bus_faulted(board))
    {
      return -EINVAL;
    }
  ret = raspi4b_i2c_bus_recover_close(&board->bus);
  if (ret < 0)
    {
      board->last_error = ret;
      board->fault = true;
      return ret;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int raspi4b_i2c_board_status(
  const struct raspi4b_i2c_board_s *board,
  struct raspi4b_i2c_board_status_s *status)
{
  if (status == NULL)
    {
      return -EINVAL;
    }
  if (!valid(board))
    {
      return -ENODEV;
    }
  struct raspi4b_i2c_board_status_s result;
  memset(&result, 0, sizeof(result));
  result.parent_minimum_hz = board->clock.minimum_hz;
  result.parent_maximum_hz = board->clock.maximum_hz;
  result.observed_hz = board->clock.observed_hz;
  result.bus = board->bus_number;
  result.last_error = board->last_error;
  result.open = true;
  result.ready = board->ready && board->bus.ready;
  result.acquired = board->clock.acquired;
  result.muxed = board->resources.mux_node >= 0;
  result.fault = board->fault || bus_faulted(board);
  *status = result;
  return 0;
}

#ifdef CONFIG_RASPI4B_I2C_BOARD
int raspi4b_i2c_board_initialize_board(
  struct raspi4b_i2c_board_s *board, unsigned int bus,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz)
{
  struct bcm2711_cprman_s *cprman;
  if (board == NULL || bus > 6u || parent_minimum_hz == 0 ||
      parent_minimum_hz > parent_maximum_hz)
    {
      return -EINVAL;
    }
  int ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }
  struct raspi4b_i2c_board_config_s config =
    {
      .fdt = fdt_get(),
      .fdt_size = fdt_get_size(),
      .bus = bus,
      .cprman = cprman,
      .parent_minimum_hz = parent_minimum_hz,
      .parent_maximum_hz = parent_maximum_hz,
      .poll_limit = RASPI4B_I2C_BOARD_POLL_LIMIT,
      .timeout_us = RASPI4B_I2C_BOARD_TIMEOUT_US,
      .mutex_timeout_ms = RASPI4B_I2C_BOARD_MUTEX_TIMEOUT_MS
    };
  return raspi4b_i2c_board_initialize(board, &config);
}

int raspi4b_i2c_board_initialize_mux(
  struct raspi4b_i2c_board_s *board, unsigned int channel,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz)
{
  struct bcm2711_cprman_s *cprman;
  if (board == NULL || channel > 1u || parent_minimum_hz == 0 ||
      parent_minimum_hz > parent_maximum_hz)
    {
      return -EINVAL;
    }
  int ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }
  struct raspi4b_i2c_board_config_s config =
    {
      .fdt = fdt_get(),
      .fdt_size = fdt_get_size(),
      .bus = 0u,
      .cprman = cprman,
      .parent_minimum_hz = parent_minimum_hz,
      .parent_maximum_hz = parent_maximum_hz,
      .poll_limit = RASPI4B_I2C_BOARD_POLL_LIMIT,
      .timeout_us = RASPI4B_I2C_BOARD_TIMEOUT_US,
      .mutex_timeout_ms = RASPI4B_I2C_BOARD_MUTEX_TIMEOUT_MS,
      .muxed = true,
      .mux_channel = channel
    };
  return raspi4b_i2c_board_initialize(board, &config);
}
#endif
