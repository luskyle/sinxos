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

static int pending(void *argument)
{
  struct raspi4b_uart_rx_s *rx = argument;
  uint32_t status = getreg32(rx->board->resources.base + UART_MIS);
  uint32_t allowed = RX_IRQS | (rx->tx_waiting ? WAKE_IRQS : 0u);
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
  uint32_t allowed = RX_IRQS | (rx->tx_waiting ? WAKE_IRQS : 0u);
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
  if ((status & WAKE_IRQS) != 0)
    {
      if (!rx->tx_waiting || rx->tx_notify == NULL)
        {
          return -EIO;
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
      putreg32(WAKE_IRQS, rx->board->resources.base + UART_ICR);
      ARM64_DSB();
      if ((getreg32(rx->board->resources.base + UART_MIS) & WAKE_IRQS) != 0)
        {
          return -EIO;
        }
      rx->tx_waiting = false;
      ret = rx->tx_notify(rx->tx_argument);
      if (ret < 0)
        {
          return ret;
        }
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
  uint32_t frame = getreg32(rx->board->resources.base + UART_FR);
  bool arm_tx = (frame & FR_TXFF) != 0;
  bool arm_cts = !arm_tx && rx->board->bus.uart.flow_control &&
                 (frame & FR_CTS) == 0;
  if (!arm_tx && !arm_cts)
    {
      return 0;
    }

  rx->tx_waiting = true;
  int ret = 0;
  if (arm_cts)
    {
      putreg32(CTS_IRQ, rx->board->resources.base + UART_ICR);
      ARM64_DSB();
      ret = pl011_rx_cts_mask(&rx->receiver, true);
    }
  else
    {
      ret = pl011_rx_tx_mask(&rx->receiver, true);
    }
  if (ret < 0)
    {
      (void)pl011_rx_tx_mask(&rx->receiver, false);
      (void)pl011_rx_cts_mask(&rx->receiver, false);
      rx->tx_waiting = false;
      rx->fault = true;
      rx->last_error = ret;
      return ret;
    }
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
  int ret = pl011_rx_tx_mask(&rx->receiver, false);
  if (ret < 0)
    {
      rx->fault = true;
      rx->last_error = ret;
      return ret;
    }
  ret = pl011_rx_cts_mask(&rx->receiver, false);
  if (ret < 0)
    {
      rx->fault = true;
      rx->last_error = ret;
      return ret;
    }
  rx->tx_waiting = false;
  return 0;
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
