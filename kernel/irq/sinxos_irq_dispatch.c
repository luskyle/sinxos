/* SPDX-License-Identifier: Apache-2.0 */

#include "sinxos/errno.h"
#include "sinxos/libs/trace.h"

#include "kernel/irq/irq.h"

struct sinxos_irq_entry
{
  xcpt_t handler;
  FAR void *arg;
};

static struct sinxos_irq_entry g_sinxos_irq_table[NR_IRQS];

void irq_initialize(void)
{
  unsigned int irq;

  sched_trace_begin();
  for (irq = 0; irq < NR_IRQS; irq++)
    {
      g_sinxos_irq_table[irq].handler = irq_unexpected_isr;
      g_sinxos_irq_table[irq].arg = NULL;
    }

  up_irqinitialize();
  sched_trace_end();
}

int irq_attach(int irq, xcpt_t handler, FAR void *arg)
{
  irqstate_t flags;

  if ((unsigned int)irq >= NR_IRQS)
    {
      return -EINVAL;
    }

  flags = spin_lock_irqsave(NULL);
  if (handler == NULL)
    {
#if !defined(CONFIG_ARCH_NOINTC) && !defined(CONFIG_ARCH_VECNOTIRQ)
      up_disable_irq(irq);
#endif
      handler = irq_unexpected_isr;
      arg = NULL;
    }

  g_sinxos_irq_table[irq].handler = handler;
  g_sinxos_irq_table[irq].arg = arg;
  spin_unlock_irqrestore(NULL, flags);
  return 0;
}

int irq_attach_exclusive(int irq, xcpt_t handler, FAR void *arg)
{
  irqstate_t flags;

  if (handler == NULL || (unsigned)irq >= NR_IRQS)
    {
      return -EINVAL;
    }

  flags = spin_lock_irqsave(NULL);
  if (g_sinxos_irq_table[irq].handler != NULL &&
      g_sinxos_irq_table[irq].handler != irq_unexpected_isr)
    {
      spin_unlock_irqrestore(NULL, flags);
      return -EBUSY;
    }

#if !defined(CONFIG_ARCH_NOINTC) && !defined(CONFIG_ARCH_VECNOTIRQ)
  up_disable_irq(irq);
#endif

  g_sinxos_irq_table[irq].handler = handler;
  g_sinxos_irq_table[irq].arg = arg;
  spin_unlock_irqrestore(NULL, flags);
  return 0;
}

int irq_detach_exclusive(int irq, xcpt_t handler, FAR void *arg)
{
  irqstate_t flags;

  if (handler == NULL || (unsigned)irq >= NR_IRQS)
    {
      return -EINVAL;
    }

  flags = spin_lock_irqsave(NULL);
  if (g_sinxos_irq_table[irq].handler != handler ||
      g_sinxos_irq_table[irq].arg != arg)
    {
      spin_unlock_irqrestore(NULL, flags);
      return -ENOENT;
    }

#if !defined(CONFIG_ARCH_NOINTC) && !defined(CONFIG_ARCH_VECNOTIRQ)
  up_disable_irq(irq);
#endif
  g_sinxos_irq_table[irq].handler = irq_unexpected_isr;
  g_sinxos_irq_table[irq].arg = NULL;
  spin_unlock_irqrestore(NULL, flags);
  return 0;
}

void irq_dispatch(int irq, FAR void *context)
{
  xcpt_t handler = irq_unexpected_isr;
  FAR void *arg = NULL;

  if ((unsigned int)irq < NR_IRQS &&
      g_sinxos_irq_table[irq].handler != NULL)
    {
      handler = g_sinxos_irq_table[irq].handler;
      arg = g_sinxos_irq_table[irq].arg;
    }

  handler(irq, context, arg);
}
