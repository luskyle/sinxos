/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_rx.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/arm64/barriers.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_uart_rx.h"

#define UART_FR 0x18u
#define UART_IMSC 0x38u
#define UART_MIS 0x40u
#define UART_ICR 0x44u
#define RX_IRQS 0x50u
#define TX_IRQ (1u << 5)
#define CTS_IRQ (1u << 1)
#define WAKE_IRQS (TX_IRQ | CTS_IRQ)
#define FR_CTS (1u << 0)
#define FR_TXFF (1u << 5)

static bool valid(const struct raspi4b_uart_rx_s *rx)
{
  return rx != NULL && rx->identity == rx;
}

static bool board_ready(const struct raspi4b_uart_board_s *board)
{
  return board != NULL && board->identity == board && board->ready &&
         board->bus.ready && !board->fault && !board->bus.fault &&
         !board->bus.uart.fault && !board->bus.pins.fault;
}

static void observe_cts(struct raspi4b_uart_rx_s *rx, bool cts)
{
  if (cts != rx->modem_cts)
    {
      rx->modem_cts = cts;
      rx->cts_changes++;
    }
}

static int fold_receiver_counters(struct raspi4b_uart_rx_s *rx)
{
  struct pl011_rx_counters_s current;
  int ret = pl011_rx_counters(&rx->receiver, &current);
  if (ret < 0)
    {
      return ret;
    }
  rx->completed.rx += current.rx;
  rx->completed.frame += current.frame;
  rx->completed.overrun += current.overrun;
  rx->completed.parity += current.parity;
  rx->completed.brk += current.brk;
  rx->completed.buf_overrun += current.buf_overrun;
  return 0;
}

static int pending(void *argument)
{
  struct raspi4b_uart_rx_s *rx = argument;
  uint32_t status = getreg32(rx->board->resources.base + UART_MIS);
  uint32_t allowed = RX_IRQS;
  if (rx->tx_waiting)
    {
      allowed |= rx->tx_cts_waiting ? CTS_IRQ : TX_IRQ;
    }
  if (rx->modem_waiting)
    {
      allowed |= CTS_IRQ;
    }
  if ((status & ~allowed) != 0)
    {
      return -EIO;
    }
  return (status & allowed) != 0;
}

static int handle(void *argument)
{
  struct raspi4b_uart_rx_s *rx = argument;
  uint32_t status = getreg32(rx->board->resources.base + UART_MIS);
  uint32_t allowed = RX_IRQS;
  if (rx->tx_waiting)
    {
      allowed |= rx->tx_cts_waiting ? CTS_IRQ : TX_IRQ;
    }
  if (rx->modem_waiting)
    {
      allowed |= CTS_IRQ;
    }
  if ((status & ~allowed) != 0)
    {
      return -EIO;
    }
  int ret = 0;
  if ((status & RX_IRQS) != 0)
    {
      ret = pl011_rx_interrupt(&rx->receiver);
      if (ret < 0)
        {
          return ret;
        }
    }

  bool wake_tx = false;
  bool wake_modem = false;
  if ((status & TX_IRQ) != 0)
    {
      if (!rx->tx_waiting || rx->tx_cts_waiting ||
          rx->tx_notify == NULL)
        {
          return -EIO;
        }
      ret = pl011_rx_tx_mask(&rx->receiver, false);
      if (ret < 0)
        {
          return ret;
        }
      rx->tx_waiting = false;
      wake_tx = true;
    }

  if ((status & CTS_IRQ) != 0)
    {
      bool tx_cts = rx->tx_waiting && rx->tx_cts_waiting;
      if ((!tx_cts && !rx->modem_waiting) ||
          (tx_cts && rx->tx_notify == NULL) ||
          (rx->modem_waiting && rx->modem_notify == NULL))
        {
          return -EIO;
        }
      ret = pl011_rx_cts_mask(&rx->receiver, false);
      if (ret < 0)
        {
          return ret;
        }
      putreg32(CTS_IRQ, rx->board->resources.base + UART_ICR);
      ARM64_DSB();
      if ((getreg32(rx->board->resources.base + UART_MIS) & CTS_IRQ) != 0)
        {
          return -EIO;
        }
      uint32_t frame = getreg32(rx->board->resources.base + UART_FR);
      observe_cts(rx, (frame & FR_CTS) != 0);
      if (tx_cts)
        {
          rx->tx_waiting = false;
          rx->tx_cts_waiting = false;
          wake_tx = true;
        }
      if (rx->modem_waiting)
        {
          rx->modem_waiting = false;
          wake_modem = true;
        }
    }

  int notify_error = 0;
  if (wake_tx)
    {
      notify_error = rx->tx_notify(rx->tx_argument);
    }
  if (wake_modem)
    {
      int modem_error = rx->modem_notify(rx->modem_argument);
      if (notify_error == 0)
        {
          notify_error = modem_error;
        }
    }
  if (notify_error < 0)
    {
      return notify_error;
    }
  return 0;
}

static int quiesce(void *argument)
{
  struct raspi4b_uart_rx_s *rx = argument;
  uintptr_t base = rx->board->resources.base;
  int ret = pl011_rx_disable(&rx->receiver);
  if (ret < 0)
    {
      return ret;
    }
  ret = pl011_rx_tx_mask(&rx->receiver, false);
  if (ret < 0)
    {
      return ret;
    }
  ret = pl011_rx_cts_mask(&rx->receiver, false);
  if (ret < 0)
    {
      return ret;
    }
  rx->tx_waiting = false;
  rx->tx_cts_waiting = false;
  rx->modem_waiting = false;
  if (getreg32(base + UART_IMSC) != 0)
    {
      return -EIO;
    }
  putreg32(RX_IRQS | WAKE_IRQS, base + UART_ICR);
  ARM64_DSB();
  return getreg32(base + UART_MIS) == 0 ? 0 : -EIO;
}

static int rollback_start(struct raspi4b_uart_rx_s *rx, int error)
{
  int cleanup = raspi4b_uart_irq_detach(rx->irq, rx->board->uart);
  if (cleanup < 0)
    {
      rx->fault = true;
      rx->last_error = cleanup;
      return -EUCLEAN;
    }
  return error;
}

int raspi4b_uart_rx_initialize(struct raspi4b_uart_rx_s *rx,
                               const struct raspi4b_uart_rx_config_s *config)
{
  if (rx == NULL || config == NULL || config->notify == NULL ||
      config->tx_notify == NULL ||
      !board_ready(config->board) || config->irq == NULL ||
      config->irq->identity != config->irq || !config->irq->ready ||
      config->irq->fault || config->board->uart < 2u ||
      config->board->uart > 5u ||
      (config->irq->available & (1u << (config->board->uart - 2u))) == 0)
    {
      return -EINVAL;
    }
  if (rx->identity != NULL)
    {
      return -EBUSY;
    }
  memset(rx, 0, sizeof(*rx));
  rx->identity = rx;
  rx->board = config->board;
  rx->irq = config->irq;
  rx->receiver.notify = config->notify;
  rx->receiver.arg = config->argument;
  rx->tx_notify = config->tx_notify;
  rx->tx_argument = config->tx_argument;
  rx->modem_notify = config->modem_notify;
  rx->modem_argument = config->modem_argument;
  return 0;
}

int raspi4b_uart_rx_start(struct raspi4b_uart_rx_s *rx)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (rx->fault)
    {
      return -EUCLEAN;
    }
  if (rx->started)
    {
      return -EBUSY;
    }
  if (!board_ready(rx->board) || !rx->board->bus.uart.active ||
      !rx->irq->ready || rx->irq->fault)
    {
      return -EINVAL;
    }
  int (*notify)(void *) = rx->receiver.notify;
  void *argument = rx->receiver.arg;
  uintptr_t base = rx->board->resources.base;
  int ret = pl011_rx_prepare(&rx->receiver, base, notify, argument);
  if (ret < 0)
    {
      return ret;
    }
  putreg32(RX_IRQS | WAKE_IRQS, base + UART_ICR);
  ARM64_DSB();
  rx->modem_cts = (getreg32(base + UART_FR) & FR_CTS) != 0;
  rx->tx_waiting = false;
  rx->tx_cts_waiting = false;
  rx->modem_waiting = false;
  struct raspi4b_uart_irq_handler_s handler =
    { pending, handle, quiesce, rx };
  ret = raspi4b_uart_irq_attach(rx->irq, rx->board->uart, &handler);
  if (ret < 0)
    {
      return ret;
    }
  ret = pl011_rx_enable(&rx->receiver);
  if (ret == 0 && getreg32(base + UART_IMSC) != RX_IRQS)
    {
      ret = -EIO;
    }
  if (ret < 0)
    {
      return rollback_start(rx, ret);
    }
  ret = raspi4b_uart_irq_enable(rx->irq);
  if (ret < 0)
    {
      return rollback_start(rx, ret);
    }
  rx->started = true;
  return 0;
}

int raspi4b_uart_rx_stop(struct raspi4b_uart_rx_s *rx)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (rx->fault)
    {
      return -EUCLEAN;
    }
  if (!rx->started)
    {
      return 0;
    }
  int ret = raspi4b_uart_irq_detach(rx->irq, rx->board->uart);
  if (ret < 0)
    {
      rx->fault = true;
      rx->last_error = ret;
      return ret;
    }
  ret = fold_receiver_counters(rx);
  if (ret < 0)
    {
      rx->fault = true;
      rx->last_error = ret;
      return ret;
    }
  rx->started = false;
  return 0;
}

int raspi4b_uart_rx_read(struct raspi4b_uart_rx_s *rx, uint8_t *bytes,
                         size_t count, unsigned int timeout_us)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (rx->fault || rx->irq->fault)
    {
      rx->fault = true;
      if (rx->last_error == 0)
        {
          rx->last_error = rx->irq->last_error != 0 ?
                           rx->irq->last_error : -EUCLEAN;
        }
      return -EUCLEAN;
    }
  if (!rx->started || bytes == NULL || count == 0 || timeout_us == 0 ||
      timeout_us > 1000000u)
    {
      return -EINVAL;
    }

  struct raspi4b_uart_io_s *io = &rx->board->bus.io;
  uint64_t start = io->now_us(io->context);
  unsigned int operations = 0;
  unsigned int limit = timeout_us * 2u + 1024u;
  for (size_t i = 0; i < count; i++)
    {
      unsigned char byte = 0;
      uint64_t current = io->now_us(io->context);
      if (current < start || current - start >= timeout_us)
        {
          memset(bytes, 0, count);
          return -ETIMEDOUT;
        }
      for (;;)
        {
          int ret = pl011_rx_pop(&rx->receiver, &byte);
          if (ret == 1)
            {
              bytes[i] = byte;
              break;
            }
          if (ret < 0 && ret != -EAGAIN)
            {
              memset(bytes, 0, count);
              if (rx->irq->fault)
                {
                  rx->fault = true;
                  rx->last_error = ret;
                }
              return ret;
            }
          if (rx->irq->fault)
            {
              memset(bytes, 0, count);
              rx->fault = true;
              rx->last_error = -EUCLEAN;
              return -EUCLEAN;
            }
          uint64_t now = io->now_us(io->context);
          if (now < start || now - start >= timeout_us ||
              ++operations >= limit)
            {
              memset(bytes, 0, count);
              return -ETIMEDOUT;
            }
          io->relax(io->context);
        }
    }
  return 0;
}

int raspi4b_uart_rx_flush(struct raspi4b_uart_rx_s *rx)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (rx->fault || rx->irq->fault)
    {
      rx->fault = true;
      rx->last_error = rx->last_error != 0 ? rx->last_error : -EUCLEAN;
      return -EUCLEAN;
    }
  if (!rx->started)
    {
      return -EINVAL;
    }
  int ret = pl011_rx_flush(&rx->receiver);
  if (ret < 0)
    {
      rx->fault = true;
      rx->last_error = ret;
    }
  return ret;
}

int raspi4b_uart_rx_tx_arm(struct raspi4b_uart_rx_s *rx)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (rx->fault || rx->irq->fault)
    {
      rx->fault = true;
      rx->last_error = rx->last_error != 0 ? rx->last_error : -EUCLEAN;
      return -EUCLEAN;
    }
  if (!rx->started || rx->tx_notify == NULL)
    {
      return -EINVAL;
    }
  if (rx->tx_waiting)
    {
      return -EBUSY;
    }

  irqstate_t flags = enter_critical_section();
  uint32_t frame = getreg32(rx->board->resources.base + UART_FR);
  observe_cts(rx, (frame & FR_CTS) != 0);
  bool arm_tx = (frame & FR_TXFF) != 0;
  bool arm_cts = !arm_tx && rx->board->bus.uart.flow_control &&
                 (frame & FR_CTS) == 0;
  if (!arm_tx && !arm_cts)
    {
      leave_critical_section(flags);
      return 0;
    }

  rx->tx_waiting = true;
  rx->tx_cts_waiting = arm_cts;
  int ret = 0;
  if (arm_cts)
    {
      if (!rx->modem_waiting)
        {
          putreg32(CTS_IRQ, rx->board->resources.base + UART_ICR);
          ARM64_DSB();
          ret = pl011_rx_cts_mask(&rx->receiver, true);
          if (ret == 0 &&
              (getreg32(rx->board->resources.base + UART_FR) & FR_CTS) != 0)
            {
              observe_cts(rx, true);
              ret = pl011_rx_cts_mask(&rx->receiver, false);
              putreg32(CTS_IRQ, rx->board->resources.base + UART_ICR);
              ARM64_DSB();
              rx->tx_waiting = false;
              rx->tx_cts_waiting = false;
              leave_critical_section(flags);
              if (ret < 0)
                {
                  rx->fault = true;
                  rx->last_error = ret;
                  return ret;
                }
              return 0;
            }
        }
    }
  else
    {
      ret = pl011_rx_tx_mask(&rx->receiver, true);
    }
  if (ret < 0)
    {
      if (arm_cts)
        {
          if (!rx->modem_waiting)
            {
              (void)pl011_rx_cts_mask(&rx->receiver, false);
            }
        }
      else
        {
          (void)pl011_rx_tx_mask(&rx->receiver, false);
        }
      rx->tx_waiting = false;
      rx->tx_cts_waiting = false;
      rx->fault = true;
      rx->last_error = ret;
      leave_critical_section(flags);
      return ret;
    }
  leave_critical_section(flags);
  return 1;
}

int raspi4b_uart_rx_tx_disarm(struct raspi4b_uart_rx_s *rx)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (!rx->tx_waiting)
    {
      return 0;
    }

  irqstate_t flags = enter_critical_section();
  bool cts = rx->tx_cts_waiting;
  bool shared = cts && rx->modem_waiting;
  int ret = 0;
  if (!shared)
    {
      ret = cts ? pl011_rx_cts_mask(&rx->receiver, false) :
                  pl011_rx_tx_mask(&rx->receiver, false);
    }
  if (ret < 0)
    {
      rx->fault = true;
      rx->last_error = ret;
      leave_critical_section(flags);
      return ret;
    }
  rx->tx_waiting = false;
  rx->tx_cts_waiting = false;
  leave_critical_section(flags);
  return 0;
}

int raspi4b_uart_rx_modem_status(struct raspi4b_uart_rx_s *rx,
                                 struct pl011_uart_modem_s *modem)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (rx->fault || rx->irq->fault)
    {
      rx->fault = true;
      rx->last_error = rx->last_error != 0 ? rx->last_error : -EUCLEAN;
      return -EUCLEAN;
    }
  if (!rx->started || modem == NULL)
    {
      return -EINVAL;
    }
  int ret = raspi4b_uart_board_modem_status(rx->board, modem);
  if (ret < 0)
    {
      return ret;
    }
  irqstate_t flags = enter_critical_section();
  modem->cts =
    (getreg32(rx->board->resources.base + UART_FR) & FR_CTS) != 0;
  observe_cts(rx, modem->cts);
  leave_critical_section(flags);
  return 0;
}

int raspi4b_uart_rx_modem_arm(struct raspi4b_uart_rx_s *rx,
                              struct pl011_uart_modem_s *modem)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (rx->fault || rx->irq->fault)
    {
      rx->fault = true;
      rx->last_error = rx->last_error != 0 ? rx->last_error : -EUCLEAN;
      return -EUCLEAN;
    }
  if (!rx->started || modem == NULL)
    {
      return -EINVAL;
    }
  if (rx->modem_notify == NULL)
    {
      return -ENOTSUP;
    }
  if (rx->modem_waiting)
    {
      return -EBUSY;
    }

  /* Validate the four-pin route and preserve RTS observability before
   * changing the shared interrupt mask. */
  int ret = raspi4b_uart_board_modem_status(rx->board, modem);
  if (ret < 0)
    {
      return ret;
    }

  irqstate_t flags = enter_critical_section();
  bool before = (getreg32(rx->board->resources.base + UART_FR) & FR_CTS) != 0;
  modem->cts = before;
  observe_cts(rx, before);
  bool shared = rx->tx_waiting && rx->tx_cts_waiting;
  if (!shared)
    {
      putreg32(CTS_IRQ, rx->board->resources.base + UART_ICR);
      ARM64_DSB();
      ret = pl011_rx_cts_mask(&rx->receiver, true);
      if (ret == 0)
        {
          bool after =
            (getreg32(rx->board->resources.base + UART_FR) & FR_CTS) != 0;
          if (after != before)
            {
              observe_cts(rx, after);
              ret = pl011_rx_cts_mask(&rx->receiver, false);
              putreg32(CTS_IRQ, rx->board->resources.base + UART_ICR);
              ARM64_DSB();
              leave_critical_section(flags);
              if (ret < 0)
                {
                  rx->fault = true;
                  rx->last_error = ret;
                  return ret;
                }
              return 0;
            }
        }
    }
  if (ret < 0)
    {
      (void)pl011_rx_cts_mask(&rx->receiver, false);
      rx->fault = true;
      rx->last_error = ret;
      leave_critical_section(flags);
      return ret;
    }
  rx->modem_waiting = true;
  leave_critical_section(flags);
  return 1;
}

int raspi4b_uart_rx_modem_disarm(struct raspi4b_uart_rx_s *rx)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (!rx->modem_waiting)
    {
      return 0;
    }

  irqstate_t flags = enter_critical_section();
  int ret = 0;
  if (!(rx->tx_waiting && rx->tx_cts_waiting))
    {
      ret = pl011_rx_cts_mask(&rx->receiver, false);
    }
  if (ret < 0)
    {
      rx->fault = true;
      rx->last_error = ret;
    }
  else
    {
      rx->modem_waiting = false;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_uart_rx_counters(struct raspi4b_uart_rx_s *rx,
                             struct raspi4b_uart_rx_counters_s *counters)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (rx->fault || rx->irq->fault)
    {
      rx->fault = true;
      rx->last_error = rx->last_error != 0 ? rx->last_error : -EUCLEAN;
      return -EUCLEAN;
    }
  if (counters == NULL)
    {
      return -EINVAL;
    }

  irqstate_t flags = enter_critical_section();
  counters->cts = rx->cts_changes;
  counters->rx = rx->completed.rx;
  counters->frame = rx->completed.frame;
  counters->overrun = rx->completed.overrun;
  counters->parity = rx->completed.parity;
  counters->brk = rx->completed.brk;
  counters->buf_overrun = rx->completed.buf_overrun;
  if (rx->started)
    {
      struct pl011_rx_counters_s current;
      int ret = pl011_rx_counters(&rx->receiver, &current);
      if (ret < 0)
        {
          rx->fault = true;
          rx->last_error = ret;
          leave_critical_section(flags);
          return ret;
        }
      counters->rx += current.rx;
      counters->frame += current.frame;
      counters->overrun += current.overrun;
      counters->parity += current.parity;
      counters->brk += current.brk;
      counters->buf_overrun += current.buf_overrun;
    }
  leave_critical_section(flags);
  return 0;
}

int raspi4b_uart_rx_errors(struct raspi4b_uart_rx_s *rx, uint32_t *mask)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (mask == NULL)
    {
      return -EINVAL;
    }
  if (rx->fault || rx->irq->fault)
    {
      rx->fault = true;
      rx->last_error = rx->last_error != 0 ? rx->last_error : -EUCLEAN;
      return -EUCLEAN;
    }
  if (!rx->started)
    {
      return -EINVAL;
    }
  return pl011_rx_error_pending(&rx->receiver, mask);
}

int raspi4b_uart_rx_take_errors(struct raspi4b_uart_rx_s *rx,
                                uint32_t allowed_mask)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (rx->fault || rx->irq->fault)
    {
      rx->fault = true;
      rx->last_error = rx->last_error != 0 ? rx->last_error : -EUCLEAN;
      return -EUCLEAN;
    }
  if (!rx->started)
    {
      return -EINVAL;
    }
  return pl011_rx_error_take(&rx->receiver, allowed_mask);
}

int raspi4b_uart_rx_uninitialize(struct raspi4b_uart_rx_s *rx)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (rx->fault)
    {
      return -EUCLEAN;
    }
  if (rx->started)
    {
      return -EBUSY;
    }
  memset(rx, 0, sizeof(*rx));
  return 0;
}

int raspi4b_uart_rx_recover_close(struct raspi4b_uart_rx_s *rx)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(rx))
    {
      return -ENODEV;
    }
  if (!rx->fault && !rx->started)
    {
      return -EINVAL;
    }
  int ret = quiesce(rx);
  if (ret < 0)
    {
      rx->fault = true;
      rx->last_error = ret;
      return ret;
    }
  unsigned int bit = 1u << (rx->board->uart - 2u);
  if (rx->irq->identity == rx->irq && rx->irq->ready &&
      (rx->irq->active & bit) != 0)
    {
      rx->fault = true;
      rx->last_error = -EUCLEAN;
      return -EUCLEAN;
    }
  memset(rx, 0, sizeof(*rx));
  return 0;
}
