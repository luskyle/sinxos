#pragma once

#include <stdbool.h>

typedef unsigned long irqstate_t;
typedef int (*xcpt_t)(int irq, void *context, void *argument);

bool up_interrupt_context(void);
int irq_attach_exclusive(int irq, xcpt_t handler, void *argument);
int irq_detach_exclusive(int irq, xcpt_t handler, void *argument);
void up_enable_irq(int irq);
void up_disable_irq(int irq);

static inline irqstate_t enter_critical_section(void)
{
  return 0;
}

static inline void leave_critical_section(irqstate_t flags)
{
  (void)flags;
}
