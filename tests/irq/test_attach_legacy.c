/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>

#include "kernel/irq/irq.h"

struct irq_info_s g_irqvector[NR_IRQS];

static unsigned int g_mask;
static int g_disabled = -1;

void up_disable_irq(int irq)
{
  assert(g_mask == 1);
  g_disabled = irq;
}

irqstate_t spin_lock_irqsave(void *lock)
{
  irqstate_t previous = g_mask;
  assert(lock == NULL);
  g_mask = 1;
  return previous;
}

void spin_unlock_irqrestore(void *lock, irqstate_t flags)
{
  assert(lock == NULL && g_mask == 1);
  g_mask = flags;
}

int irq_unexpected_isr(int irq, void *context, void *arg)
{
  (void)irq;
  (void)context;
  (void)arg;
  return 0;
}

static int handler(int irq, void *context, void *arg)
{
  (void)irq;
  (void)context;
  (void)arg;
  return 0;
}

static int other(int irq, void *context, void *arg)
{
  (void)irq;
  (void)context;
  (void)arg;
  return 0;
}

int main(void)
{
  int argument;
  unsigned int irq;

  for (irq = 0; irq < NR_IRQS; irq++)
    {
      g_irqvector[irq].handler = irq_unexpected_isr;
      g_irqvector[irq].arg = NULL;
    }

  assert(irq_attach_exclusive(-1, handler, &argument) == -EINVAL);
  assert(irq_attach_exclusive(NR_IRQS, handler, &argument) == -EINVAL);
  assert(irq_attach_exclusive(1, NULL, &argument) == -EINVAL);
  assert(g_disabled == -1 && g_mask == 0);

  assert(irq_attach_exclusive(1, handler, &argument) == 0);
  assert(g_disabled == 1 && g_mask == 0);
  assert(g_irqvector[1].handler == handler &&
         g_irqvector[1].arg == &argument);
  assert(irq_attach_exclusive(1, other, NULL) == -EBUSY);
  assert(g_irqvector[1].handler == handler &&
         g_irqvector[1].arg == &argument);
  assert(irq_detach_exclusive(1, other, &argument) == -ENOENT);
  assert(irq_detach_exclusive(1, handler, NULL) == -ENOENT);
  assert(g_irqvector[1].handler == handler &&
         g_irqvector[1].arg == &argument);
  assert(irq_detach_exclusive(1, handler, &argument) == 0);
  assert(g_irqvector[1].handler == irq_unexpected_isr &&
         g_irqvector[1].arg == NULL);
  assert(irq_detach_exclusive(1, handler, &argument) == -ENOENT);

  g_irqvector[2].handler = other;
  g_irqvector[2].arg = NULL;
  assert(irq_attach_exclusive(2, handler, &argument) == -EBUSY);
  assert(g_irqvector[2].handler == other);
  assert(irq_attach(2, handler, &argument) == 0);
  assert(irq_attach_exclusive(2, other, NULL) == -EBUSY);
  return 0;
}
