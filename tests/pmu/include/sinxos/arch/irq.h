#ifndef __TESTS_PMU_SINXOS_ARCH_IRQ_H
#define __TESTS_PMU_SINXOS_ARCH_IRQ_H

#define NR_IRQS 220

typedef unsigned long irqstate_t;
typedef int (*xcpt_t)(int irq, void *context, void *arg);

static inline irqstate_t enter_critical_section(void)
{
  return 0;
}

static inline void leave_critical_section(irqstate_t flags)
{
  (void)flags;
}

int irq_attach_exclusive(int irq, xcpt_t handler, void *arg);
int irq_detach_exclusive(int irq, xcpt_t handler, void *arg);

#endif
