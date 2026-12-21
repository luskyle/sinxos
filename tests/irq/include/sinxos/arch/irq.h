#pragma once

#include <stddef.h>

#define FAR
#define OK 0
#define NR_IRQS 4

typedef int (*xcpt_t)(int irq, void *context, void *arg);
typedef unsigned int irqstate_t;

int irq_attach(int irq, xcpt_t handler, void *arg);
int irq_attach_exclusive(int irq, xcpt_t handler, void *arg);
int irq_detach_exclusive(int irq, xcpt_t handler, void *arg);
int irq_unexpected_isr(int irq, void *context, void *arg);
void up_disable_irq(int irq);
irqstate_t spin_lock_irqsave(void *lock);
void spin_unlock_irqrestore(void *lock, irqstate_t flags);
