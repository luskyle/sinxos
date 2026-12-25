/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_uart_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "sinxos/arch/arch.h"

#include "sinxos/arch/irq.h"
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

static int fail_session(struct raspi4b_aux_uart_irq_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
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

int raspi4b_aux_uart_irq_start(struct raspi4b_aux_uart_irq_s *session)
{
  int ret;

  if (!valid(session) || session->uart == NULL ||
      session->dispatcher == NULL)
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->started)
    {
      return -EBUSY;
    }
  ret = raspi4b_aux_irq_enable(session->dispatcher);
  if (ret == 0)
    {
      ret = bcm2835_aux_uart_rx_enable(session->uart);
    }
  if (ret < 0)
    {
      int cleanup = raspi4b_aux_irq_disable(session->dispatcher);
      if (cleanup < 0)
        {
          return fail_session(session, -EUCLEAN);
        }
      session->last_error = ret;
      return ret;
    }
  session->started = true;
  session->starts++;
  return 0;
}

int raspi4b_aux_uart_irq_stop(struct raspi4b_aux_uart_irq_s *session)
{
  int ret;

  if (!valid(session) || session->uart == NULL ||
      session->dispatcher == NULL)
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->started)
    {
      return -EINVAL;
    }
  ret = bcm2835_aux_uart_rx_disable(session->uart);
  if (ret < 0)
    {
      session->fault = true;
      session->last_error = ret;
      return ret;
    }
  ret = raspi4b_aux_irq_disable(session->dispatcher);
  if (ret < 0)
    {
      session->fault = true;
      session->last_error = ret;
      return ret;
    }
  session->started = false;
  session->stops++;
  return 0;
}

int raspi4b_aux_uart_irq_recover_close(
  struct raspi4b_aux_uart_irq_s *session)
{
  int ret;

  if (!valid(session) || session->uart == NULL ||
      session->dispatcher == NULL)
    {
      return -ENODEV;
    }
  ret = bcm2835_aux_uart_rx_disable(session->uart);
  if (ret < 0)
    {
      session->fault = true;
      session->last_error = ret;
      return ret;
    }
  if (session->dispatcher->identity != NULL &&
      session->dispatcher->fault)
    {
      session->fault = true;
      session->last_error = -EUCLEAN;
      return -EUCLEAN;
    }
  if (session->dispatcher->identity != NULL &&
      session->dispatcher->active != 0)
    {
      ret = raspi4b_aux_irq_detach(session->dispatcher,
                                   RASPI4B_AUX_IRQ_UART);
      if (ret < 0)
        {
          session->fault = true;
          session->last_error = ret;
          return ret;
        }
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_aux_uart_irq_read(struct raspi4b_aux_uart_irq_s *session,
                              uint8_t *bytes, size_t count,
                              unsigned int timeout_us,
                              uint64_t (*now_us)(void *context),
                              void *now_context)
{
  uint64_t start;
  unsigned int polls = 0;
  size_t got = 0;

  if (!valid(session) || session->uart == NULL || bytes == NULL ||
      count == 0 || timeout_us == 0 || timeout_us > 1000000u ||
      now_us == NULL)
    {
      return -EINVAL;
    }
  if (!session->started || session->fault)
    {
      return session->fault ? -EUCLEAN : -ENODEV;
    }
  start = now_us(now_context);
  while (got < count)
    {
      int ret = bcm2835_aux_uart_rx_pop(session->uart, &bytes[got]);

      if (ret == 1)
        {
          got++;
          continue;
        }
      if (ret != -EAGAIN)
        {
          memset(bytes, 0, count);
          return ret;
        }
      if (now_us(now_context) - start >= timeout_us ||
          ++polls > timeout_us * 2u + 1024u)
        {
          memset(bytes, 0, count);
          return -ETIMEDOUT;
        }
      up_udelay(1);
    }
  return 0;
}
