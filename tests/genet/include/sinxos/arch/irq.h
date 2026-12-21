#pragma once
#include <stdbool.h>

typedef unsigned long irqstate_t;
typedef int (*xcpt_t)(int irq, void *context, void *arg);
irqstate_t up_irq_save(void);
void up_irq_restore(irqstate_t flags);
static inline irqstate_t enter_critical_section(void) { return 0; }
static inline void leave_critical_section(irqstate_t flags) { (void)flags; }
bool up_interrupt_context(void);
int irq_attach_exclusive(int irq, xcpt_t handler, void *arg);
int irq_detach_exclusive(int irq, xcpt_t handler, void *arg);
