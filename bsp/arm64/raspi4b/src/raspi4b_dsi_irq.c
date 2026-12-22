/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"

#include "raspi4b_dsi_irq.h"

static int dsi_gic_attach(void *context, unsigned int irq,
                          bcm2711_dsi_irq_handler_t handler,
                          void *argument)
{
  (void)context;
  return irq_attach_exclusive((int)irq, handler, argument);
}

static int dsi_gic_detach(void *context, unsigned int irq,
                          bcm2711_dsi_irq_handler_t handler,
                          void *argument)
{
  (void)context;
  return irq_detach_exclusive((int)irq, handler, argument);
}

static int dsi_gic_enable(void *context, unsigned int irq)
{
  (void)context;
  up_enable_irq((int)irq);
  return 0;
}

static int dsi_gic_disable(void *context, unsigned int irq)
{
  (void)context;
  up_disable_irq((int)irq);
  return 0;
}

static const struct bcm2711_dsi_irq_gic_ops_s g_dsi_gic_ops =
{
  .attach = dsi_gic_attach,
  .detach = dsi_gic_detach,
  .enable = dsi_gic_enable,
  .disable = dsi_gic_disable
};

int raspi4b_dsi_irq_initialize(struct raspi4b_dsi_irq_s *binding,
                               struct raspi4b_dsi_s *session)
{
  unsigned int expected;

  if (binding == NULL)
    {
      return -EINVAL;
    }
  if (binding->irq.identity != NULL)
    {
      return -EBUSY;
    }
  if (session == NULL || session->identity != session || !session->ready ||
      session->dsi_index >= 2u || session->native.identity != &session->native ||
      !session->native.ready ||
      session->native.controller.identity != &session->native.controller ||
      !session->native.controller.ready ||
      session->native.controller.base != session->native.base)
    {
      return -EINVAL;
    }
  expected = session->dsi_index == 0u ? 132u : 140u;
  if (session->irq != expected || session->native.irq != expected)
    {
      return -EINVAL;
    }
  return bcm2711_dsi_irq_initialize(
    &binding->irq, &session->native.controller, session->irq,
    &g_dsi_gic_ops, NULL);
}

int raspi4b_dsi_irq_start(struct raspi4b_dsi_irq_s *binding)
{
  return bcm2711_dsi_irq_start(binding == NULL ? NULL : &binding->irq);
}

int raspi4b_dsi_irq_stop(struct raspi4b_dsi_irq_s *binding)
{
  return bcm2711_dsi_irq_stop(binding == NULL ? NULL : &binding->irq);
}

int raspi4b_dsi_irq_close(struct raspi4b_dsi_irq_s *binding)
{
  return bcm2711_dsi_irq_close(binding == NULL ? NULL : &binding->irq);
}

int raspi4b_dsi_irq_recover_close(struct raspi4b_dsi_irq_s *binding)
{
  return bcm2711_dsi_irq_recover_close(
    binding == NULL ? NULL : &binding->irq);
}

void raspi4b_dsi_irq_set_notify(
  struct raspi4b_dsi_irq_s *binding,
  void (*notify)(void *context, uint32_t errors), void *context)
{
  bcm2711_dsi_irq_set_notify(binding == NULL ? NULL : &binding->irq,
                             notify, context);
}

uint32_t raspi4b_dsi_irq_take(struct raspi4b_dsi_irq_s *binding,
                               uint32_t mask)
{
  return bcm2711_dsi_irq_take(binding == NULL ? NULL : &binding->irq,
                              mask);
}

uint32_t raspi4b_dsi_irq_peek(const struct raspi4b_dsi_irq_s *binding,
                               uint32_t mask)
{
  return bcm2711_dsi_irq_peek(binding == NULL ? NULL : &binding->irq,
                              mask);
}
