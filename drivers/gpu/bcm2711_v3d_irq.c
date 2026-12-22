/****************************************************************************
 * drivers/gpu/bcm2711_v3d_irq.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register fields cross-checked against Linux rpi-6.6.y
 * drivers/gpu/drm/v3d/v3d_regs.h and v3d_irq.c (GPL-2.0+). This is an
 * independent Apache-2.0 implementation.
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_v3d_irq.h"

#define V3D_INT_STS        0x50u
#define V3D_INT_SET        0x54u
#define V3D_INT_CLR        0x58u
#define V3D_INT_MSK_SET    0x60u
#define V3D_INT_MSK_CLR    0x64u
#define V3D_IRQ_MIN_SIZE   (V3D_INT_MSK_CLR + sizeof(uint32_t))

static bool irq_valid(const struct bcm2711_v3d_irq_s *session)
{
  return session != NULL && session->identity == session &&
         session->ready && session->ops != NULL;
}

static int irq_read(const struct bcm2711_v3d_irq_s *session,
                    uintptr_t base, uint32_t offset, uint32_t *value)
{
  return session->ops->read32(session->context, base + offset, value);
}

static int irq_write(const struct bcm2711_v3d_irq_s *session,
                     uintptr_t base, uint32_t offset, uint32_t value)
{
  return session->ops->write32(session->context, base + offset, value);
}

static int irq_mask_and_clear(struct bcm2711_v3d_irq_s *session)
{
  uint32_t core;
  uint32_t hub;
  int ret;

  ret = irq_write(session, session->core_base, V3D_INT_MSK_SET,
                  UINT32_MAX);
  if (ret == 0)
    {
      ret = irq_write(session, session->hub_base, V3D_INT_MSK_SET,
                      UINT32_MAX);
    }
  if (ret == 0)
    {
      ret = irq_write(session, session->core_base, V3D_INT_CLR,
                      BCM2711_V3D_CORE_IRQ_OWNED);
    }
  if (ret == 0)
    {
      ret = irq_write(session, session->hub_base, V3D_INT_CLR,
                      BCM2711_V3D_HUB_IRQ_OWNED);
    }
  if (ret == 0)
    {
      ret = irq_read(session, session->core_base, V3D_INT_STS, &core);
    }
  if (ret == 0)
    {
      ret = irq_read(session, session->hub_base, V3D_INT_STS, &hub);
    }
  if (ret < 0)
    {
      return ret;
    }
  if ((core & BCM2711_V3D_CORE_IRQ_OWNED) != 0 ||
      (hub & BCM2711_V3D_HUB_IRQ_OWNED) != 0)
    {
      return -EUCLEAN;
    }
  return 0;
}

static int irq_unmask_owned(struct bcm2711_v3d_irq_s *session)
{
  int ret = irq_write(session, session->core_base, V3D_INT_MSK_CLR,
                      BCM2711_V3D_CORE_IRQ_OWNED);

  if (ret == 0)
    {
      ret = irq_write(session, session->hub_base, V3D_INT_MSK_CLR,
                      BCM2711_V3D_HUB_IRQ_OWNED);
    }
  return ret;
}

static int irq_fault(struct bcm2711_v3d_irq_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  session->errors++;
  if (session->attached)
    {
      (void)session->ops->disable(session->context, session->irq);
      (void)irq_mask_and_clear(session);
    }
  return error;
}

static int v3d_irq_handler(int irq, void *context, void *argument)
{
  struct bcm2711_v3d_irq_s *session = argument;
  uint32_t core;
  uint32_t hub;
  uint32_t core_owned;
  uint32_t hub_owned;
  int ret;

  (void)context;
  if (!irq_valid(session) || !session->attached || session->fault)
    {
      if (irq_valid(session))
        {
          session->errors++;
        }
      return session != NULL && session->fault ? -EUCLEAN : -EINVAL;
    }
  if ((unsigned int)irq != session->irq || !session->active)
    {
      return irq_fault(session, -EINVAL);
    }
  session->dispatches++;

  ret = irq_read(session, session->core_base, V3D_INT_STS, &core);
  if (ret == 0)
    {
      ret = irq_read(session, session->hub_base, V3D_INT_STS, &hub);
    }
  if (ret < 0)
    {
      return irq_fault(session, ret);
    }

  core_owned = core & BCM2711_V3D_CORE_IRQ_OWNED;
  hub_owned = hub & BCM2711_V3D_HUB_IRQ_OWNED;
  if ((core_owned | hub_owned) == 0)
    {
      return irq_fault(session, -ENOENT);
    }

  if (core_owned != 0)
    {
      ret = irq_write(session, session->core_base, V3D_INT_CLR,
                      core_owned);
    }
  if (ret == 0 && hub_owned != 0)
    {
      ret = irq_write(session, session->hub_base, V3D_INT_CLR,
                      hub_owned);
    }
  if (ret < 0)
    {
      return irq_fault(session, ret);
    }

  session->core_seen |= core_owned;
  session->hub_seen |= hub_owned;
  return 0;
}

int bcm2711_v3d_irq_initialize(struct bcm2711_v3d_irq_s *session,
                               const struct bcm2711_v3d_irq_ops_s *ops,
                               void *context, uintptr_t hub_base,
                               uintptr_t core_base, unsigned int irq)
{
  struct bcm2711_v3d_irq_s local;

  if (session == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || ops->attach == NULL || ops->detach == NULL ||
      ops->enable == NULL || ops->disable == NULL || hub_base == 0 ||
      core_base == 0 || (hub_base & 3u) != 0 || (core_base & 3u) != 0 ||
      hub_base == core_base || irq != BCM2711_V3D_IRQ_NUMBER ||
      hub_base > UINTPTR_MAX - (V3D_IRQ_MIN_SIZE - 1u) ||
      core_base > UINTPTR_MAX - (V3D_IRQ_MIN_SIZE - 1u))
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
  local.hub_base = hub_base;
  local.core_base = core_base;
  local.irq = irq;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_v3d_irq_start(struct bcm2711_v3d_irq_s *session)
{
  int ret;

  if (!irq_valid(session))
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
                             v3d_irq_handler, session);
  if (ret < 0)
    {
      return ret;
    }
  session->attached = true;

  ret = irq_mask_and_clear(session);
  if (ret == 0)
    {
      ret = irq_unmask_owned(session);
    }
  if (ret == 0)
    {
      ret = session->ops->enable(session->context, session->irq);
    }
  if (ret < 0)
    {
      return irq_fault(session, ret);
    }

  session->active = true;
  return 0;
}

static int irq_stop_common(struct bcm2711_v3d_irq_s *session)
{
  int ret;

  if (!session->attached)
    {
      return 0;
    }
  ret = session->ops->disable(session->context, session->irq);
  if (ret < 0)
    {
      return irq_fault(session, ret);
    }
  ret = irq_mask_and_clear(session);
  if (ret < 0)
    {
      return irq_fault(session, ret);
    }
  ret = session->ops->detach(session->context, session->irq,
                             v3d_irq_handler, session);
  if (ret < 0)
    {
      return irq_fault(session, ret);
    }

  session->attached = false;
  session->active = false;
  return 0;
}

int bcm2711_v3d_irq_restore(struct bcm2711_v3d_irq_s *session)
{
  int ret;

  if (!irq_valid(session))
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
  ret = irq_stop_common(session);
  if (ret < 0)
    {
      session->fault = true;
    }
  return ret;
}

int bcm2711_v3d_irq_close(struct bcm2711_v3d_irq_s *session)
{
  int ret;

  if (!irq_valid(session))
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
  ret = irq_stop_common(session);
  if (ret < 0)
    {
      session->fault = true;
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_v3d_irq_recover_close(struct bcm2711_v3d_irq_s *session)
{
  int ret;

  if (!irq_valid(session))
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
      if (ret < 0)
        {
          return irq_fault(session, ret);
        }
      ret = irq_mask_and_clear(session);
      if (ret < 0)
        {
          return irq_fault(session, ret);
        }
      ret = session->ops->detach(session->context, session->irq,
                                 v3d_irq_handler, session);
      if (ret < 0)
        {
          return irq_fault(session, ret);
        }
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_v3d_irq_raise(struct bcm2711_v3d_irq_s *session,
                          uint32_t core_bits, uint32_t hub_bits)
{
  int ret;

  if (!irq_valid(session))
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
  if (!session->active || (core_bits | hub_bits) == 0 ||
      (core_bits & ~BCM2711_V3D_CORE_IRQ_OWNED) != 0 ||
      (hub_bits & ~BCM2711_V3D_HUB_IRQ_OWNED) != 0)
    {
      return -EINVAL;
    }

  ret = 0;
  if (core_bits != 0)
    {
      ret = irq_write(session, session->core_base, V3D_INT_SET,
                      core_bits);
    }
  if (ret == 0 && hub_bits != 0)
    {
      ret = irq_write(session, session->hub_base, V3D_INT_SET,
                      hub_bits);
    }
  return ret < 0 ? irq_fault(session, ret) : 0;
}

uint32_t bcm2711_v3d_irq_take_core(struct bcm2711_v3d_irq_s *session,
                                   uint32_t mask)
{
  irqstate_t flags;
  uint32_t result;

  if (!irq_valid(session))
    {
      return 0;
    }
  flags = enter_critical_section();
  result = session->core_seen & mask;
  session->core_seen &= ~mask;
  leave_critical_section(flags);
  return result;
}

uint32_t bcm2711_v3d_irq_take_hub(struct bcm2711_v3d_irq_s *session,
                                  uint32_t mask)
{
  irqstate_t flags;
  uint32_t result;

  if (!irq_valid(session))
    {
      return 0;
    }
  flags = enter_critical_section();
  result = session->hub_seen & mask;
  session->hub_seen &= ~mask;
  leave_critical_section(flags);
  return result;
}

uint32_t bcm2711_v3d_irq_peek_core(const struct bcm2711_v3d_irq_s *session,
                                   uint32_t mask)
{
  irqstate_t flags;
  uint32_t result;

  if (!irq_valid(session))
    {
      return 0;
    }
  flags = enter_critical_section();
  result = session->core_seen & mask;
  leave_critical_section(flags);
  return result;
}

uint32_t bcm2711_v3d_irq_peek_hub(const struct bcm2711_v3d_irq_s *session,
                                  uint32_t mask)
{
  irqstate_t flags;
  uint32_t result;

  if (!irq_valid(session))
    {
      return 0;
    }
  flags = enter_critical_section();
  result = session->hub_seen & mask;
  leave_critical_section(flags);
  return result;
}
