/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_cec_protocol.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_cec_protocol.h"

static bool protocol_valid(
  const struct bcm2711_hdmi_cec_protocol_s *protocol)
{
  return protocol != NULL && protocol->identity == protocol &&
         protocol->ready && protocol->ops.begin != NULL &&
         protocol->count <= BCM2711_HDMI_CEC_PROTOCOL_QUEUE_DEPTH;
}

static bool message_valid(const uint8_t *message, size_t length)
{
  uint8_t initiator;

  if (message == NULL || length == 0u ||
      length > BCM2711_HDMI_CEC_MAX_MESSAGE)
    {
      return false;
    }
  initiator = (uint8_t)((message[0] >> 4u) & 0x0fu);
  return initiator != BCM2711_HDMI_CEC_ADDR_UNREGISTERED;
}

static void protocol_fault(struct bcm2711_hdmi_cec_protocol_s *protocol,
                           int error)
{
  protocol->fault = true;
  protocol->last_error = error;
}

/* The caller reserves a start under the critical section by setting
 * starting. Hardware callbacks are invoked with interrupts enabled. */
static int protocol_launch(struct bcm2711_hdmi_cec_protocol_s *protocol,
                           const uint8_t *message, size_t length,
                           bool discard_on_failure)
{
  irqstate_t flags;
  int ret = protocol->ops.begin(protocol->ops.context, message, length);

  flags = enter_critical_section();
  if (ret < 0)
    {
      if (discard_on_failure && protocol->count != 0u)
        {
          protocol->head = (protocol->head + 1u) %
                           BCM2711_HDMI_CEC_PROTOCOL_QUEUE_DEPTH;
          protocol->count--;
          protocol->accepted--;
        }
      protocol->starting = false;
      protocol_fault(protocol, ret);
    }
  else if (protocol->fault || protocol->active || !protocol->starting)
    {
      protocol->starting = false;
      protocol_fault(protocol, -EIO);
      ret = -EIO;
    }
  else
    {
      protocol->starting = false;
      protocol->active = true;
      protocol->started++;
    }
  leave_critical_section(flags);
  return ret;
}

static void protocol_pop(struct bcm2711_hdmi_cec_protocol_s *protocol)
{
  protocol->head = (protocol->head + 1u) %
                   BCM2711_HDMI_CEC_PROTOCOL_QUEUE_DEPTH;
  protocol->count--;
  protocol->active = false;
}

int bcm2711_hdmi_cec_protocol_initialize(
  struct bcm2711_hdmi_cec_protocol_s *protocol,
  const struct bcm2711_hdmi_cec_protocol_ops_s *ops)
{
  if (protocol == NULL || ops == NULL || ops->begin == NULL ||
      protocol->identity != NULL)
    {
      return -EINVAL;
    }
  memset(protocol, 0, sizeof(*protocol));
  protocol->ops = *ops;
  protocol->identity = protocol;
  protocol->ready = true;
  return 0;
}

int bcm2711_hdmi_cec_protocol_transmit(
  struct bcm2711_hdmi_cec_protocol_s *protocol,
  const uint8_t *message, size_t length, unsigned int attempts)
{
  struct bcm2711_hdmi_cec_protocol_message_s *entry;
  const uint8_t *launch_message = NULL;
  size_t launch_length = 0u;
  unsigned int tail;
  bool launch = false;
  irqstate_t flags;

  if (!protocol_valid(protocol) || !message_valid(message, length) ||
      attempts == 0u || attempts > BCM2711_HDMI_CEC_PROTOCOL_MAX_ATTEMPTS)
    {
      return !protocol_valid(protocol) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  flags = enter_critical_section();
  if (protocol->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  if (protocol->count == BCM2711_HDMI_CEC_PROTOCOL_QUEUE_DEPTH)
    {
      leave_critical_section(flags);
      return -ENOSPC;
    }
  tail = (protocol->head + protocol->count) %
         BCM2711_HDMI_CEC_PROTOCOL_QUEUE_DEPTH;
  entry = &protocol->queue[tail];
  memset(entry, 0, sizeof(*entry));
  memcpy(entry->bytes, message, length);
  entry->length = (uint8_t)length;
  entry->attempts = (uint8_t)attempts;
  protocol->count++;
  protocol->accepted++;
  if (!protocol->active && !protocol->starting && tail == protocol->head)
    {
      protocol->starting = true;
      launch_message = entry->bytes;
      launch_length = entry->length;
      launch = true;
    }
  leave_critical_section(flags);
  return launch ? protocol_launch(protocol, launch_message, launch_length,
                                  true) : 0;
}

int bcm2711_hdmi_cec_protocol_tx_complete(
  struct bcm2711_hdmi_cec_protocol_s *protocol,
  enum bcm2711_hdmi_cec_tx_result_e result)
{
  struct bcm2711_hdmi_cec_protocol_message_s *message;
  const uint8_t *launch_message = NULL;
  size_t launch_length = 0u;
  bool launch = false;
  bool retry = false;
  irqstate_t flags;
  int ret;

  if (!protocol_valid(protocol))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (result != BCM2711_HDMI_CEC_TX_OK &&
      result != BCM2711_HDMI_CEC_TX_NACK &&
      result != BCM2711_HDMI_CEC_TX_ARBITRATION_LOST &&
      result != BCM2711_HDMI_CEC_TX_DEVICE_ERROR)
    {
      return -EINVAL;
    }
  flags = enter_critical_section();
  if (protocol->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  if (!protocol->active || protocol->starting || protocol->count == 0u)
    {
      leave_critical_section(flags);
      return protocol->starting ? -EAGAIN : -ENOENT;
    }
  message = &protocol->queue[protocol->head];
  protocol->last_tx_result = result;
  if (result == BCM2711_HDMI_CEC_TX_NACK && message->attempts > 1u)
    {
      message->attempts--;
      protocol->retries++;
      protocol->active = false;
      retry = true;
    }
  else
    {
      protocol_pop(protocol);
      if (result == BCM2711_HDMI_CEC_TX_OK)
        {
          protocol->completed++;
          protocol->last_error = 0;
          ret = 0;
        }
      else
        {
          protocol->failed++;
          ret = result == BCM2711_HDMI_CEC_TX_NACK ? -EREMOTEIO : -EIO;
          protocol->last_error = ret;
        }
    }
  if ((retry || result == BCM2711_HDMI_CEC_TX_OK ||
       ret < 0) && !protocol->active && !protocol->fault &&
      protocol->count != 0u)
    {
      launch_message = protocol->queue[protocol->head].bytes;
      launch_length = protocol->queue[protocol->head].length;
      protocol->starting = true;
      launch = true;
    }
  leave_critical_section(flags);
  if (launch)
    {
      int next = protocol_launch(protocol, launch_message, launch_length,
                                 false);
      if (next < 0)
        {
          return next;
        }
    }
  return retry ? 0 : ret;
}

int bcm2711_hdmi_cec_protocol_rx(
  struct bcm2711_hdmi_cec_protocol_s *protocol,
  const uint8_t *message, size_t length)
{
  irqstate_t flags;

  if (!protocol_valid(protocol) || !message_valid(message, length))
    {
      return !protocol_valid(protocol) ? -ENODEV : -EINVAL;
    }
  flags = enter_critical_section();
  if (protocol->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  if (protocol->rx_pending)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  memcpy(protocol->rx, message, length);
  protocol->rx_length = (uint8_t)length;
  protocol->rx_pending = true;
  protocol->received++;
  leave_critical_section(flags);
  return 0;
}

int bcm2711_hdmi_cec_protocol_receive(
  struct bcm2711_hdmi_cec_protocol_s *protocol,
  uint8_t *message, size_t *length)
{
  irqstate_t flags;

  if (!protocol_valid(protocol) || message == NULL || length == NULL)
    {
      return !protocol_valid(protocol) ? -ENODEV : -EINVAL;
    }
  flags = enter_critical_section();
  if (protocol->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  if (!protocol->rx_pending)
    {
      leave_critical_section(flags);
      return -ENOENT;
    }
  if (*length < protocol->rx_length)
    {
      leave_critical_section(flags);
      return -ENOSPC;
    }
  memcpy(message, protocol->rx, protocol->rx_length);
  *length = protocol->rx_length;
  protocol->rx_length = 0u;
  protocol->rx_pending = false;
  protocol->delivered++;
  leave_critical_section(flags);
  return 0;
}

int bcm2711_hdmi_cec_protocol_timeout(
  struct bcm2711_hdmi_cec_protocol_s *protocol)
{
  irqstate_t flags;

  if (!protocol_valid(protocol))
    {
      return -ENODEV;
    }
  flags = enter_critical_section();
  if (protocol->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  if (!protocol->active)
    {
      leave_critical_section(flags);
      return -ENOENT;
    }
  protocol->failed++;
  protocol_fault(protocol, -ETIMEDOUT);
  leave_critical_section(flags);
  return -ETIMEDOUT;
}

int bcm2711_hdmi_cec_protocol_stop(
  struct bcm2711_hdmi_cec_protocol_s *protocol)
{
  irqstate_t flags;
  int ret;

  if (!protocol_valid(protocol))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  flags = enter_critical_section();
  ret = protocol->fault ? -EUCLEAN :
        protocol->active || protocol->starting || protocol->count != 0u ||
        protocol->rx_pending ? -EBUSY : 0;
  leave_critical_section(flags);
  return ret;
}

int bcm2711_hdmi_cec_protocol_recover_close(
  struct bcm2711_hdmi_cec_protocol_s *protocol)
{
  irqstate_t flags;
  int ret;

  if (!protocol_valid(protocol))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  flags = enter_critical_section();
  if (!protocol->fault)
    {
      ret = protocol->active || protocol->starting ||
            protocol->count != 0u || protocol->rx_pending ? -EBUSY : 0;
    }
  else
    {
      protocol->head = 0u;
      protocol->count = 0u;
      protocol->rx_length = 0u;
      protocol->active = false;
      protocol->starting = false;
      protocol->rx_pending = false;
      protocol->fault = false;
      protocol->last_error = 0;
      ret = 0;
    }
  leave_critical_section(flags);
  return ret;
}

int bcm2711_hdmi_cec_protocol_uninitialize(
  struct bcm2711_hdmi_cec_protocol_s *protocol)
{
  irqstate_t flags;
  int ret;

  if (!protocol_valid(protocol))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  flags = enter_critical_section();
  ret = protocol->fault || protocol->active || protocol->starting ||
        protocol->count != 0u || protocol->rx_pending ?
        (protocol->fault ? -EUCLEAN : -EBUSY) : 0;
  if (ret == 0)
    {
      memset(protocol, 0, sizeof(*protocol));
    }
  leave_critical_section(flags);
  return ret;
}
