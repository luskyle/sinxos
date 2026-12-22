#ifndef __TESTS_PMU_SINXOS_ARCH_IRQ_H
#define __TESTS_PMU_SINXOS_ARCH_IRQ_H

#define NR_IRQS 220

typedef int (*xcpt_t)(int irq, void *context, void *arg);

int irq_attach_exclusive(int irq, xcpt_t handler, void *arg);
int irq_detach_exclusive(int irq, xcpt_t handler, void *arg);

#endif
