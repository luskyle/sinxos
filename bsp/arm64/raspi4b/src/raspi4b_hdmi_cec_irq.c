/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_cec_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_cec_irq.h"

#define CEC_CNTRL_1 0x010u

static bool owner_valid(const struct raspi4b_hdmi_cec_irq_s *owner)
{
  return owner != NULL && owner->identity == owner && owner->ready &&
         owner->hdmi != NULL && owner->l2 != NULL &&
         owner->irq.identity == &owner->irq && owner->irq.ready;
}

static int cec_irq_read_control(void *context, uint32_t *value)
{
  struct raspi4b_hdmi_cec_irq_s *owner = context;
  struct bcm2711_hdmi_cec_ops_s *ops = &owner->hdmi->cec.ops;
  uint32_t actual;
  int ret;

  if (!owner->hdmi->cec.enabled || !owner->hdmi->clock_acquired ||
      ops->read == NULL || ops->barrier == NULL)
    {
      return -EBUSY;
    }
  ret = ops->read(ops->context, CEC_CNTRL_1, &actual);
  ops->barrier(ops->context);
  if (ret > 0 || (ret == 0 && actual == UINT32_MAX))
    {
      return -EIO;
    }
  *value = actual;
  return ret;
}

static int cec_irq_write_control(void *context, uint32_t value)
{
  struct raspi4b_hdmi_cec_irq_s *owner = context;
  struct bcm2711_hdmi_cec_ops_s *ops = &owner->hdmi->cec.ops;
  int ret;

  if (!owner->hdmi->cec.enabled || !owner->hdmi->clock_acquired ||
      ops->write == NULL || ops->barrier == NULL)
    {
      return -EBUSY;
    }
  ret = ops->write(ops->context, CEC_CNTRL_1, value);
  ops->barrier(ops->context);
  return ret > 0 ? -EIO : ret;
}

static int cec_irq_read_rx(void *context, unsigned int word,
                           uint32_t *value)
{
  struct raspi4b_hdmi_cec_irq_s *owner = context;
  struct bcm2711_hdmi_cec_ops_s *ops = &owner->hdmi->cec.ops;
  uint32_t actual;
  int ret;

  if (!owner->hdmi->cec.enabled || !owner->hdmi->clock_acquired ||
      word >= 4u ||
      ops->read == NULL || ops->barrier == NULL)
    {
      return word >= 4u ? -EINVAL : -EBUSY;
    }
  ret = ops->read(ops->context, 0x038u + word * 4u, &actual);
  ops->barrier(ops->context);
  if (ret > 0 || (ret == 0 && actual == UINT32_MAX))
    {
      return -EIO;
    }
  *value = actual;
  return ret;
}

static void cec_irq_barrier(void *context)
{
  struct raspi4b_hdmi_cec_irq_s *owner = context;

  if (owner->hdmi->cec.ops.barrier != NULL)
    {
      owner->hdmi->cec.ops.barrier(owner->hdmi->cec.ops.context);
    }
}

static int cec_l2_dispatch(void *context, uint32_t pending)
{
  struct raspi4b_hdmi_cec_irq_s *owner = context;
  uint32_t tx;
  uint32_t rx;
  uint32_t events = 0u;

  if (owner->l2->port == 0u)
    {
      tx = UINT32_C(0x01);
      rx = UINT32_C(0x02);
    }
  else
    {
      tx = UINT32_C(0x100);
      rx = UINT32_C(0x80);
    }
  if ((pending & tx) != 0u)
    {
      events |= BCM2711_HDMI_CEC_EVENT_TX;
    }
  if ((pending & rx) != 0u)
    {
      events |= BCM2711_HDMI_CEC_EVENT_RX;
    }
  return events == 0u ? -EINVAL : bcm2711_hdmi_cec_irq(&owner->irq, events);
}

int raspi4b_hdmi_cec_irq_initialize(
  struct raspi4b_hdmi_cec_irq_s *owner,
  struct raspi4b_hdmi_s *hdmi, struct raspi4b_hdmi_l2_s *l2)
{
  struct bcm2711_hdmi_cec_irq_ops_s ops =
  {
    cec_irq_read_control, cec_irq_write_control, cec_irq_read_rx,
    cec_irq_barrier, owner
  };
  int ret;

  if (owner == NULL || hdmi == NULL || l2 == NULL || owner->identity != NULL)
    {
      return -EINVAL;
    }
  memset(owner, 0, sizeof(*owner));
  owner->hdmi = hdmi;
  owner->l2 = l2;
  ret = bcm2711_hdmi_cec_irq_initialize(&owner->irq, &ops);
  if (ret < 0)
    {
      memset(owner, 0, sizeof(*owner));
      return ret;
    }
  owner->identity = owner;
  owner->ready = true;
  return 0;
}

int raspi4b_hdmi_cec_irq_start(struct raspi4b_hdmi_cec_irq_s *owner)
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
  if (owner->fault || owner->started || owner->parent_held ||
      !owner->hdmi->cec.enabled || !owner->hdmi->clock_acquired)
    {
      return owner->fault ? -EUCLEAN : -EBUSY;
    }
  ret = raspi4b_hdmi_l2_controller_parent_acquire(owner->l2->controller);
  if (ret < 0)
    {
      owner->fault = owner->l2->controller->controller.fault;
      owner->last_error = ret;
      return ret;
    }
  owner->parent_held = true;
  ret = raspi4b_hdmi_l2_controller_parent_disarm(owner->l2->controller);
  if (ret == 0)
    {
      ret = raspi4b_hdmi_l2_client_start(
        owner->l2, RASPI4B_HDMI_L2_CLIENT_CEC, cec_l2_dispatch, owner);
    }
  if (ret < 0)
    {
      int release = raspi4b_hdmi_l2_controller_parent_release(
        owner->l2->controller);

      if (release == 0)
        {
          owner->parent_held = false;
        }
      owner->fault = true;
      owner->last_error = ret;
      return ret;
    }
  owner->started = true;
  ret = raspi4b_hdmi_l2_controller_parent_arm(owner->l2->controller);
  if (ret < 0)
    {
      owner->fault = true;
      owner->last_error = ret;
      return ret;
    }
  owner->last_error = 0;
  return 0;
}

int raspi4b_hdmi_cec_irq_service(struct raspi4b_hdmi_cec_irq_s *owner,
                                 uint32_t *events)
{
  int ret;

  if (!owner_valid(owner) || events == NULL)
    {
      return !owner_valid(owner) ? -ENODEV : -EINVAL;
    }
  if (!owner->started)
    {
      return -EBUSY;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!owner->hdmi->clock_acquired)
    {
      return -EBUSY;
    }
  ret = bcm2711_hdmi_cec_irq_service(&owner->irq, events);
  if (ret < 0)
    {
      owner->fault = true;
      owner->last_error = ret;
    }
  return ret;
}

int raspi4b_hdmi_cec_irq_receive(
  struct raspi4b_hdmi_cec_irq_s *owner, uint8_t *message, size_t *length)
{
  int ret;

  if (!owner_valid(owner) || message == NULL || length == NULL)
    {
      return !owner_valid(owner) ? -ENODEV : -EINVAL;
    }
  ret = bcm2711_hdmi_cec_irq_receive(&owner->irq, message, length);
  if (ret < 0 && ret != -ENOENT)
    {
      owner->fault = true;
      owner->last_error = ret;
    }
  return ret;
}

int raspi4b_hdmi_cec_irq_stop(struct raspi4b_hdmi_cec_irq_s *owner)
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
  if (owner->fault)
    {
      return -EUCLEAN;
    }
  if (!owner->started || !owner->parent_held)
    {
      return -EINVAL;
    }
  ret = raspi4b_hdmi_l2_controller_parent_disarm(owner->l2->controller);
  if (ret < 0)
    {
      owner->fault = true;
      owner->last_error = ret;
      return ret;
    }
  ret = raspi4b_hdmi_l2_client_stop(owner->l2,
                                    RASPI4B_HDMI_L2_CLIENT_CEC);
  if (ret < 0)
    {
      int arm = raspi4b_hdmi_l2_controller_parent_arm(owner->l2->controller);

      owner->fault = true;
      owner->last_error = ret;
      return arm < 0 ? arm : ret;
    }
  owner->started = false;
  ret = raspi4b_hdmi_l2_controller_parent_release(owner->l2->controller);
  if (ret < 0)
    {
      owner->fault = true;
      owner->last_error = ret;
      return ret;
    }
  owner->parent_held = false;
  owner->last_error = 0;
  return 0;
}

int raspi4b_hdmi_cec_irq_recover_close(
  struct raspi4b_hdmi_cec_irq_s *owner)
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
  if (!owner->fault)
    {
      return owner->started || owner->parent_held ? -EBUSY : 0;
    }
  if (owner->l2->controller != NULL &&
      owner->l2->controller->controller.fault)
    {
      ret = raspi4b_hdmi_l2_controller_parent_recover_close(
        owner->l2->controller);
      if (ret < 0)
        {
          owner->last_error = ret;
          return ret;
        }
      owner->started = false;
      owner->parent_held = false;
      owner->fault = false;
      owner->last_error = 0;
      return 0;
    }
  ret = bcm2711_hdmi_cec_irq_recover_close(&owner->irq);
  if (ret < 0)
    {
      return ret;
    }
  if (owner->parent_held)
    {
      ret = raspi4b_hdmi_l2_controller_parent_disarm(owner->l2->controller);
      if (ret < 0)
        {
          owner->last_error = ret;
          return ret;
        }
      if (owner->started)
        {
          ret = raspi4b_hdmi_l2_client_stop(owner->l2,
                                            RASPI4B_HDMI_L2_CLIENT_CEC);
          if (ret < 0)
            {
              owner->last_error = ret;
              return ret;
            }
          owner->started = false;
        }
      ret = raspi4b_hdmi_l2_controller_parent_release(owner->l2->controller);
      if (ret < 0)
        {
          owner->last_error = ret;
          return ret;
        }
      owner->parent_held = false;
    }
  else if (owner->started)
    {
      ret = raspi4b_hdmi_l2_client_stop(owner->l2,
                                        RASPI4B_HDMI_L2_CLIENT_CEC);
      if (ret < 0)
        {
          owner->last_error = ret;
          return ret;
        }
      owner->started = false;
    }
  owner->fault = false;
  owner->last_error = 0;
  return 0;
}

int raspi4b_hdmi_cec_irq_close(struct raspi4b_hdmi_cec_irq_s *owner)
{
  if (!owner_valid(owner))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (owner->fault || owner->started || owner->parent_held ||
      owner->irq.pending != 0u || owner->irq.received_valid)
    {
      return owner->fault ? -EUCLEAN : -EBUSY;
    }
  memset(owner, 0, sizeof(*owner));
  return 0;
}
