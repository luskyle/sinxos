/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_manager.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include <arch/chip/chip.h>

#include "raspi4b_clock.h"
#include "raspi4b_uart_manager.h"

#define UART_IMSC 0x38u

static bool valid(const struct raspi4b_uart_manager_s *manager)
{
  return manager != NULL && manager->identity == manager;
}

static int normal(int ret) { return ret > 0 ? -EIO : ret; }

static bool board_faulted(const struct raspi4b_uart_manager_slot_s *slot)
{
  return slot->board.fault || slot->board.bus.fault ||
         slot->board.bus.uart.fault || slot->board.bus.pins.fault ||
         (slot->board.clock_state != NULL &&
          slot->board.clock_state->fault);
}

static bool faulted(const struct raspi4b_uart_manager_s *manager)
{
  if (manager->fault || manager->clock.fault || manager->irq.fault)
    {
      return true;
    }
  for (unsigned int i = 0; i < RASPI4B_UART_MANAGER_COUNT; i++)
    {
      if ((manager->board_mask & (1u << i)) != 0 &&
          board_faulted(&manager->slots[i]))
        {
          return true;
        }
      if ((manager->rx_mask & (1u << i)) != 0 &&
          manager->slots[i].rx.fault)
        {
          return true;
        }
      if ((manager->stream_mask & (1u << i)) != 0 &&
          manager->slots[i].stream.fault)
        {
          return true;
        }
    }
  return false;
}

static int slot_notify(void *argument)
{
  struct raspi4b_uart_manager_slot_s *slot = argument;
  if (slot == NULL || slot->notify == NULL)
    {
      return -EINVAL;
    }
  int ret = slot->notify(slot->notify_argument);
  int signal = pl011_uart_dev_signal(&slot->stream, ret < 0);
  if (ret == 0 && signal < 0)
    {
      ret = signal;
    }
  return ret;
}

static int slot_tx_notify(void *argument)
{
  struct raspi4b_uart_manager_slot_s *slot = argument;
  if (slot == NULL || slot->manager == NULL)
    {
      return -EINVAL;
    }
  return pl011_uart_dev_tx_signal(&slot->stream);
}

static int slot_modem_notify(void *argument)
{
  struct raspi4b_uart_manager_slot_s *slot = argument;
  if (slot == NULL || slot->manager == NULL)
    {
      return -EINVAL;
    }
  return pl011_uart_dev_modem_signal(&slot->stream);
}

static int bridge_configure_common(
  void *context, uint32_t baud_hz, bool flow_control,
  const struct pl011_uart_format_s *format)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  struct raspi4b_uart_manager_s *manager = slot->manager;
  if (slot->rx.started)
    {
      int ret = normal(raspi4b_uart_rx_stop(&slot->rx));
      if (ret < 0)
        {
          return -EUCLEAN;
        }
    }
  int ret = format == NULL ?
            normal(raspi4b_uart_board_configure(&slot->board, baud_hz,
                                                flow_control)) :
            normal(raspi4b_uart_board_configure_format(
                     &slot->board, baud_hz, flow_control, format));
  if (ret < 0)
    {
      return board_faulted(slot) || manager->irq.fault ? -EUCLEAN : ret;
    }
  ret = normal(raspi4b_uart_rx_start(&slot->rx));
  if (ret < 0)
    {
      int cleanup = normal(raspi4b_uart_board_restore(&slot->board));
      if (cleanup < 0 || slot->rx.fault || manager->irq.fault)
        {
          return -EUCLEAN;
        }
      return ret;
    }
  return 0;
}

static int bridge_configure(void *context, uint32_t baud_hz,
                            bool flow_control)
{
  return bridge_configure_common(context, baud_hz, flow_control, NULL);
}

static int bridge_configure_format(
  void *context, uint32_t baud_hz, bool flow_control,
  const struct pl011_uart_format_s *format)
{
  return bridge_configure_common(context, baud_hz, flow_control, format);
}

static int bridge_write_ready(void *context)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  if (board_faulted(slot) || slot->manager->fault ||
      slot->manager->clock.fault || slot->manager->irq.fault)
    {
      return -EUCLEAN;
    }
  int ret = raspi4b_uart_board_tx_ready(&slot->board);
  return ret < 0 && (board_faulted(slot) || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_write_byte(void *context, uint8_t byte)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_board_write_byte(&slot->board, byte));
  return ret < 0 && (board_faulted(slot) || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_write_wait(void *context)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  if (board_faulted(slot) || slot->manager->fault ||
      slot->manager->clock.fault || slot->manager->irq.fault)
    {
      return -EUCLEAN;
    }
  int ready = raspi4b_uart_board_tx_ready(&slot->board);
  if (ready < 0)
    {
      return ready;
    }
  if (ready > 0)
    {
      return 0;
    }
  int ret = raspi4b_uart_rx_tx_arm(&slot->rx);
  return ret < 0 && (slot->rx.fault || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_write_cancel(void *context)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_rx_tx_disarm(&slot->rx));
  return ret < 0 && (slot->rx.fault || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_read(void *context, uint8_t *bytes, size_t count,
                       unsigned int timeout_us)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_rx_read(&slot->rx, bytes, count, timeout_us));
  return ret < 0 && (slot->rx.fault || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_flush(void *context, unsigned int timeout_us)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_board_flush(&slot->board, timeout_us));
  return ret < 0 && (board_faulted(slot) || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_set_break(void *context, bool enable)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_board_set_break(&slot->board, enable));
  return ret < 0 && (board_faulted(slot) || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_modem_status(void *context,
                               struct pl011_uart_modem_s *modem)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_rx_modem_status(&slot->rx, modem));
  return ret < 0 && (board_faulted(slot) || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_set_rts(void *context, bool asserted)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_board_set_rts(&slot->board, asserted));
  return ret < 0 && (board_faulted(slot) || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_modem_wait(void *context,
                             struct pl011_uart_modem_s *modem)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = raspi4b_uart_rx_modem_arm(&slot->rx, modem);
  return ret < 0 && (slot->rx.fault || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_modem_cancel(void *context)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_rx_modem_disarm(&slot->rx));
  return ret < 0 && (slot->rx.fault || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_modem_counters(void *context,
                                 struct pl011_uart_dev_counters_s *counters)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  struct raspi4b_uart_rx_counters_s local;
  memset(&local, 0, sizeof(local));
  int ret = normal(raspi4b_uart_rx_counters(&slot->rx, &local));
  if (ret == 0)
    {
      counters->cts = local.cts;
      counters->rx = local.rx;
      counters->frame = local.frame;
      counters->overrun = local.overrun;
      counters->parity = local.parity;
      counters->brk = local.brk;
      counters->buf_overrun = local.buf_overrun;
    }
  return ret < 0 && (slot->rx.fault || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_rx_errors(void *context, uint32_t *mask)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_rx_errors(&slot->rx, mask));
  return ret < 0 && (slot->rx.fault || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_rx_error_take(void *context, uint32_t allowed_mask)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_rx_take_errors(&slot->rx, allowed_mask));
  return ret < 0 && (slot->rx.fault || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_discard(void *context)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  int ret = normal(raspi4b_uart_rx_flush(&slot->rx));
  return ret < 0 && (slot->rx.fault || slot->manager->irq.fault) ?
         -EUCLEAN : ret;
}

static int bridge_ready(void *context)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  struct raspi4b_uart_manager_s *manager = slot->manager;
  if (manager->fault || manager->clock.fault || manager->irq.fault ||
      board_faulted(slot) || slot->rx.fault)
    {
      return -EUCLEAN;
    }
  if (!slot->rx.started)
    {
      return -EINVAL;
    }
  return pl011_rx_ready(&slot->rx.receiver);
}

static int bridge_restore(void *context)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  if (slot->rx.started)
    {
      int ret = normal(raspi4b_uart_rx_stop(&slot->rx));
      if (ret < 0)
        {
          return -EUCLEAN;
        }
    }
  int ret = normal(raspi4b_uart_board_restore(&slot->board));
  return ret < 0 ? -EUCLEAN : ret;
}

static int teardown_lower(struct raspi4b_uart_manager_s *manager, bool recover);

static int bridge_recover(void *context)
{
  struct raspi4b_uart_manager_slot_s *slot = context;
  struct raspi4b_uart_manager_s *manager = slot->manager;
  if (manager->fault || manager->clock.fault || manager->irq.fault ||
      slot->rx.fault)
    {
      int ret = raspi4b_uart_manager_recover(manager);
      if (ret < 0)
        {
          return -EUCLEAN;
        }
      return 0;
    }
  if (slot->rx.started)
    {
      int ret = normal(raspi4b_uart_rx_stop(&slot->rx));
      if (ret < 0)
        {
          return -EUCLEAN;
        }
    }
  if (board_faulted(slot))
    {
      int ret = normal(raspi4b_uart_board_recover(&slot->board));
      if (ret < 0)
        {
          return -EUCLEAN;
        }
    }
  return 0;
}

static const struct pl011_uart_dev_ops_s g_bridge_ops =
{
  .configure = bridge_configure,
  .configure_format = bridge_configure_format,
  .write_ready = bridge_write_ready,
  .write_byte = bridge_write_byte,
  .write_wait = bridge_write_wait,
  .write_cancel = bridge_write_cancel,
  .read = bridge_read,
  .flush = bridge_flush,
  .set_break = bridge_set_break,
  .modem_status = bridge_modem_status,
  .set_rts = bridge_set_rts,
  .modem_wait = bridge_modem_wait,
  .modem_cancel = bridge_modem_cancel,
  .modem_counters = bridge_modem_counters,
  .rx_errors = bridge_rx_errors,
  .rx_error_take = bridge_rx_error_take,
  .discard = bridge_discard,
  .restore = bridge_restore,
  .recover = bridge_recover,
  .ready = bridge_ready,
  .context = NULL
};

static void uart_path(unsigned int uart, char path[PL011_UART_DEV_PATH_MAX])
{
  memcpy(path, "/dev/ttyS2", 11);
  path[9] = (char)('0' + uart);
}

static int teardown_lower(struct raspi4b_uart_manager_s *manager, bool recover)
{
  int ret;
  bool irq_attached = manager->irq.identity == &manager->irq &&
                      manager->irq.ready;
  if (irq_attached && manager->irq.fault)
    {
      ret = normal(raspi4b_uart_irq_recover_close(&manager->irq));
      if (ret < 0)
        {
          return ret;
        }
      irq_attached = false;
    }
  if (irq_attached)
    {
      for (unsigned int i = 0; i < RASPI4B_UART_MANAGER_COUNT; i++)
        {
          if ((manager->rx_mask & (1u << i)) == 0 ||
              !manager->slots[i].rx.started)
            {
              continue;
            }
          if (recover && manager->slots[i].rx.fault)
            {
              if ((manager->irq.active & (1u << i)) == 0)
                {
                  continue;
                }
              ret = normal(raspi4b_uart_irq_detach(&manager->irq,
                                                   manager->slots[i].uart));
              if (ret == 0)
                {
                  continue;
                }
              if (!manager->irq.fault)
                {
                  return ret;
                }
              ret = normal(raspi4b_uart_irq_recover_close(&manager->irq));
              if (ret < 0)
                {
                  return ret;
                }
              irq_attached = false;
              break;
            }
          ret = normal(raspi4b_uart_rx_stop(&manager->slots[i].rx));
          if (ret < 0)
            {
              if (!manager->irq.fault)
                {
                  return ret;
                }
              ret = normal(raspi4b_uart_irq_recover_close(&manager->irq));
              if (ret < 0)
                {
                  return ret;
                }
              irq_attached = false;
              break;
            }
        }
    }
  if (irq_attached)
    {
      ret = normal(raspi4b_uart_irq_close(&manager->irq));
      if (ret < 0)
        {
          return ret;
        }
    }
  for (unsigned int i = 0; i < RASPI4B_UART_MANAGER_COUNT; i++)
    {
      if ((manager->rx_mask & (1u << i)) == 0)
        {
          continue;
        }
      struct raspi4b_uart_rx_s *rx = &manager->slots[i].rx;
      if (rx->identity != rx)
        {
          manager->rx_mask &= ~(1u << i);
          continue;
        }
      ret = rx->started || rx->fault ?
            normal(raspi4b_uart_rx_recover_close(rx)) :
            normal(raspi4b_uart_rx_uninitialize(rx));
      if (ret < 0)
        {
          return ret;
        }
      manager->rx_mask &= ~(1u << i);
    }
  for (unsigned int i = RASPI4B_UART_MANAGER_COUNT; i > 0; i--)
    {
      unsigned int index = i - 1u;
      if ((manager->board_mask & (1u << index)) == 0)
        {
          continue;
        }
      struct raspi4b_uart_board_s *board = &manager->slots[index].board;
      if (board->identity != board)
        {
          manager->board_mask &= ~(1u << index);
          continue;
        }
      ret = recover && board_faulted(&manager->slots[index]) ?
            normal(raspi4b_uart_board_recover_close(board)) :
            normal(raspi4b_uart_board_close(board));
      if (ret < 0)
        {
          return ret;
        }
      manager->board_mask &= ~(1u << index);
    }
  if (manager->board_mask == 0)
    {
      memset(&manager->clock, 0, sizeof(manager->clock));
    }
  return 0;
}

static int setup_lower(struct raspi4b_uart_manager_s *manager)
{
  int ret = normal(raspi4b_uart_clock_initialize(&manager->clock,
                                                 manager->cprman,
                                                 manager->maximum_uart_hz,
                                                 manager->apb_minimum_hz,
                                                 manager->apb_maximum_hz));
  if (ret < 0)
    {
      return ret;
    }
  struct raspi4b_uart_irq_config_s irq =
    { manager->fdt, manager->fdt_size };
  ret = normal(raspi4b_uart_irq_initialize(&manager->irq, &irq));
  if (ret < 0)
    {
      return ret;
    }
  manager->available = manager->irq.available;
  for (unsigned int i = 0; i < RASPI4B_UART_MANAGER_COUNT; i++)
    {
      unsigned int bit = 1u << i;
      if ((manager->available & bit) == 0)
        {
          continue;
        }
      struct raspi4b_uart_manager_slot_s *slot = &manager->slots[i];
      slot->manager = manager;
      slot->uart = i + 2u;
      slot->notify = manager->notify;
      slot->notify_argument = manager->notify_argument;
      struct raspi4b_uart_board_config_s board =
        {
          manager->fdt, manager->fdt_size, slot->uart, manager->cprman,
          manager->maximum_uart_hz, manager->apb_minimum_hz,
          manager->apb_maximum_hz, &manager->clock
        };
      ret = normal(raspi4b_uart_board_initialize(&slot->board, &board));
      if (ret < 0)
        {
          if (slot->board.identity != NULL)
            {
              manager->board_mask |= bit;
            }
          return ret;
        }
      manager->board_mask |= bit;
      if (getreg32(slot->board.resources.base + UART_IMSC) != 0)
        {
          return -EBUSY;
        }
      ret = normal(raspi4b_uart_irq_cover_quiet(&manager->irq, slot->uart));
      if (ret < 0)
        {
          return ret;
        }
      struct raspi4b_uart_rx_config_s rx =
        { &slot->board, &manager->irq, slot_notify, slot,
          slot_tx_notify, slot, slot_modem_notify, slot };
      ret = normal(raspi4b_uart_rx_initialize(&slot->rx, &rx));
      if (ret < 0)
        {
          return ret;
        }
      manager->rx_mask |= bit;
    }
  return 0;
}

static int remove_streams(struct raspi4b_uart_manager_s *manager, bool recover)
{
  for (unsigned int i = 0; i < RASPI4B_UART_MANAGER_COUNT; i++)
    {
      unsigned int bit = 1u << i;
      if ((manager->stream_mask & bit) == 0)
        {
          continue;
        }
      struct pl011_uart_dev_s *stream = &manager->slots[i].stream;
      int ret = recover ? pl011_uart_dev_recover_close(stream) :
                          pl011_uart_dev_unregister(stream);
      ret = normal(ret);
      if (ret < 0)
        {
          return ret;
        }
      manager->stream_mask &= ~bit;
    }
  return 0;
}

int raspi4b_uart_manager_initialize(
  struct raspi4b_uart_manager_s *manager,
  const struct raspi4b_uart_manager_config_s *config)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (manager == NULL || config == NULL || config->fdt == NULL ||
      config->fdt_size == 0 || config->cprman == NULL ||
      config->maximum_uart_hz == 0 || config->apb_minimum_hz == 0 ||
      config->apb_minimum_hz > config->apb_maximum_hz ||
      config->notify == NULL)
    {
      return -EINVAL;
    }
  if (manager->identity != NULL)
    {
      return -EBUSY;
    }
  memset(manager, 0, sizeof(*manager));
  manager->identity = manager;
  manager->fdt = config->fdt;
  manager->fdt_size = config->fdt_size;
  manager->cprman = config->cprman;
  manager->maximum_uart_hz = config->maximum_uart_hz;
  manager->apb_minimum_hz = config->apb_minimum_hz;
  manager->apb_maximum_hz = config->apb_maximum_hz;
  manager->notify = config->notify;
  manager->notify_argument = config->notify_argument;
  int ret = setup_lower(manager);
  if (ret == 0)
    {
      for (unsigned int i = 0; i < RASPI4B_UART_MANAGER_COUNT; i++)
        {
          unsigned int bit = 1u << i;
          if ((manager->available & bit) == 0)
            {
              continue;
            }
          char path[PL011_UART_DEV_PATH_MAX];
          uart_path(i + 2u, path);
          struct pl011_uart_dev_ops_s ops = g_bridge_ops;
          ops.context = &manager->slots[i];
          ret = normal(pl011_uart_dev_register(&manager->slots[i].stream,
                                               path, &ops));
          if (ret < 0)
            {
              break;
            }
          manager->stream_mask |= bit;
        }
    }
  if (ret == 0)
    {
      manager->ready = true;
      return 0;
    }
  manager->last_error = ret;
  int cleanup = remove_streams(manager, false);
  if (cleanup == 0)
    {
      cleanup = teardown_lower(manager, false);
    }
  if (cleanup < 0)
    {
      manager->fault = true;
      manager->ready = true;
      manager->last_error = cleanup;
      return ret;
    }
  memset(manager, 0, sizeof(*manager));
  return ret;
}

int raspi4b_uart_manager_recover(
  struct raspi4b_uart_manager_s *manager)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(manager) || !manager->ready)
    {
      return -ENODEV;
    }
  if (!faulted(manager))
    {
      return -EINVAL;
    }
  for (unsigned int i = 0; i < RASPI4B_UART_MANAGER_COUNT; i++)
    {
      if ((manager->stream_mask & (1u << i)) != 0)
        {
          manager->slots[i].stream.fault = true;
        }
    }
  int ret = teardown_lower(manager, true);
  if (ret == 0)
    {
      ret = setup_lower(manager);
    }
  if (ret < 0)
    {
      manager->fault = true;
      manager->last_error = ret;
      return -EUCLEAN;
    }
  manager->fault = false;
  manager->last_error = 0;
  return 0;
}

int raspi4b_uart_manager_close(struct raspi4b_uart_manager_s *manager)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(manager) || !manager->ready)
    {
      return -ENODEV;
    }
  if (faulted(manager))
    {
      return -EUCLEAN;
    }
  for (unsigned int i = 0; i < RASPI4B_UART_MANAGER_COUNT; i++)
    {
      unsigned int bit = 1u << i;
      if ((manager->stream_mask & bit) == 0)
        {
          continue;
        }
      if (manager->slots[i].stream.opens != 0 ||
          manager->slots[i].stream.configured ||
          manager->slots[i].stream.fault)
        {
          return -EBUSY;
        }
      if (manager->slots[i].rx.started)
        {
          return -EUCLEAN;
        }
    }
  int ret = remove_streams(manager, false);
  if (ret == 0)
    {
      ret = teardown_lower(manager, false);
    }
  if (ret < 0)
    {
      manager->fault = true;
      manager->last_error = ret;
      return ret;
    }
  memset(manager, 0, sizeof(*manager));
  return 0;
}

int raspi4b_uart_manager_recover_close(
  struct raspi4b_uart_manager_s *manager)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(manager) || !manager->ready)
    {
      return -ENODEV;
    }
  if (!faulted(manager))
    {
      return -EINVAL;
    }
  for (unsigned int i = 0; i < RASPI4B_UART_MANAGER_COUNT; i++)
    {
      if ((manager->stream_mask & (1u << i)) != 0 &&
          manager->slots[i].stream.opens != 0)
        {
          return -EBUSY;
        }
    }
  int ret = remove_streams(manager, true);
  if (ret == 0)
    {
      ret = teardown_lower(manager, true);
    }
  if (ret < 0)
    {
      manager->fault = true;
      manager->last_error = ret;
      return ret;
    }
  memset(manager, 0, sizeof(*manager));
  return 0;
}

int raspi4b_uart_manager_status(
  const struct raspi4b_uart_manager_s *manager,
  struct raspi4b_uart_manager_status_s *status)
{
  if (status == NULL)
    {
      return -EINVAL;
    }
  if (!valid(manager))
    {
      return -ENODEV;
    }
  struct raspi4b_uart_manager_status_s result = { 0 };
  result.available = manager->available;
  result.boards = manager->board_mask;
  result.receivers = manager->rx_mask;
  result.streams = manager->stream_mask;
  result.last_error = manager->last_error;
  result.ready = manager->ready;
  result.fault = faulted(manager);
  *status = result;
  return 0;
}

#ifdef CONFIG_RASPI4B_UART_MANAGER
int raspi4b_uart_manager_initialize_board(
  struct raspi4b_uart_manager_s *manager, uint32_t maximum_uart_hz,
  uint32_t apb_minimum_hz, uint32_t apb_maximum_hz,
  int (*notify)(void *argument), void *notify_argument)
{
  struct bcm2711_cprman_s *cprman;
  if (manager == NULL || maximum_uart_hz == 0 || apb_minimum_hz == 0 ||
      apb_minimum_hz > apb_maximum_hz || notify == NULL)
    {
      return -EINVAL;
    }
  int ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }
  struct raspi4b_uart_manager_config_s config =
    { fdt_get(), fdt_get_size(), cprman, maximum_uart_hz,
      apb_minimum_hz, apb_maximum_hz, notify, notify_argument };
  return raspi4b_uart_manager_initialize(manager, &config);
}
#endif
