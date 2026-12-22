/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_unicam_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"

#include "raspi4b_unicam_irq.h"

static int unicam_gic_attach(void *context, unsigned int irq,
                             bcm2835_unicam_irq_handler_t handler,
                             void *argument)
{
  (void)context;
  return irq_attach_exclusive((int)irq, handler, argument);
}

static int unicam_gic_detach(void *context, unsigned int irq,
                             bcm2835_unicam_irq_handler_t handler,
                             void *argument)
{
  (void)context;
  return irq_detach_exclusive((int)irq, handler, argument);
}

static int unicam_gic_enable(void *context, unsigned int irq)
{
  (void)context;
  up_enable_irq((int)irq);
  return 0;
}

static int unicam_gic_disable(void *context, unsigned int irq)
{
  (void)context;
  up_disable_irq((int)irq);
  return 0;
}

static const struct bcm2835_unicam_irq_gic_ops_s g_unicam_gic_ops =
{
  .attach = unicam_gic_attach,
  .detach = unicam_gic_detach,
  .enable = unicam_gic_enable,
  .disable = unicam_gic_disable
};

int raspi4b_unicam_irq_initialize(
  struct raspi4b_unicam_irq_s *binding,
  struct raspi4b_unicam_s *unicam, uint32_t event_mask)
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
  if (unicam == NULL || unicam->identity != unicam || !unicam->ready ||
      unicam->csi_index >= 2u || unicam->native.identity != &unicam->native ||
      !unicam->native.ready)
    {
      return -EINVAL;
    }
  expected = unicam->csi_index == 0u ? 134u : 135u;
  if (unicam->irq != expected)
    {
      return -EINVAL;
    }
  return bcm2835_unicam_irq_initialize(
    &binding->irq, raspi4b_unicam_native_core_ops(), &unicam->native,
    unicam->native.base, unicam->irq, &g_unicam_gic_ops, NULL, event_mask);
}

int raspi4b_unicam_irq_start(struct raspi4b_unicam_irq_s *binding)
{
  return bcm2835_unicam_irq_start(binding == NULL ? NULL : &binding->irq);
}

int raspi4b_unicam_irq_arm(struct raspi4b_unicam_irq_s *binding,
                           uint32_t event_mask)
{
  return bcm2835_unicam_irq_arm(binding == NULL ? NULL : &binding->irq,
                                event_mask);
}

int raspi4b_unicam_irq_stop(struct raspi4b_unicam_irq_s *binding)
{
  return bcm2835_unicam_irq_stop(binding == NULL ? NULL : &binding->irq);
}

int raspi4b_unicam_irq_close(struct raspi4b_unicam_irq_s *binding)
{
  return bcm2835_unicam_irq_close(binding == NULL ? NULL : &binding->irq);
}

int raspi4b_unicam_irq_recover_close(
  struct raspi4b_unicam_irq_s *binding)
{
  return bcm2835_unicam_irq_recover_close(
    binding == NULL ? NULL : &binding->irq);
}

uint32_t raspi4b_unicam_irq_take(struct raspi4b_unicam_irq_s *binding,
                                 uint32_t mask)
{
  return bcm2835_unicam_irq_take(binding == NULL ? NULL : &binding->irq,
                                 mask);
}

uint32_t raspi4b_unicam_irq_peek(
  const struct raspi4b_unicam_irq_s *binding, uint32_t mask)
{
  return bcm2835_unicam_irq_peek(
    binding == NULL ? NULL : &binding->irq, mask);
}
