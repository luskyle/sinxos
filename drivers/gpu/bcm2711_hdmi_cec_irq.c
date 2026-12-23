/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_cec_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_cec_irq.h"

#define CEC_CNTRL_1 0x010u
#define CEC_TX_EOM (UINT32_C(1) << 31)
#define CEC_TX_STATUS_GOOD (UINT32_C(1) << 30)
#define CEC_RX_EOM (UINT32_C(1) << 29)
#define CEC_RX_STATUS_GOOD (UINT32_C(1) << 28)
#define CEC_REC_WRD_CNT_SHIFT 24u
#define CEC_REC_WRD_CNT_MASK UINT32_C(0x0f000000)
#define CEC_CLEAR_RECEIVE_OFF (UINT32_C(1) << 21)
#define CEC_START_XMIT_BEGIN (UINT32_C(1) << 20)
#define CEC_STATUS_MASK \
  (CEC_TX_EOM | CEC_TX_STATUS_GOOD | CEC_RX_EOM | CEC_RX_STATUS_GOOD | \
   CEC_REC_WRD_CNT_MASK | CEC_CLEAR_RECEIVE_OFF)

static bool irq_valid(const struct bcm2711_hdmi_cec_irq_s *irq)
{
  return irq != NULL && irq->identity == irq && irq->ready &&
         irq->ops.read_control != NULL && irq->ops.write_control != NULL &&
         irq->ops.read_rx != NULL && irq->ops.barrier != NULL;
}

static int irq_fault(struct bcm2711_hdmi_cec_irq_s *irq, int error)
{
  irq->fault = true;
  irq->last_error = error;
  return error;
}

static int irq_read_control(struct bcm2711_hdmi_cec_irq_s *irq,
                            uint32_t *value)
{
  int ret = irq->ops.read_control(irq->ops.context, value);

  irq->ops.barrier(irq->ops.context);
  return ret > 0 || (ret == 0 && *value == UINT32_MAX) ? -EIO : ret;
}

static int irq_write_control(struct bcm2711_hdmi_cec_irq_s *irq,
                             uint32_t value)
{
  int ret = irq->ops.write_control(irq->ops.context, value);

  irq->ops.barrier(irq->ops.context);
  return ret > 0 ? -EIO : ret;
}

static int irq_write_verify(struct bcm2711_hdmi_cec_irq_s *irq,
                            uint32_t value, uint32_t mask)
{
  uint32_t actual;
  int ret = irq_write_control(irq, value);

  if (ret == 0)
    {
      ret = irq_read_control(irq, &actual);
    }
  if (ret < 0)
    {
      return ret;
    }
  return ((actual ^ value) & ~mask) == 0u ? 0 : -EUCLEAN;
}

int bcm2711_hdmi_cec_irq_initialize(
  struct bcm2711_hdmi_cec_irq_s *irq,
  const struct bcm2711_hdmi_cec_irq_ops_s *ops)
{
  if (irq == NULL || ops == NULL || ops->read_control == NULL ||
      ops->write_control == NULL || ops->read_rx == NULL ||
      ops->barrier == NULL || irq->identity != NULL)
    {
      return -EINVAL;
    }
  memset(irq, 0, sizeof(*irq));
  irq->ops = *ops;
  irq->identity = irq;
  irq->ready = true;
  return 0;
}

int bcm2711_hdmi_cec_irq(struct bcm2711_hdmi_cec_irq_s *irq,
                         uint32_t events)
{
  irqstate_t flags;

  if (!irq_valid(irq))
    {
      return -ENODEV;
    }
  if (irq->fault)
    {
      return -EUCLEAN;
    }
  if (events == 0u || (events & ~BCM2711_HDMI_CEC_EVENT_ALL) != 0u)
    {
      return -EINVAL;
    }
  flags = enter_critical_section();
  if (irq->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  irq->pending |= events;
  irq->observed |= events;
  irq->services++;
  leave_critical_section(flags);
  return 0;
}

int bcm2711_hdmi_cec_irq_peek(const struct bcm2711_hdmi_cec_irq_s *irq)
{
  irqstate_t flags;
  uint32_t pending;

  if (!irq_valid(irq))
    {
      return -ENODEV;
    }
  flags = enter_critical_section();
  pending = irq->pending;
  leave_critical_section(flags);
  return (int)pending;
}

static int irq_capture_rx(struct bcm2711_hdmi_cec_irq_s *irq,
                          uint32_t control)
{
  unsigned int bytes;
  unsigned int i;

  if ((control & CEC_RX_EOM) == 0u)
    {
      return -ENOENT;
    }
  if ((control & CEC_RX_STATUS_GOOD) == 0u)
    {
      return irq_fault(irq, -EBADMSG);
    }
  bytes = 1u + ((control & CEC_REC_WRD_CNT_MASK) >>
                CEC_REC_WRD_CNT_SHIFT);
  if (bytes > BCM2711_HDMI_CEC_MAX_MESSAGE)
    {
      return irq_fault(irq, -EBADMSG);
    }
  for (i = 0u; i < bytes; i += 4u)
    {
      uint32_t word;
      int ret = irq->ops.read_rx(irq->ops.context, i >> 2, &word);

      irq->ops.barrier(irq->ops.context);
      if (ret > 0 || (ret == 0 && word == UINT32_MAX))
        {
          return irq_fault(irq, -EIO);
        }
      if (ret < 0)
        {
          return irq_fault(irq, ret);
        }
      for (unsigned int byte = 0u; byte < 4u && i + byte < bytes; byte++)
        {
          irq->received[i + byte] = (uint8_t)(word >> (byte * 8u));
        }
    }
  irq->received_length = bytes;
  irq->received_valid = true;
  return 0;
}

int bcm2711_hdmi_cec_irq_service(struct bcm2711_hdmi_cec_irq_s *irq,
                                 uint32_t *events)
{
  uint32_t consume;
  uint32_t control;
  int ret;

  if (!irq_valid(irq) || events == NULL)
    {
      return !irq_valid(irq) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (irq->fault)
    {
      return -EUCLEAN;
    }
  {
    irqstate_t flags = enter_critical_section();
    consume = irq->pending;
    leave_critical_section(flags);
  }
  if (consume == 0u)
    {
      return -ENOENT;
    }
  ret = irq_read_control(irq, &control);
  if (ret < 0)
    {
      return irq_fault(irq, ret);
    }
  irq->tx_ready = false;
  irq->rx_ready = false;
  if ((consume & BCM2711_HDMI_CEC_EVENT_TX) != 0u)
    {
      irq->tx_ready = (control & CEC_TX_EOM) != 0u;
      irq->tx_good = (control & CEC_TX_STATUS_GOOD) != 0u;
      if (irq->tx_ready)
        {
          control &= ~CEC_START_XMIT_BEGIN;
          ret = irq_write_verify(irq, control, CEC_STATUS_MASK);
          if (ret < 0)
            {
              return irq_fault(irq, ret);
            }
        }
    }
  if ((consume & BCM2711_HDMI_CEC_EVENT_RX) != 0u)
    {
      if ((control & CEC_RX_EOM) != 0u)
        {
          irq->rx_ready = true;
          irq->rx_good = (control & CEC_RX_STATUS_GOOD) != 0u;
          if (irq->rx_good)
            {
              if (irq->received_valid)
                {
                  return -EBUSY;
                }
              ret = irq_capture_rx(irq, control);
              if (ret != 0)
                {
                  return ret;
                }
            }
        }
      else
        {
          return irq_fault(irq, -EAGAIN);
        }
      control |= CEC_CLEAR_RECEIVE_OFF;
      ret = irq_write_control(irq, control);
      if (ret == 0)
        {
          control &= ~CEC_CLEAR_RECEIVE_OFF;
          ret = irq_write_verify(irq, control, CEC_STATUS_MASK);
        }
      if (ret < 0)
        {
          return irq_fault(irq, ret);
        }
      if (irq->rx_ready && !irq->rx_good)
        {
          return irq_fault(irq, -EBADMSG);
        }
    }
  if ((consume & BCM2711_HDMI_CEC_EVENT_TX) != 0u && !irq->tx_ready)
    {
      return irq_fault(irq, -EAGAIN);
    }
  {
    irqstate_t flags = enter_critical_section();

    irq->pending &= ~consume;
    leave_critical_section(flags);
  }
  *events = consume;
  irq->last_error = 0;
  return 0;
}

int bcm2711_hdmi_cec_irq_receive(
  struct bcm2711_hdmi_cec_irq_s *irq, uint8_t *message, size_t *length)
{
  if (!irq_valid(irq) || message == NULL || length == NULL)
    {
      return !irq_valid(irq) ? -ENODEV : -EINVAL;
    }
  if (irq->fault)
    {
      return -EUCLEAN;
    }
  if (!irq->received_valid)
    {
      return -ENOENT;
    }
  if (*length < irq->received_length)
    {
      return -ENOSPC;
    }
  memcpy(message, irq->received, irq->received_length);
  *length = irq->received_length;
  irq->received_valid = false;
  irq->received_length = 0u;
  return 0;
}

int bcm2711_hdmi_cec_irq_recover_close(
  struct bcm2711_hdmi_cec_irq_s *irq)
{
  if (!irq_valid(irq))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!irq->fault)
    {
      return irq->pending != 0u ? -EBUSY : 0;
    }
  irq->pending = 0u;
  irq->observed = 0u;
  irq->tx_ready = false;
  irq->rx_ready = false;
  irq->received_valid = false;
  irq->fault = false;
  irq->last_error = 0;
  return 0;
}

int bcm2711_hdmi_cec_irq_uninitialize(
  struct bcm2711_hdmi_cec_irq_s *irq)
{
  if (!irq_valid(irq))
    {
      return -ENODEV;
    }
  if (irq->fault || irq->pending != 0u || irq->received_valid)
    {
      return irq->fault ? -EUCLEAN : -EBUSY;
    }
  memset(irq, 0, sizeof(*irq));
  return 0;
}
