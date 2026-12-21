/* SPDX-License-Identifier: Apache-2.0 */

#ifndef TEST_IRQ_H
#define TEST_IRQ_H

#include "sinxos/arch/irq.h"

#define IRQ_TO_NDX(irq) (irq)

void irq_initialize(void);
int irq_attach(int irq, xcpt_t handler, void *arg);
int irq_attach_exclusive(int irq, xcpt_t handler, void *arg);
int irq_detach_exclusive(int irq, xcpt_t handler, void *arg);
int irq_unexpected_isr(int irq, void *context, void *arg);
void irq_dispatch(int irq, void *context);
void up_irqinitialize(void);

struct irq_info_s
{
  xcpt_t handler;
  FAR void *arg;
};

extern struct irq_info_s g_irqvector[NR_IRQS];

#endif
