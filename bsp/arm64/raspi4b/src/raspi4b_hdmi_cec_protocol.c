/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_protocol.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_cec_protocol.h"

static bool owner_valid(const struct raspi4b_hdmi_cec_protocol_s *owner)
{
  return owner != NULL && owner->identity == owner && owner->ready &&
         owner->irq != NULL && owner->irq->identity == owner->irq &&
         owner->irq->ready && owner->protocol.identity == &owner->protocol &&
         owner->protocol.ready;
}

static int protocol_begin(void *context, const uint8_t *message, size_t length)
{
  struct raspi4b_hdmi_cec_protocol_s *owner = context;
  int ret;

  if (!owner->irq->hdmi->cec.enabled || !owner->irq->hdmi->clock_acquired)
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_cec_session_transmit_start(&owner->irq->hdmi->cec,
                                                 message, length);
  if (ret < 0 && owner->irq->hdmi->cec.fault)
    {
      owner->fault = true;
      owner->last_error = ret;
    }
  return ret;
}

int raspi4b_hdmi_cec_protocol_initialize(
  struct raspi4b_hdmi_cec_protocol_s *owner,
  struct raspi4b_hdmi_cec_irq_s *irq)
{
  struct bcm2711_hdmi_cec_protocol_ops_s ops = { protocol_begin, owner };
  int ret;

  if (owner == NULL || irq == NULL || owner->identity != NULL ||
      irq->identity != irq || !irq->ready)
    {
      return -EINVAL;
    }
  memset(owner, 0, sizeof(*owner));
  owner->irq = irq;
  ret = bcm2711_hdmi_cec_protocol_initialize(&owner->protocol, &ops);
  if (ret < 0)
    {
      memset(owner, 0, sizeof(*owner));
      return ret;
    }
  owner->identity = owner;
  owner->ready = true;
  return 0;
}

int raspi4b_hdmi_cec_protocol_start(
  struct raspi4b_hdmi_cec_protocol_s *owner)
{
  int ret;

  if (!owner_valid(owner))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (owner->fault || owner->protocol.fault || owner->irq->fault ||
      owner->started)
    {
      return owner->fault || owner->protocol.fault || owner->irq->fault ?
             -EUCLEAN : -EBUSY;
    }
  ret = raspi4b_hdmi_cec_irq_start(owner->irq);
  if (ret < 0)
    {
      if (owner->irq->fault)
        {
          owner->fault = true;
          owner->last_error = ret;
        }
      return ret;
    }
  owner->started = true;
  owner->last_error = 0;
  return 0;
}

int raspi4b_hdmi_cec_protocol_transmit(
  struct raspi4b_hdmi_cec_protocol_s *owner, const uint8_t *message,
  size_t length, unsigned int attempts)
{
  int ret;

  if (!owner_valid(owner))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (owner->fault || owner->protocol.fault || owner->irq->fault ||
      !owner->started || !owner->irq->hdmi->cec.enabled ||
      !owner->irq->hdmi->clock_acquired)
    {
      return owner->fault || owner->protocol.fault || owner->irq->fault ?
             -EUCLEAN : -EBUSY;
    }
  ret = bcm2711_hdmi_cec_protocol_transmit(&owner->protocol, message,
                                            length, attempts);
  if (ret < 0)
    {
      if (owner->protocol.fault || owner->irq->hdmi->cec.fault)
        {
          owner->fault = true;
          owner->last_error = ret;
        }
      else
        {
          owner->last_error = ret;
        }
    }
  return ret;
}

int raspi4b_hdmi_cec_protocol_service(
  struct raspi4b_hdmi_cec_protocol_s *owner, uint32_t *events)
{
  struct raspi4b_hdmi_cec_irq_s *irq;
  uint32_t consumed;
  int ret;

  if (!owner_valid(owner) || events == NULL)
    {
      return !owner_valid(owner) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (owner->fault || owner->protocol.fault || owner->irq->fault ||
      !owner->started)
    {
      return owner->fault || owner->protocol.fault || owner->irq->fault ?
             -EUCLEAN : -EBUSY;
    }
  irq = owner->irq;
  /* The event core services TX and RX together. Keep a latched frame while
   * either receive slot is occupied so a second frame cannot be discarded. */
  if (owner->protocol.rx_pending || irq->irq.received_valid)
    {
      return -EBUSY;
    }
  ret = raspi4b_hdmi_cec_irq_service(irq, &consumed);
  if (ret < 0)
    {
      if (owner->irq->fault)
        {
          owner->fault = true;
          owner->last_error = ret;
        }
      return ret;
    }
  if ((consumed & BCM2711_HDMI_CEC_EVENT_TX) != 0u)
    {
      enum bcm2711_hdmi_cec_tx_result_e result =
        irq->irq.tx_good ? BCM2711_HDMI_CEC_TX_OK :
        BCM2711_HDMI_CEC_TX_NACK;
      ret = bcm2711_hdmi_cec_protocol_tx_complete(&owner->protocol, result);
      if (ret < 0)
        {
          if (owner->protocol.fault)
            {
              owner->fault = true;
              owner->last_error = ret;
              return ret;
            }
          /* A terminal NACK is a frame result, not a controller fault. */
          owner->last_error = ret;
        }
    }
  if ((consumed & BCM2711_HDMI_CEC_EVENT_RX) != 0u &&
      irq->irq.rx_ready && irq->irq.rx_good &&
      !owner->protocol.rx_pending)
    {
      uint8_t message[BCM2711_HDMI_CEC_MAX_MESSAGE];
      size_t length = sizeof(message);

      ret = bcm2711_hdmi_cec_irq_receive(&irq->irq, message, &length);
      if (ret == 0)
        {
          ret = bcm2711_hdmi_cec_protocol_rx(&owner->protocol, message,
                                              length);
        }
      if (ret < 0)
        {
          owner->fault = true;
          owner->last_error = ret;
          return ret;
        }
    }
  *events = consumed;
  return 0;
}

int raspi4b_hdmi_cec_protocol_receive(
  struct raspi4b_hdmi_cec_protocol_s *owner, uint8_t *message, size_t *length)
{
  int ret;

  if (!owner_valid(owner))
    {
      return -ENODEV;
    }
  if (owner->fault || owner->protocol.fault || owner->irq->fault)
    {
      return -EUCLEAN;
    }
  if (!owner->protocol.rx_pending && !owner->irq->irq.received_valid)
    {
      return -ENOENT;
    }
  if (message == NULL || length == NULL)
    {
      return -EINVAL;
    }
  if (owner->protocol.rx_pending && *length < owner->protocol.rx_length)
    {
      return -ENOSPC;
    }
  if (!owner->protocol.rx_pending)
    {
      uint8_t pending[BCM2711_HDMI_CEC_MAX_MESSAGE];
      size_t pending_length = sizeof(pending);

      ret = bcm2711_hdmi_cec_irq_receive(&owner->irq->irq, pending,
                                          &pending_length);
      if (ret == 0)
        {
          ret = bcm2711_hdmi_cec_protocol_rx(&owner->protocol, pending,
                                              pending_length);
        }
      if (ret < 0)
        {
          owner->fault = true;
          owner->last_error = ret;
          return ret;
        }
    }
  ret = bcm2711_hdmi_cec_protocol_receive(&owner->protocol, message, length);
  if (ret < 0 && ret != -ENOENT && ret != -ENOSPC)
    {
      owner->fault = true;
      owner->last_error = ret;
    }
  return ret;
}

int raspi4b_hdmi_cec_protocol_timeout(
  struct raspi4b_hdmi_cec_protocol_s *owner)
{
  int ret;

  if (!owner_valid(owner))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  ret = bcm2711_hdmi_cec_protocol_timeout(&owner->protocol);
  if (ret < 0)
    {
      if (owner->protocol.fault)
        {
          owner->fault = true;
        }
      owner->last_error = ret;
    }
  return ret;
}

int raspi4b_hdmi_cec_protocol_stop(
  struct raspi4b_hdmi_cec_protocol_s *owner)
{
  int ret;

  if (!owner_valid(owner))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (owner->fault || owner->protocol.fault || owner->irq->fault)
    {
      return -EUCLEAN;
    }
  if (!owner->started)
    {
      return -EINVAL;
    }
  ret = bcm2711_hdmi_cec_protocol_stop(&owner->protocol);
  if (ret < 0)
    {
      return ret;
    }
  if (owner->irq->irq.pending != 0u || owner->irq->irq.received_valid)
    {
      return -EBUSY;
    }
  ret = raspi4b_hdmi_cec_irq_stop(owner->irq);
  if (ret < 0)
    {
      owner->fault = true;
      owner->last_error = ret;
      return ret;
    }
  owner->started = false;
  owner->last_error = 0;
  return 0;
}

int raspi4b_hdmi_cec_protocol_recover_close(
  struct raspi4b_hdmi_cec_protocol_s *owner)
{
  int ret;

  if (!owner_valid(owner))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!owner->fault && !owner->protocol.fault && !owner->irq->fault)
    {
      return owner->started ? -EBUSY : 0;
    }
  ret = bcm2711_hdmi_cec_protocol_recover_close(&owner->protocol);
  if (ret < 0)
    {
      return ret;
    }
  if (owner->irq->fault || owner->irq->started)
    {
      ret = owner->irq->fault ?
            raspi4b_hdmi_cec_irq_recover_close(owner->irq) :
            raspi4b_hdmi_cec_irq_stop(owner->irq);
    }
  else
    {
      ret = 0;
    }
  if (ret < 0)
    {
      owner->last_error = ret;
      return ret;
    }
  owner->started = false;
  owner->fault = false;
  owner->last_error = 0;
  return 0;
}

int raspi4b_hdmi_cec_protocol_close(
  struct raspi4b_hdmi_cec_protocol_s *owner)
{
  int ret;

  if (!owner_valid(owner))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (owner->fault || owner->started || owner->protocol.fault ||
      owner->irq->fault)
    {
      return -EUCLEAN;
    }
  ret = bcm2711_hdmi_cec_protocol_uninitialize(&owner->protocol);
  if (ret < 0)
    {
      return ret;
    }
  memset(owner, 0, sizeof(*owner));
  return 0;
}
