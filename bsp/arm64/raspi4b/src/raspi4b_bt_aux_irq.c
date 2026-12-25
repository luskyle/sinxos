/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_aux_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_bt_aux_irq.h"

static int bridge_notify(void *argument)
{
  (void)argument;
  return 0;
}

static bool valid(const struct raspi4b_bt_aux_irq_s *bridge)
{
  return bridge != NULL && bridge->identity == bridge && bridge->ready;
}

static int bridge_initialize(void *context,
                             struct bcm2835_aux_uart_s *uart)
{
  struct raspi4b_bt_aux_irq_s *bridge = context;

  if (!valid(bridge) || uart == NULL || bridge->uart_irq == NULL)
    {
      return -EINVAL;
    }
  if (bridge->initialized || bridge->fault)
    {
      return bridge->fault ? -EUCLEAN : -EBUSY;
    }
  int ret = bcm2835_aux_uart_rx_prepare(uart, bridge_notify, bridge);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_aux_uart_irq_attach(bridge->uart_irq, uart,
                                   bridge->dispatcher);
  if (ret < 0)
    {
      bridge->last_error = ret;
      return ret;
    }
  bridge->initialized = true;
  return ret;
}

static int bridge_start(void *context)
{
  struct raspi4b_bt_aux_irq_s *bridge = context;
  int ret;

  if (!valid(bridge) || bridge->uart_irq == NULL)
    {
      return -ENODEV;
    }
  if (bridge->fault)
    {
      return -EUCLEAN;
    }
  if (bridge->started)
    {
      return -EBUSY;
    }
  ret = raspi4b_aux_uart_irq_start(bridge->uart_irq);
  if (ret < 0)
    {
      bridge->last_error = ret;
      return ret;
    }
  bridge->started = true;
  return 0;
}

static int bridge_read(void *context, uint8_t *bytes, size_t count,
                       unsigned int timeout_us)
{
  struct raspi4b_bt_aux_irq_s *bridge = context;

  if (!valid(bridge) || bridge->uart_irq == NULL)
    {
      return -ENODEV;
    }
  if (bridge->fault)
    {
      return -EUCLEAN;
    }
  if (!bridge->started)
    {
      return -ENODEV;
    }
  return raspi4b_aux_uart_irq_read(bridge->uart_irq, bytes, count,
                                   timeout_us, bridge->now_us,
                                   bridge->now_context);
}

static int bridge_stop(void *context)
{
  struct raspi4b_bt_aux_irq_s *bridge = context;
  int ret;

  if (!valid(bridge) || bridge->uart_irq == NULL)
    {
      return -ENODEV;
    }
  if (!bridge->initialized)
    {
      return -EINVAL;
    }
  if (!bridge->stopped)
    {
      ret = raspi4b_aux_uart_irq_stop(bridge->uart_irq);
      if (ret < 0)
        {
          bridge->fault = true;
          bridge->last_error = ret;
          return ret;
        }
      bridge->stopped = true;
    }
  bridge->started = false;
  if (bridge->dispatcher != NULL &&
      bridge->dispatcher->identity == NULL)
    {
      bridge->detached = true;
      return 0;
    }
  ret = raspi4b_aux_uart_irq_detach(bridge->uart_irq);
  if (ret < 0)
    {
      bridge->fault = true;
      bridge->last_error = ret;
      return ret;
    }
  bridge->detached = true;
  return 0;
}

static int bridge_recover(void *context)
{
  struct raspi4b_bt_aux_irq_s *bridge = context;
  int ret;

  if (!valid(bridge) || bridge->uart_irq == NULL)
    {
      return -ENODEV;
    }
  ret = raspi4b_aux_uart_irq_recover_close(bridge->uart_irq);
  if (ret < 0)
    {
      bridge->fault = true;
      bridge->last_error = ret;
      return ret;
    }
  bridge->started = false;
  bridge->stopped = true;
  bridge->detached = true;
  return 0;
}

int raspi4b_bt_aux_irq_initialize(
  struct raspi4b_bt_aux_irq_s *bridge,
  struct raspi4b_aux_irq_s *dispatcher,
  struct raspi4b_aux_uart_irq_s *uart_irq,
  uint64_t (*now_us)(void *context), void *now_context)
{
  if (bridge == NULL || dispatcher == NULL || uart_irq == NULL ||
      now_us == NULL || bridge->identity != NULL)
    {
      return -EINVAL;
    }
  memset(bridge, 0, sizeof(*bridge));
  bridge->identity = bridge;
  bridge->dispatcher = dispatcher;
  bridge->uart_irq = uart_irq;
  bridge->now_us = now_us;
  bridge->now_context = now_context;
  bridge->ready = true;
  return 0;
}

int raspi4b_bt_aux_irq_receive(
  struct raspi4b_bt_aux_irq_s *bridge,
  struct raspi4b_bt_receive_s *receive)
{
  if (!valid(bridge) || receive == NULL)
    {
      return -EINVAL;
    }
  receive->initialize = bridge_initialize;
  receive->start = bridge_start;
  receive->read = bridge_read;
  receive->stop = bridge_stop;
  receive->recover = bridge_recover;
  receive->context = bridge;
  return 0;
}

int raspi4b_bt_aux_irq_close(struct raspi4b_bt_aux_irq_s *bridge)
{
  int ret;

  if (!valid(bridge))
    {
      return -ENODEV;
    }
  if (bridge->started)
    {
      return -EBUSY;
    }
  if (bridge->uart_irq == NULL)
    {
      bridge->fault = true;
      bridge->last_error = -EINVAL;
      return -EINVAL;
    }
  if (bridge->uart_irq->identity == NULL)
    {
      memset(bridge, 0, sizeof(*bridge));
      return 0;
    }
  if (bridge->uart_irq->identity != NULL)
    {
      ret = raspi4b_aux_uart_irq_recover_close(bridge->uart_irq);
      if (ret < 0)
        {
          bridge->fault = true;
          bridge->last_error = ret;
          return ret;
        }
    }
  memset(bridge, 0, sizeof(*bridge));
  return 0;
}

int raspi4b_bt_aux_irq_recover_close(
  struct raspi4b_bt_aux_irq_s *bridge)
{
  int ret;

  if (!valid(bridge))
    {
      return -ENODEV;
    }
  if (bridge->uart_irq == NULL)
    {
      bridge->fault = true;
      bridge->last_error = -EINVAL;
      return -EINVAL;
    }
  if (bridge->uart_irq->identity == NULL)
    {
      memset(bridge, 0, sizeof(*bridge));
      return 0;
    }
  if (bridge->uart_irq->identity != NULL)
    {
      ret = raspi4b_aux_uart_irq_recover_close(bridge->uart_irq);
      if (ret < 0)
        {
          bridge->fault = true;
          bridge->last_error = ret;
          return ret;
        }
    }
  memset(bridge, 0, sizeof(*bridge));
  return 0;
}
