/****************************************************************************
 * drivers/media/bcm2711_rpivid_irq.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * ICTRL bit layout and clear semantics cross-checked against Linux rpi-6.6.y
 * drivers/staging/media/rpivid/rpivid_hw.h and rpivid_hw.c (GPL-2.0). This is
 * an independent Apache-2.0 bounded interrupt ownership implementation.
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_irq.h"

#define RPIVID_ARG_IC_ICTRL UINT32_C(0x00000000)

#define RPIVID_ICTRL_ACTIVE1_INT  (UINT32_C(1) << 0)
#define RPIVID_ICTRL_ACTIVE1_EN   (UINT32_C(1) << 2)
#define RPIVID_ICTRL_ACTIVE2_INT  (UINT32_C(1) << 4)
#define RPIVID_ICTRL_ACTIVE2_EN   (UINT32_C(1) << 6)
#define RPIVID_ICTRL_H264_INT     (UINT32_C(1) << 25)
#define RPIVID_ICTRL_VP9_INT      (UINT32_C(1) << 29)

#define RPIVID_ICTRL_ACTIVE_EN \
  (RPIVID_ICTRL_ACTIVE1_EN | RPIVID_ICTRL_ACTIVE2_EN)
#define RPIVID_ICTRL_OWNED_INT \
  (RPIVID_ICTRL_ACTIVE1_INT | RPIVID_ICTRL_ACTIVE2_INT | \
   RPIVID_ICTRL_H264_INT | RPIVID_ICTRL_VP9_INT)
#define RPIVID_ICTRL_RESERVED_ZERO UINT32_C(0x000ff800)

static bool rpivid_irq_valid(const struct bcm2711_rpivid_irq_s *session)
{
  return session != NULL && session->identity == session &&
         session->ready && session->ops != NULL;
}

static int rpivid_irq_read(const struct bcm2711_rpivid_irq_s *session,
                           uint32_t *value)
{
  return session->ops->read32(session->context,
                              session->intc_base + RPIVID_ARG_IC_ICTRL,
                              value);
}

static int rpivid_irq_write(const struct bcm2711_rpivid_irq_s *session,
                            uint32_t value)
{
  return session->ops->write32(session->context,
                               session->intc_base + RPIVID_ARG_IC_ICTRL,
                               value & ~RPIVID_ICTRL_RESERVED_ZERO);
}

static int rpivid_irq_fault(struct bcm2711_rpivid_irq_s *session, int error)
{
  uint32_t current;

  session->fault = true;
  session->last_error = error;
  session->errors++;
  if (session->attached)
    {
      (void)session->ops->disable(session->context, session->irq);
      if (rpivid_irq_read(session, &current) == 0)
        {
          (void)rpivid_irq_write(session,
                                (current & ~RPIVID_ICTRL_ACTIVE_EN) |
                                RPIVID_ICTRL_OWNED_INT);
        }
    }
  return error;
}

static int rpivid_irq_quiesce(struct bcm2711_rpivid_irq_s *session)
{
  uint32_t value;
  int ret;

  ret = rpivid_irq_read(session, &value);
  if (ret == 0)
    {
      ret = rpivid_irq_write(session,
                            (value & ~RPIVID_ICTRL_ACTIVE_EN) |
                            RPIVID_ICTRL_OWNED_INT);
    }
  if (ret == 0)
    {
      ret = rpivid_irq_read(session, &value);
    }
  if (ret < 0)
    {
      return ret;
    }
  if ((value & (RPIVID_ICTRL_ACTIVE_EN | RPIVID_ICTRL_OWNED_INT)) != 0)
    {
      return -EUCLEAN;
    }
  return 0;
}

static int rpivid_irq_enable_active(struct bcm2711_rpivid_irq_s *session)
{
  uint32_t value;
  int ret;

  ret = rpivid_irq_read(session, &value);
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_irq_write(session,
                        (value & ~RPIVID_ICTRL_OWNED_INT) |
                        RPIVID_ICTRL_ACTIVE_EN);
  if (ret == 0)
    {
      ret = rpivid_irq_read(session, &value);
    }
  if (ret < 0)
    {
      return ret;
    }
  if ((value & RPIVID_ICTRL_ACTIVE_EN) != RPIVID_ICTRL_ACTIVE_EN ||
      (value & RPIVID_ICTRL_OWNED_INT) != 0)
    {
      return -EUCLEAN;
    }
  return 0;
}

static int rpivid_irq_handler(int irq, void *context, void *argument)
{
  struct bcm2711_rpivid_irq_s *session = argument;
  uint32_t value;
  uint32_t observed;
  uint32_t verify;
  int ret;

  (void)context;
  if (!rpivid_irq_valid(session) || !session->attached || session->fault)
    {
      if (rpivid_irq_valid(session))
        {
          session->errors++;
        }
      return session != NULL && session->fault ? -EUCLEAN : -EINVAL;
    }
  if ((unsigned int)irq != session->irq || !session->active)
    {
      return rpivid_irq_fault(session, -EINVAL);
    }
  session->dispatches++;
  ret = rpivid_irq_read(session, &value);
  if (ret < 0)
    {
      return rpivid_irq_fault(session, ret);
    }
  observed = value & RPIVID_ICTRL_OWNED_INT;
  if (observed == 0)
    {
      return rpivid_irq_fault(session, -ENOENT);
    }
  ret = rpivid_irq_write(session, value & ~RPIVID_ICTRL_RESERVED_ZERO);
  if (ret == 0)
    {
      ret = rpivid_irq_read(session, &verify);
    }
  if (ret < 0)
    {
      return rpivid_irq_fault(session, ret);
    }
  if ((verify & RPIVID_ICTRL_OWNED_INT) != 0)
    {
      return rpivid_irq_fault(session, -EUCLEAN);
    }

  session->observed_mask |= observed;
  if ((observed & RPIVID_ICTRL_ACTIVE1_INT) != 0)
    {
      session->active1_dispatches++;
    }
  if ((observed & RPIVID_ICTRL_ACTIVE2_INT) != 0)
    {
      session->active2_dispatches++;
    }
  if ((observed & ~(RPIVID_ICTRL_ACTIVE1_INT |
                    RPIVID_ICTRL_ACTIVE2_INT)) != 0)
    {
      session->other_dispatches++;
    }
  return 0;
}

int bcm2711_rpivid_irq_initialize(struct bcm2711_rpivid_irq_s *session,
                                  const struct bcm2711_rpivid_irq_ops_s *ops,
                                  void *context, uintptr_t intc_base,
                                  unsigned int irq)
{
  struct bcm2711_rpivid_irq_s local;
  int ret;

  if (session == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || ops->attach == NULL || ops->detach == NULL ||
      ops->enable == NULL || ops->disable == NULL || intc_base == 0 ||
      (intc_base & 3u) != 0 || irq != BCM2711_RPIVID_IRQ)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.ops = ops;
  local.context = context;
  local.intc_base = intc_base;
  local.irq = irq;
  ret = rpivid_irq_read(&local, &local.original_ictrl);
  if (ret < 0)
    {
      return ret;
    }
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_rpivid_irq_start(struct bcm2711_rpivid_irq_s *session)
{
  int ret;

  if (!rpivid_irq_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->active || session->attached)
    {
      return -EBUSY;
    }

  ret = session->ops->attach(session->context, session->irq,
                             rpivid_irq_handler, session);
  if (ret < 0)
    {
      return ret;
    }
  session->attached = true;
  ret = rpivid_irq_quiesce(session);
  if (ret == 0)
    {
      ret = rpivid_irq_enable_active(session);
    }
  if (ret == 0)
    {
      ret = session->ops->enable(session->context, session->irq);
    }
  if (ret < 0)
    {
      return rpivid_irq_fault(session, ret);
    }
  session->active = true;
  return 0;
}

static int rpivid_irq_stop_common(struct bcm2711_rpivid_irq_s *session)
{
  int ret;

  if (!session->attached)
    {
      return 0;
    }
  ret = session->ops->disable(session->context, session->irq);
  if (ret == 0)
    {
      ret = rpivid_irq_quiesce(session);
    }
  if (ret == 0)
    {
      ret = session->ops->detach(session->context, session->irq,
                                 rpivid_irq_handler, session);
    }
  if (ret < 0)
    {
      return rpivid_irq_fault(session, ret);
    }
  session->attached = false;
  session->active = false;
  return 0;
}

int bcm2711_rpivid_irq_restore(struct bcm2711_rpivid_irq_s *session)
{
  if (!rpivid_irq_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  return rpivid_irq_stop_common(session);
}

int bcm2711_rpivid_irq_close(struct bcm2711_rpivid_irq_s *session)
{
  int ret;

  if (!rpivid_irq_valid(session))
    {
      return -ENODEV;
    }
  ret = bcm2711_rpivid_irq_restore(session);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_rpivid_irq_recover_close(struct bcm2711_rpivid_irq_s *session)
{
  int ret;

  if (!rpivid_irq_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->attached)
    {
      ret = session->ops->disable(session->context, session->irq);
      if (ret == 0)
        {
          ret = rpivid_irq_quiesce(session);
        }
      if (ret == 0)
        {
          ret = session->ops->detach(session->context, session->irq,
                                     rpivid_irq_handler, session);
        }
      if (ret < 0)
        {
          return rpivid_irq_fault(session, ret);
        }
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
