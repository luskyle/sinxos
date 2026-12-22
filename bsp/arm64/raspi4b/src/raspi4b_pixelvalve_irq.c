/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pixelvalve_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"

#include "raspi4b_pixelvalve_irq.h"

static bool pv_irq_valid(const struct raspi4b_pixelvalve_irq_s *owner)
{
  return owner != NULL && owner->identity == owner && owner->ready;
}

static bool pv_irq_number(unsigned int irq)
{
  return irq == 141u || irq == 142u || irq == 133u || irq == 138u;
}

static int pv_irq_gic_attach(void *context, unsigned int irq, xcpt_t handler,
                             void *argument)
{
  (void)context;
  if (!pv_irq_number(irq) || handler == NULL)
    {
      return -EINVAL;
    }
  return irq_attach_exclusive((int)irq, handler, argument);
}

static int pv_irq_gic_detach(void *context, unsigned int irq, xcpt_t handler,
                             void *argument)
{
  (void)context;
  if (!pv_irq_number(irq) || handler == NULL)
    {
      return -EINVAL;
    }
  return irq_detach_exclusive((int)irq, handler, argument);
}

static int pv_irq_gic_enable(void *context, unsigned int irq)
{
  (void)context;
  if (!pv_irq_number(irq))
    {
      return -EINVAL;
    }
  up_enable_irq((int)irq);
  return 0;
}

static int pv_irq_gic_disable(void *context, unsigned int irq)
{
  (void)context;
  if (!pv_irq_number(irq))
    {
      return -EINVAL;
    }
  up_disable_irq((int)irq);
  return 0;
}

static const struct bcm2711_pixelvalve_irq_gic_ops_s g_pv_irq_gic_ops =
{
  pv_irq_gic_attach, pv_irq_gic_detach,
  pv_irq_gic_enable, pv_irq_gic_disable
};

int raspi4b_pixelvalve_irq_initialize(
  struct raspi4b_pixelvalve_irq_s *owner)
{
  int ret;

  if (owner == NULL)
    {
      return -EINVAL;
    }
  if (owner->identity != NULL)
    {
      return -EBUSY;
    }
  owner->ready = false;
  ret = bcm2711_pixelvalve_irq_initialize(&owner->router, &g_pv_irq_gic_ops,
                                          NULL);
  if (ret < 0)
    {
      return ret;
    }
  owner->identity = owner;
  owner->ready = true;
  return 0;
}

static bool valid_session(const struct raspi4b_pixelvalve_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->port < 5u &&
         session->controller.identity == &session->controller &&
         session->controller.ready;
}

int raspi4b_pixelvalve_irq_attach(
  struct raspi4b_pixelvalve_irq_s *owner,
  const struct raspi4b_pixelvalve_s *session,
  struct bcm2711_pixelvalve_events_s *events)
{
  if (!pv_irq_valid(owner) || !valid_session(session) || events == NULL ||
      events->pixelvalve != &session->controller)
    {
      return -EINVAL;
    }
  return bcm2711_pixelvalve_irq_attach(&owner->router, session->port,
                                       events);
}

int raspi4b_pixelvalve_irq_cover_quiet(
  struct raspi4b_pixelvalve_irq_s *owner, unsigned int port)
{
  if (!pv_irq_valid(owner) || port >= BCM2711_PIXELVALVE_IRQ_PORTS)
    {
      return -EINVAL;
    }
  return bcm2711_pixelvalve_irq_cover_quiet(&owner->router, port);
}

int raspi4b_pixelvalve_irq_enable(struct raspi4b_pixelvalve_irq_s *owner)
{
  return pv_irq_valid(owner) ?
         bcm2711_pixelvalve_irq_enable(&owner->router) : -ENODEV;
}

int raspi4b_pixelvalve_irq_disable(struct raspi4b_pixelvalve_irq_s *owner)
{
  return pv_irq_valid(owner) ?
         bcm2711_pixelvalve_irq_disable(&owner->router) : -ENODEV;
}

int raspi4b_pixelvalve_irq_detach(
  struct raspi4b_pixelvalve_irq_s *owner,
  const struct raspi4b_pixelvalve_s *session)
{
  if (!pv_irq_valid(owner) || !valid_session(session))
    {
      return -EINVAL;
    }
  return bcm2711_pixelvalve_irq_detach(&owner->router, session->port);
}

int raspi4b_pixelvalve_irq_close(struct raspi4b_pixelvalve_irq_s *owner)
{
  int ret;

  if (!pv_irq_valid(owner))
    {
      return -ENODEV;
    }
  ret = bcm2711_pixelvalve_irq_close(&owner->router);
  if (ret < 0)
    {
      return ret;
    }
  owner->identity = NULL;
  owner->ready = false;
  return 0;
}

int raspi4b_pixelvalve_irq_recover_close(
  struct raspi4b_pixelvalve_irq_s *owner)
{
  return pv_irq_valid(owner) ?
         bcm2711_pixelvalve_irq_recover_close(&owner->router) : -ENODEV;
}

uint32_t raspi4b_pixelvalve_irq_take(
  struct raspi4b_pixelvalve_irq_s *owner, unsigned int port, uint32_t mask)
{
  return pv_irq_valid(owner) ?
         bcm2711_pixelvalve_irq_take(&owner->router, port, mask) : 0u;
}
