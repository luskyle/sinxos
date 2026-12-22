/****************************************************************************
 * drivers/media/bcm2835_unicam_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2835_unicam_irq.h"

#define UNICAM_IRQ_ICTL_OFFSET 0x100u
#define UNICAM_IRQ_ISTA_OFFSET 0x104u
#define UNICAM_IRQ_LC_MASK     UINT32_C(0x1fff0000)
#define UNICAM_IRQ_MANAGED     (BCM2835_UNICAM_IRQ_EVENTS | UNICAM_IRQ_LC_MASK)

static bool unicam_irq_valid(const struct bcm2835_unicam_irq_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->mmio != NULL && session->mmio->read32 != NULL &&
         session->mmio->write32 != NULL && session->mmio->barrier != NULL &&
         session->gic != NULL && session->gic->attach != NULL &&
         session->gic->detach != NULL && session->gic->enable != NULL &&
         session->gic->disable != NULL;
}

static int unicam_irq_read(struct bcm2835_unicam_irq_s *session,
                           uint32_t offset, uint32_t *value)
{
  int ret = session->mmio->read32(session->mmio_context, session->base,
                                  offset, value);
  return ret > 0 ? -EIO : ret;
}

static int unicam_irq_write(struct bcm2835_unicam_irq_s *session,
                            uint32_t offset, uint32_t value)
{
  int ret = session->mmio->write32(session->mmio_context, session->base,
                                   offset, value);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      session->mmio->barrier(session->mmio_context);
    }
  return ret;
}

static int unicam_irq_fault(struct bcm2835_unicam_irq_s *session, int ret)
{
  uint32_t current;

  session->fault = true;
  session->last_error = ret;
  session->errors++;
  if (session->attached)
    {
      (void)session->gic->disable(session->gic_context, session->irq);
      if (unicam_irq_read(session, UNICAM_IRQ_ICTL_OFFSET, &current) == 0)
        {
          (void)unicam_irq_write(session, UNICAM_IRQ_ICTL_OFFSET,
                                current & ~BCM2835_UNICAM_IRQ_EVENTS);
        }
    }
  return ret;
}

static int unicam_irq_mask(struct bcm2835_unicam_irq_s *session,
                           uint32_t keep, uint32_t *current_out)
{
  uint32_t current;
  uint32_t verify;
  int ret;

  ret = unicam_irq_read(session, UNICAM_IRQ_ICTL_OFFSET, &current);
  if (ret < 0)
    {
      return ret;
    }
  if (current_out != NULL)
    {
      *current_out = current;
    }
  ret = unicam_irq_write(session, UNICAM_IRQ_ICTL_OFFSET,
                        (current & ~BCM2835_UNICAM_IRQ_EVENTS) |
                        (keep & BCM2835_UNICAM_IRQ_EVENTS));
  if (ret == 0)
    {
      ret = unicam_irq_read(session, UNICAM_IRQ_ICTL_OFFSET, &verify);
    }
  if (ret < 0)
    {
      return ret;
    }
  if ((verify & BCM2835_UNICAM_IRQ_EVENTS) !=
      (keep & BCM2835_UNICAM_IRQ_EVENTS))
    {
      return -EUCLEAN;
    }
  return 0;
}

static int unicam_irq_clear(struct bcm2835_unicam_irq_s *session,
                            uint32_t mask)
{
  uint32_t status;
  uint32_t observed;
  uint32_t verify;
  int ret;

  mask &= BCM2835_UNICAM_IRQ_EVENTS;
  ret = unicam_irq_read(session, UNICAM_IRQ_ISTA_OFFSET, &status);
  if (ret < 0)
    {
      return ret;
    }
  observed = status & mask;
  if (observed == 0)
    {
      return 0;
    }
  ret = unicam_irq_write(session, UNICAM_IRQ_ISTA_OFFSET, observed);
  if (ret == 0)
    {
      ret = unicam_irq_read(session, UNICAM_IRQ_ISTA_OFFSET, &verify);
    }
  if (ret < 0)
    {
      return ret;
    }
  return (verify & observed) != 0 ? -EUCLEAN : 0;
}

static int unicam_irq_handler(int irq, void *context, void *argument)
{
  struct bcm2835_unicam_irq_s *session = argument;
  uint32_t status;
  uint32_t observed;
  uint32_t verify;
  int ret;

  (void)context;
  if (!unicam_irq_valid(session) || !session->attached || session->fault)
    {
      return unicam_irq_valid(session) && session->fault ? -EUCLEAN : -EINVAL;
    }
  if ((unsigned int)irq != session->irq || !session->active)
    {
      return unicam_irq_fault(session, -EINVAL);
    }

  session->dispatches++;
  ret = unicam_irq_read(session, UNICAM_IRQ_ISTA_OFFSET, &status);
  if (ret < 0)
    {
      return unicam_irq_fault(session, ret);
    }
  observed = status & session->event_mask;
  if (observed == 0)
    {
      return unicam_irq_fault(session, -ENOENT);
    }
  ret = unicam_irq_write(session, UNICAM_IRQ_ISTA_OFFSET, observed);
  if (ret == 0)
    {
      ret = unicam_irq_read(session, UNICAM_IRQ_ISTA_OFFSET, &verify);
    }
  if (ret < 0)
    {
      return unicam_irq_fault(session, ret);
    }
  if ((verify & observed) != 0)
    {
      return unicam_irq_fault(session, -EUCLEAN);
    }

  session->pending_events |= observed;
  session->observed_events |= observed;
  if (session->notify != NULL)
    {
      session->notify(session->notify_context, observed);
    }
  return 0;
}

void bcm2835_unicam_irq_set_notify(
  struct bcm2835_unicam_irq_s *session,
  void (*notify)(void *context, uint32_t events), void *context)
{
  irqstate_t flags;

  if (!unicam_irq_valid(session))
    {
      return;
    }
  flags = enter_critical_section();
  session->notify = notify;
  session->notify_context = notify == NULL ? NULL : context;
  leave_critical_section(flags);
}

int bcm2835_unicam_irq_initialize(
  struct bcm2835_unicam_irq_s *session,
  const struct bcm2835_unicam_ops_s *mmio, void *mmio_context,
  uintptr_t base, unsigned int irq,
  const struct bcm2835_unicam_irq_gic_ops_s *gic, void *gic_context,
  uint32_t event_mask)
{
  struct bcm2835_unicam_irq_s local;

  if (session == NULL || mmio == NULL || mmio->read32 == NULL ||
      mmio->write32 == NULL || mmio->barrier == NULL || base == 0 ||
      (base & 3u) != 0 || irq == 0 || irq >= 1020u || gic == NULL ||
      gic->attach == NULL || gic->detach == NULL || gic->enable == NULL ||
      gic->disable == NULL || event_mask == 0 ||
      (event_mask & ~BCM2835_UNICAM_IRQ_EVENTS) != 0)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.mmio = mmio;
  local.mmio_context = mmio_context;
  local.gic = gic;
  local.gic_context = gic_context;
  local.base = base;
  local.irq = irq;
  local.configured_events = event_mask;
  local.event_mask = event_mask;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2835_unicam_irq_start(struct bcm2835_unicam_irq_s *session)
{
  uint32_t saved;
  uint32_t verify;
  uint32_t clear_mask;
  int ret;

  if (!unicam_irq_valid(session))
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
  if (session->attached || session->active)
    {
      return -EBUSY;
    }

  ret = session->gic->attach(session->gic_context, session->irq,
                             unicam_irq_handler, session);
  if (ret < 0)
    {
      return ret;
    }
  session->attached = true;
  ret = unicam_irq_read(session, UNICAM_IRQ_ICTL_OFFSET, &saved);
  if (ret == 0)
    {
      session->saved_ictl = saved;
      ret = unicam_irq_mask(session, 0, NULL);
    }
  clear_mask = (session->saved_ictl & BCM2835_UNICAM_IRQ_EVENTS) |
               session->event_mask;
  if (ret == 0)
    {
      ret = unicam_irq_clear(session, clear_mask);
    }
  if (ret == 0)
    {
      ret = unicam_irq_mask(session, session->event_mask, NULL);
    }
  if (ret == 0)
    {
      ret = unicam_irq_read(session, UNICAM_IRQ_ICTL_OFFSET, &verify);
    }
  if (ret == 0 &&
      (verify & (BCM2835_UNICAM_IRQ_EVENTS | UNICAM_IRQ_LC_MASK)) !=
      ((session->saved_ictl & UNICAM_IRQ_LC_MASK) | session->event_mask))
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = session->gic->enable(session->gic_context, session->irq);
    }
  if (ret < 0)
    {
      return unicam_irq_fault(session, ret);
    }
  session->active = true;
  return 0;
}

int bcm2835_unicam_irq_arm(struct bcm2835_unicam_irq_s *session,
                           uint32_t event_mask)
{
  int ret;

  if (!unicam_irq_valid(session) || event_mask == 0 ||
      (event_mask & ~BCM2835_UNICAM_IRQ_EVENTS) != 0)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->active || !session->attached)
    {
      return -ENODATA;
    }

  ret = session->gic->disable(session->gic_context, session->irq);
  if (ret == 0)
    {
      ret = unicam_irq_mask(session, event_mask, NULL);
    }
  if (ret == 0)
    {
      ret = unicam_irq_clear(session, event_mask);
    }
  if (ret < 0)
    {
      return unicam_irq_fault(session, ret);
    }
  session->event_mask = event_mask;
  ret = session->gic->enable(session->gic_context, session->irq);
  if (ret < 0)
    {
      return unicam_irq_fault(session, ret);
    }
  return 0;
}

int bcm2835_unicam_irq_stop(struct bcm2835_unicam_irq_s *session)
{
  uint32_t clear_mask;
  uint32_t verify;
  int ret;

  if (!unicam_irq_valid(session))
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
  if (!session->attached)
    {
      return 0;
    }

  ret = session->gic->disable(session->gic_context, session->irq);
  if (ret == 0)
    {
      ret = unicam_irq_mask(session, 0, NULL);
    }
  clear_mask = (session->saved_ictl & BCM2835_UNICAM_IRQ_EVENTS) |
               session->event_mask;
  if (ret == 0)
    {
      ret = unicam_irq_clear(session, clear_mask);
    }
  if (ret == 0)
    {
      ret = unicam_irq_write(session, UNICAM_IRQ_ICTL_OFFSET,
                            session->saved_ictl);
    }
  if (ret == 0)
    {
      ret = unicam_irq_read(session, UNICAM_IRQ_ICTL_OFFSET, &verify);
    }
  if (ret == 0 &&
      (verify & UNICAM_IRQ_MANAGED) != (session->saved_ictl & UNICAM_IRQ_MANAGED))
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = session->gic->detach(session->gic_context, session->irq,
                                 unicam_irq_handler, session);
    }
  if (ret < 0)
    {
      return unicam_irq_fault(session, ret);
    }
  session->attached = false;
  session->active = false;
  session->event_mask = session->configured_events;
  return 0;
}

int bcm2835_unicam_irq_close(struct bcm2835_unicam_irq_s *session)
{
  int ret;

  if (!unicam_irq_valid(session))
    {
      return -ENODEV;
    }
  ret = bcm2835_unicam_irq_stop(session);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2835_unicam_irq_recover_close(struct bcm2835_unicam_irq_s *session)
{
  int ret;

  if (!unicam_irq_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->attached)
    {
      ret = session->gic->disable(session->gic_context, session->irq);
      if (ret == 0)
        {
          ret = unicam_irq_mask(session, 0, NULL);
        }
      if (ret == 0)
        {
          ret = unicam_irq_clear(session, BCM2835_UNICAM_IRQ_EVENTS);
        }
      if (ret == 0)
        {
          ret = session->gic->detach(session->gic_context, session->irq,
                                     unicam_irq_handler, session);
        }
      if (ret < 0)
        {
          return unicam_irq_fault(session, ret);
        }
      session->attached = false;
      session->active = false;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

uint32_t bcm2835_unicam_irq_take(struct bcm2835_unicam_irq_s *session,
                                 uint32_t mask)
{
  irqstate_t flags;
  uint32_t events;

  if (!unicam_irq_valid(session))
    {
      return 0;
    }
  flags = enter_critical_section();
  events = session->pending_events & mask;
  session->pending_events &= ~mask;
  leave_critical_section(flags);
  return events;
}

uint32_t bcm2835_unicam_irq_peek(const struct bcm2835_unicam_irq_s *session,
                                 uint32_t mask)
{
  if (!unicam_irq_valid(session))
    {
      return 0;
    }
  return session->pending_events & mask;
}
