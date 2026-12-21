/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_board.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/arm64/barriers.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_clock.h"
#include "raspi4b_pinctrl.h"
#include "raspi4b_uart_board.h"

static bool valid(const struct raspi4b_uart_board_s *board)
{
  return board != NULL && board->identity == board;
}

static struct raspi4b_uart_clock_s *clock_state(
  struct raspi4b_uart_board_s *board)
{
  return board->clock_state != NULL ? board->clock_state : &board->clock;
}

static const struct raspi4b_uart_clock_s *clock_state_const(
  const struct raspi4b_uart_board_s *board)
{
  return board->clock_state != NULL ? board->clock_state : &board->clock;
}

static bool underlying_faulted(const struct raspi4b_uart_board_s *board)
{
  return clock_state_const(board)->fault || board->bus.fault ||
         board->bus.uart.fault || board->bus.pins.fault;
}

static bool faulted(const struct raspi4b_uart_board_s *board)
{
  return board->fault || underlying_faulted(board);
}

static int normal(int ret) { return ret > 0 ? -EIO : ret; }

static int direct_read(void *context, unsigned int offset, uint32_t *value)
{
  uintptr_t base = (uintptr_t)context;
  if (base == 0 || value == NULL || (offset & 3u) != 0 ||
      offset > RASPI4B_UART_PL011_SIZE - sizeof(uint32_t))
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
      offset > RASPI4B_UART_PL011_SIZE - sizeof(uint32_t))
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

static int observe(struct raspi4b_uart_board_s *board, int ret)
{
  ret = normal(ret);
  if (underlying_faulted(board))
    {
      board->fault = true;
      if (ret < 0)
        {
          board->last_error = ret;
        }
    }
  return ret;
}

int raspi4b_uart_board_initialize(
  struct raspi4b_uart_board_s *board,
  const struct raspi4b_uart_board_config_s *config)
{
  struct raspi4b_uart_resources_s resources;
  struct raspi4b_uart_bus_config_s bus = { 0 };
  struct bcm2711_pinctrl_s *pinctrl;
  int ret;

  if (board == NULL || config == NULL || config->fdt == NULL ||
      config->fdt_size == 0 || config->uart < 2u || config->uart > 5u ||
      (config->shared_clock == NULL &&
       (config->cprman == NULL || config->maximum_uart_hz == 0 ||
        config->apb_minimum_hz == 0 ||
        config->apb_minimum_hz > config->apb_maximum_hz)))
    {
      return -EINVAL;
    }
  if (board->identity != NULL)
    {
      return -EBUSY;
    }
  memset(board, 0, sizeof(*board));

  if (config->shared_clock != NULL)
    {
      struct raspi4b_uart_clock_s *shared = config->shared_clock;
      if (shared->identity != shared || shared->cprman == NULL ||
          shared->cprman != config->cprman ||
          shared->maximum_uart_hz != config->maximum_uart_hz ||
          shared->apb_minimum_hz != config->apb_minimum_hz ||
          shared->apb_maximum_hz != config->apb_maximum_hz ||
          shared->fault)
        {
          return -EINVAL;
        }
      board->clock_state = shared;
    }
  else
    {
      board->clock_state = &board->clock;
    }

  ret = raspi4b_uart_resources(config->fdt, config->fdt_size,
                              config->uart, &resources);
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
      return ret < 0 ? ret : -ENODEV;
    }
  if (pinctrl->gpio == NULL || pinctrl->gpio->pinctrl != pinctrl ||
      (uintptr_t)pinctrl->gpio->base != resources.gpio_base ||
      pinctrl->gpio->size < resources.gpio_size ||
      pinctrl->gpio->size < BCM2711_PINCTRL_SIZE)
    {
      return -EINVAL;
    }

  board->resources = resources;
  board->uart = config->uart;
  for (unsigned int i = 0; i < resources.pin_count; i++)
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
  if (config->shared_clock == NULL)
    {
      ret = raspi4b_uart_clock_initialize(&board->clock, config->cprman,
                                          config->maximum_uart_hz,
                                          config->apb_minimum_hz,
                                          config->apb_maximum_hz);
      if (ret < 0)
        {
          memset(board, 0, sizeof(*board));
          return ret;
        }
    }

  bus.fdt = config->fdt;
  bus.fdt_size = config->fdt_size;
  bus.uart = config->uart;
  bus.mmio_base = resources.base;
  bus.mmio_size = resources.size;
  bus.io = (struct raspi4b_uart_io_s)
    { direct_read, direct_write, direct_barrier, direct_now_us,
      direct_relax, (void *)resources.base };
  bus.pinctrl = pinctrl;
  bus.platform = clock_state(board)->platform;
  board->identity = board;
  ret = raspi4b_uart_bus_initialize(&board->bus, &bus);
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

int raspi4b_uart_board_configure(struct raspi4b_uart_board_s *board,
                                 uint32_t baud_hz, bool flow_control)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  return observe(board, raspi4b_uart_bus_configure(&board->bus, baud_hz,
                                                    flow_control));
}

int raspi4b_uart_board_configure_format(
  struct raspi4b_uart_board_s *board, uint32_t baud_hz, bool flow_control,
  const struct pl011_uart_format_s *format)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  return observe(board, raspi4b_uart_bus_configure_format(
                           &board->bus, baud_hz, flow_control, format));
}

int raspi4b_uart_board_write(struct raspi4b_uart_board_s *board,
                             const uint8_t *bytes, size_t count,
                             unsigned int timeout_us)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  return observe(board, raspi4b_uart_bus_write(&board->bus, bytes, count,
                                               timeout_us));
}

int raspi4b_uart_board_tx_ready(struct raspi4b_uart_board_s *board)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  int ret = raspi4b_uart_bus_tx_ready(&board->bus);
  if (ret < 0)
    {
      return observe(board, ret);
    }
  return ret;
}

int raspi4b_uart_board_write_byte(struct raspi4b_uart_board_s *board,
                                  uint8_t byte)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  return observe(board, raspi4b_uart_bus_write_byte(&board->bus, byte));
}

int raspi4b_uart_board_read(struct raspi4b_uart_board_s *board,
                            uint8_t *bytes, size_t count,
                            unsigned int timeout_us)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  return observe(board, raspi4b_uart_bus_read(&board->bus, bytes, count,
                                              timeout_us));
}

int raspi4b_uart_board_flush(struct raspi4b_uart_board_s *board,
                             unsigned int timeout_us)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  return observe(board, raspi4b_uart_bus_flush(&board->bus, timeout_us));
}

int raspi4b_uart_board_set_break(struct raspi4b_uart_board_s *board,
                                 bool enable)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  return observe(board, raspi4b_uart_bus_set_break(&board->bus, enable));
}

int raspi4b_uart_board_modem_status(
  struct raspi4b_uart_board_s *board, struct pl011_uart_modem_s *modem)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  return observe(board,
                  raspi4b_uart_bus_modem_status(&board->bus, modem));
}

int raspi4b_uart_board_set_rts(struct raspi4b_uart_board_s *board,
                               bool asserted)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  return observe(board,
                  raspi4b_uart_bus_set_rts(&board->bus, asserted));
}

int raspi4b_uart_board_stop(struct raspi4b_uart_board_s *board)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  return observe(board, raspi4b_uart_bus_stop(&board->bus));
}

int raspi4b_uart_board_restore(struct raspi4b_uart_board_s *board)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (board->fault)
    {
      return -EUCLEAN;
    }
  return observe(board, raspi4b_uart_bus_restore(&board->bus));
}

int raspi4b_uart_board_recover(struct raspi4b_uart_board_s *board)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (clock_state(board)->fault)
    {
      board->fault = true;
      return -EUCLEAN;
    }
  int ret = observe(board, raspi4b_uart_bus_recover(&board->bus));
  if (ret == 0 && !underlying_faulted(board))
    {
      board->fault = false;
      board->last_error = 0;
    }
  return ret;
}

int raspi4b_uart_board_close(struct raspi4b_uart_board_s *board)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (faulted(board))
    {
      board->fault = true;
      return -EUCLEAN;
    }
  int ret = normal(raspi4b_uart_bus_close(&board->bus));
  if (ret < 0)
    {
      if (board->bus.cleanup_error != 0)
        {
          board->last_error = ret;
          board->fault = true;
        }
      return ret;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int raspi4b_uart_board_recover_close(struct raspi4b_uart_board_s *board)
{
  if (!valid(board) || !board->ready)
    {
      return -ENODEV;
    }
  if (!faulted(board))
    {
      return -EINVAL;
    }
  int ret = normal(raspi4b_uart_bus_recover_close(&board->bus));
  if (ret < 0)
    {
      if (ret != -EPERM && ret != -EINVAL &&
          board->bus.cleanup_error != 0)
        {
          board->last_error = ret;
          board->fault = true;
        }
      return ret;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int raspi4b_uart_board_status(
  const struct raspi4b_uart_board_s *board,
  struct raspi4b_uart_board_status_s *status)
{
  if (status == NULL)
    {
      return -EINVAL;
    }
  if (!valid(board))
    {
      return -ENODEV;
    }
  struct raspi4b_uart_board_status_s snapshot = { 0 };
  snapshot.uart = board->uart;
  const struct raspi4b_uart_clock_s *clock = clock_state_const(board);
  snapshot.maximum_uart_hz = clock->maximum_uart_hz;
  snapshot.uart_clock_hz = clock->acquired_uart_hz;
  snapshot.apb_observed_hz = clock->observed_apb_hz;
  snapshot.baud_hz = board->bus.uart.baud_hz;
  snapshot.actual_baud_hz = board->bus.uart.actual_baud_hz;
  snapshot.last_error = board->last_error;
  snapshot.ready = board->ready && board->bus.ready;
  snapshot.active = board->bus.uart.active;
  snapshot.acquired = clock->acquired;
  snapshot.fault = faulted(board);
  *status = snapshot;
  return 0;
}

#ifdef CONFIG_RASPI4B_UART_BOARD
int raspi4b_uart_board_initialize_board(
  struct raspi4b_uart_board_s *board, unsigned int uart,
  uint32_t maximum_uart_hz, uint32_t apb_minimum_hz,
  uint32_t apb_maximum_hz)
{
  struct bcm2711_cprman_s *cprman;
  if (board == NULL || uart < 2u || uart > 5u || maximum_uart_hz == 0 ||
      apb_minimum_hz == 0 || apb_minimum_hz > apb_maximum_hz)
    {
      return -EINVAL;
    }
  int ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }
  struct raspi4b_uart_board_config_s config =
    {
      .fdt = fdt_get(),
      .fdt_size = fdt_get_size(),
      .uart = uart,
      .cprman = cprman,
      .maximum_uart_hz = maximum_uart_hz,
      .apb_minimum_hz = apb_minimum_hz,
      .apb_maximum_hz = apb_maximum_hz
    };
  return raspi4b_uart_board_initialize(board, &config);
}
#endif
