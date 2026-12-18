#pragma once

typedef unsigned long irqstate_t;
typedef int (*xcpt_t)(int, void *, void *);
int irq_attach(int irq, xcpt_t handler, void *arg);
int irq_detach(int irq);
void up_enable_irq(int irq);
void up_disable_irq(int irq);
irqstate_t enter_critical_section(void);
void leave_critical_section(irqstate_t flags);
