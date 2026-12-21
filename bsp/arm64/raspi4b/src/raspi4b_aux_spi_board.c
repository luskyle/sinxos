/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_spi_board.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/arm64/barriers.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_aux_spi_board.h"
#include "raspi4b_clock.h"
#include "raspi4b_pinctrl.h"
#include "raspi4b_vpu_range.h"

static bool valid(const struct raspi4b_aux_spi_board_s *board)
{
  return board != NULL && board->identity == board;
}

static bool faulted(const struct raspi4b_aux_spi_board_s *board)
{
  return board->bus.fault || board->bus.core.fault ||
         board->bus.cleanup_error != 0 || board->gate_controller.fault ||
         board->vpu_fault;
}

static int direct_read(void *context, unsigned int offset, uint32_t *value)
{
  uintptr_t base = (uintptr_t)context;
  if (base == 0 || value == NULL || (offset & 3u) != 0 ||
      offset > BCM2711_AUX_SPI_SIZE - sizeof(uint32_t))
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
      offset > BCM2711_AUX_SPI_SIZE - sizeof(uint32_t))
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

static int aux_read(void *context, unsigned int offset, uint32_t *value)
{
  uintptr_t base = (uintptr_t)context;
  if (base == 0 || offset != BCM2835_AUX_GATE_REGISTER || value == NULL)
    {
      return -EINVAL;
    }
  *value = getreg32(base + offset);
  return 0;
}

static int aux_write(void *context, unsigned int offset, uint32_t value)
{
  uintptr_t base = (uintptr_t)context;
  if (base == 0 || offset != BCM2835_AUX_GATE_REGISTER)
    {
      return -EINVAL;
    }
  putreg32(value, base + offset);
  return 0;
}

static void aux_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static int vpu_observe(struct raspi4b_aux_spi_board_s *board,
                       uint32_t *observed)
{
  int ret = raspi4b_vpu_range_observe(board->cprman,
                                      board->parent_minimum_hz,
                                      board->parent_maximum_hz, observed);
  board->vpu_fault = ret < 0;
  return ret;
}

static int platform_acquire(void *context,
                            const struct raspi4b_aux_spi_resources_s *resources,
                            uint32_t *parent_hz)
{
  struct raspi4b_aux_spi_board_s *board = context;
  uint32_t observed;
  int ret;
  if (!valid(board) || resources == NULL || parent_hz == NULL ||
      resources->bus != 1u ||
      resources->clock_id != BCM2835_AUX_SPI1_GATE ||
      resources->aux_enable_mask != (1u << BCM2835_AUX_SPI1_GATE) ||
      resources->aux_size < 2u * sizeof(uint32_t) ||
      resources->chip_select_mask == 0)
    {
      return -EINVAL;
    }
  if (board->gate.active || board->vpu_acquired)
    {
      return -EBUSY;
    }
  ret = vpu_observe(board, &observed);
  if (ret < 0)
    {
      return ret;
    }
  board->observed_hz = observed;
  board->vpu_acquired = true;
  ret = bcm2835_aux_gate_acquire(&board->gate_controller, &board->gate,
                                 resources->clock_id);
  if (ret == 0)
    {
      ret = bcm2835_aux_gate_enable(&board->gate);
    }
  if (ret < 0)
    {
      return ret;
    }
  *parent_hz = board->parent_maximum_hz;
  return 0;
}

static int platform_release(void *context)
{
  struct raspi4b_aux_spi_board_s *board = context;
  int ret;
  if (!valid(board))
    {
      return -EINVAL;
    }
  if (board->gate.active)
    {
      if (board->gate_controller.fault)
        {
          ret = bcm2835_aux_gate_recover_release(&board->gate);
        }
      else
        {
          ret = bcm2835_aux_gate_restore(&board->gate);
          if (ret == 0)
            {
              ret = bcm2835_aux_gate_release(&board->gate);
            }
        }
      if (ret < 0)
        {
          board->fault = true;
          return ret > 0 ? -EIO : ret;
        }
    }
  if (board->vpu_acquired)
    {
      uint32_t observed;
      ret = vpu_observe(board, &observed);
      if (ret < 0)
        {
          return ret == -ERANGE ? -EUCLEAN : ret;
        }
      board->observed_hz = observed;
      board->vpu_acquired = false;
      board->vpu_fault = false;
    }
  return board->gate.active || board->vpu_acquired ? -EUCLEAN : 0;
}

static int platform_select_timing(void *context, unsigned int chip_select,
                                  bool asserted)
{
  struct raspi4b_aux_spi_board_s *board = context;
  if (!valid(board) || board->select_timing == NULL ||
      chip_select >= RASPI4B_AUX_SPI_MAX_CS ||
      !(board->resources.chip_select_mask & (1u << chip_select)))
    {
      return -EINVAL;
    }
  int ret = board->select_timing(board->timing_context, chip_select, asserted);
  return ret > 0 ? -EIO : ret;
}

static int release_retained(struct raspi4b_aux_spi_board_s *board)
{
  if (board->bus.identity != NULL)
    {
      int ret = raspi4b_aux_spi_bus_recover_close(&board->bus);
      if (ret < 0)
        {
          board->last_error = ret;
          board->fault = true;
          return ret;
        }
    }
  if (board->gate.active || board->vpu_acquired)
    {
      int ret = platform_release(board);
      if (ret < 0)
        {
          board->last_error = ret;
          board->fault = true;
          return ret;
        }
    }
  if (board->gate_controller.identity != NULL)
    {
      int ret = bcm2835_aux_gate_uninitialize(&board->gate_controller);
      if (ret < 0)
        {
          board->last_error = ret;
          board->fault = true;
          return ret;
        }
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int raspi4b_aux_spi_board_initialize(
  struct raspi4b_aux_spi_board_s *board,
  const struct raspi4b_aux_spi_board_config_s *config)
{
  struct raspi4b_aux_spi_resources_s resources;
  struct raspi4b_aux_spi_bus_config_s bus;
  struct bcm2835_aux_gate_ops_s gate_ops;
  struct bcm2711_pinctrl_s *pinctrl;
  int ret;

  if (board == NULL || config == NULL || config->fdt == NULL ||
      config->fdt_size == 0 || config->bus != 1u ||
      config->cprman == NULL || config->parent_minimum_hz == 0 ||
      config->parent_minimum_hz > config->parent_maximum_hz ||
      config->poll_limit < 32u || config->poll_limit > 10000000u ||
      config->select_timing == NULL)
    {
      return -EINVAL;
    }
  if (board->identity != NULL)
    {
      return -EBUSY;
    }
  memset(board, 0, sizeof(*board));

  ret = raspi4b_aux_spi_resources(config->fdt, config->fdt_size, config->bus,
                                  &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (resources.bus != 1u ||
      resources.clock_id != BCM2835_AUX_SPI1_GATE ||
      resources.aux_enable_mask != (1u << BCM2835_AUX_SPI1_GATE) ||
      resources.aux_size < 2u * sizeof(uint32_t) ||
      resources.chip_select_mask == 0 ||
      config->cs_latch_known_mask != resources.chip_select_mask ||
      (config->cs_latch_value_mask & ~resources.chip_select_mask) != 0)
    {
      return -EINVAL;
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

  gate_ops = (struct bcm2835_aux_gate_ops_s)
    { aux_read, aux_write, aux_barrier, (void *)resources.aux_base };
  ret = bcm2835_aux_gate_initialize(&board->gate_controller, &gate_ops);
  if (ret < 0)
    {
      memset(board, 0, sizeof(*board));
      return ret;
    }

  bus = (struct raspi4b_aux_spi_bus_config_s)
    {
      .fdt = config->fdt,
      .fdt_size = config->fdt_size,
      .bus = config->bus,
      .mmio_base = resources.base,
      .mmio_size = resources.size,
      .io =
        {
          direct_read, direct_write, direct_barrier, direct_now_us,
          direct_relax, (void *)resources.base
        },
      .pinctrl = pinctrl,
      .cs_mask = resources.chip_select_mask,
      .platform = { platform_acquire, platform_release,
                    platform_select_timing, board },
      .poll_limit = config->poll_limit
    };
  for (unsigned int signal = 0; signal < RASPI4B_AUX_SPI_SIGNAL_COUNT;
       signal++)
    {
      if (!(resources.signal_mask & (1u << signal)))
        {
          continue;
        }
      bus.original[signal].pin = resources.signals[signal].pin;
      ret = bcm2711_pinctrl_read(pinctrl, resources.signals[signal].pin,
                                 &bus.original[signal].state);
      if (ret < 0)
        {
          bcm2835_aux_gate_uninitialize(&board->gate_controller);
          memset(board, 0, sizeof(*board));
          return ret;
        }
    }
  for (unsigned int cs = 0; cs < RASPI4B_AUX_SPI_MAX_CS; cs++)
    {
      if (!(resources.chip_select_mask & (1u << cs)))
        {
          continue;
        }
      bus.original_cs[cs].pin = resources.cs_gpios[cs];
      ret = bcm2711_pinctrl_read(pinctrl, resources.cs_gpios[cs],
                                 &bus.original_cs[cs].state);
      if (ret == 0)
        {
          bus.original_cs[cs].state.latch_known = true;
          bus.original_cs[cs].state.latch_value =
            (config->cs_latch_value_mask & (1u << cs)) != 0;
        }
      if (ret < 0)
        {
          bcm2835_aux_gate_uninitialize(&board->gate_controller);
          memset(board, 0, sizeof(*board));
          return ret;
        }
    }

  board->resources = resources;
  board->cprman = config->cprman;
  board->parent_minimum_hz = config->parent_minimum_hz;
  board->parent_maximum_hz = config->parent_maximum_hz;
  board->cs_latch_known_mask = config->cs_latch_known_mask;
  board->cs_latch_value_mask = config->cs_latch_value_mask;
  board->select_timing = config->select_timing;
  board->timing_context = config->timing_context;
  board->poll_limit = config->poll_limit;
  board->bus_number = config->bus;
  board->identity = board;

  ret = config->parent_minimum_hz == config->parent_maximum_hz ?
        raspi4b_aux_spi_bus_initialize(&board->bus, &bus) :
        raspi4b_aux_spi_bus_initialize_ceiling(&board->bus, &bus);
  if (ret < 0)
    {
      board->last_error = ret;
      if (board->bus.identity != NULL)
        {
          board->ready = true;
          board->fault = true;
          return ret;
        }
      if (board->gate_controller.identity != NULL)
        {
          bcm2835_aux_gate_uninitialize(&board->gate_controller);
        }
      memset(board, 0, sizeof(*board));
      return ret;
    }
  board->ready = true;
  return 0;
}

int raspi4b_aux_spi_board_close(struct raspi4b_aux_spi_board_s *board)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault || faulted(board))
    {
      board->fault = true;
      return -EUCLEAN;
    }
  int ret = raspi4b_aux_spi_bus_close(&board->bus);
  if (ret < 0)
    {
      board->last_error = ret;
      board->fault = true;
      return ret;
    }
  board->ready = false;
  ret = bcm2835_aux_gate_uninitialize(&board->gate_controller);
  if (ret < 0)
    {
      board->last_error = ret;
      board->fault = true;
      return ret;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int raspi4b_aux_spi_board_recover_close(
  struct raspi4b_aux_spi_board_s *board)
{
  if (!valid(board) ||
      (!board->ready && board->gate_controller.identity == NULL))
    {
      return -ENODEV;
    }
  if (!board->fault && !faulted(board))
    {
      return -EINVAL;
    }
  return release_retained(board);
}

int raspi4b_aux_spi_board_status(
  const struct raspi4b_aux_spi_board_s *board,
  struct raspi4b_aux_spi_board_status_s *status)
{
  if (status == NULL)
    {
      return -EINVAL;
    }
  if (!valid(board))
    {
      return -ENODEV;
    }
  struct raspi4b_aux_spi_board_status_s result;
  memset(&result, 0, sizeof(result));
  result.parent_minimum_hz = board->parent_minimum_hz;
  result.parent_maximum_hz = board->parent_maximum_hz;
  result.observed_hz = board->observed_hz;
  result.bus = board->bus_number;
  result.last_error = board->last_error;
  result.open = true;
  result.ready = board->ready && board->bus.ready;
  result.acquired = board->vpu_acquired;
  result.gate_enabled = board->gate.enabled;
  result.parent_is_ceiling = board->bus.parent_is_ceiling;
  result.fault = board->fault || faulted(board);
  *status = result;
  return 0;
}

#ifdef CONFIG_RASPI4B_AUX_SPI_BOARD
int raspi4b_aux_spi_board_initialize_board(
  struct raspi4b_aux_spi_board_s *board,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz,
  uint32_t cs_latch_known_mask, uint32_t cs_latch_value_mask,
  int (*select_timing)(void *context, unsigned int chip_select,
                       bool asserted),
  void *timing_context)
{
  struct bcm2711_cprman_s *cprman;
  if (board == NULL || select_timing == NULL || parent_minimum_hz == 0 ||
      parent_minimum_hz > parent_maximum_hz)
    {
      return -EINVAL;
    }
  int ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }
  struct raspi4b_aux_spi_board_config_s config =
    {
      .fdt = fdt_get(),
      .fdt_size = fdt_get_size(),
      .bus = 1u,
      .cprman = cprman,
      .parent_minimum_hz = parent_minimum_hz,
      .parent_maximum_hz = parent_maximum_hz,
      .poll_limit = RASPI4B_AUX_SPI_BOARD_POLL_LIMIT,
      .cs_latch_known_mask = cs_latch_known_mask,
      .cs_latch_value_mask = cs_latch_value_mask,
      .select_timing = select_timing,
      .timing_context = timing_context
    };
  return raspi4b_aux_spi_board_initialize(board, &config);
}
#endif
