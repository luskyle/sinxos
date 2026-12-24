/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_uart_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_aux_uart_irq.h"

static bool valid(struct raspi4b_aux_uart_irq_s *session)
{
  return session != NULL && session->identity == session && session->ready;
}

static int uart_pending(void *argument)
{
  struct raspi4b_aux_uart_irq_s *session = argument;

  if (!valid(session) || session->uart == NULL)
    {
      return -EINVAL;
    }
  return bcm2835_aux_uart_rx_pending(session->uart);
}

static int uart_handle(void *argument)
{
  struct raspi4b_aux_uart_irq_s *session = argument;

  if (!valid(session) || session->uart == NULL)
    {
      return -EINVAL;
    }
  return bcm2835_aux_uart_rx_interrupt(session->uart);
}

static int uart_quiesce(void *argument)
{
  struct raspi4b_aux_uart_irq_s *session = argument;

  if (!valid(session) || session->uart == NULL)
    {
      return -EINVAL;
    }
  return bcm2835_aux_uart_rx_disable(session->uart);
}

int raspi4b_aux_uart_irq_attach(struct raspi4b_aux_uart_irq_s *session,
                                struct bcm2835_aux_uart_s *uart,
                                struct raspi4b_aux_irq_s *dispatcher)
{
  struct raspi4b_aux_irq_handler_s handler =
    {
      .pending = uart_pending,
      .handle = uart_handle,
      .quiesce = uart_quiesce,
      .argument = session
    };
  int ret;

  if (session == NULL || uart == NULL || dispatcher == NULL ||
      session->identity != NULL)
    {
      return -EINVAL;
    }
  if (uart->rx_enabled)
    {
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  session->uart = uart;
  session->dispatcher = dispatcher;
  session->identity = session;
  ret = raspi4b_aux_irq_attach(dispatcher, RASPI4B_AUX_IRQ_UART, &handler);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }
  session->attached = true;
  session->ready = true;
  return 0;
}

int raspi4b_aux_uart_irq_detach(struct raspi4b_aux_uart_irq_s *session)
{
  int ret;

  if (!valid(session) || !session->attached)
    {
      return -ENODEV;
    }
  ret = raspi4b_aux_irq_detach(session->dispatcher, RASPI4B_AUX_IRQ_UART);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
