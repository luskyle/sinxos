/* SPDX-License-Identifier: Apache-2.0 */

#ifndef TEST_IRQ_H
#define TEST_IRQ_H

#include <stddef.h>

#define FAR
#define NR_IRQS 4

typedef int (*xcpt_t)(int irq, void *context, void *arg);
typedef unsigned int irqstate_t;

void irq_initialize(void);
int irq_attach(int irq, xcpt_t handler, void *arg);
int irq_unexpected_isr(int irq, void *context, void *arg);
void irq_dispatch(int irq, void *context);
void up_irqinitialize(void);
void up_disable_irq(int irq);
irqstate_t spin_lock_irqsave(void *lock);
void spin_unlock_irqrestore(void *lock, irqstate_t flags);

#endif
