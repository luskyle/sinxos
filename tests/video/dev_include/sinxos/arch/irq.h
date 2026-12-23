#pragma once

#include <stdbool.h>

typedef unsigned long irqstate_t;
typedef int (*xcpt_t)(int irq, void *context, void *arg);

bool up_interrupt_context(void);
static inline irqstate_t enter_critical_section(void) { return 0; }
static inline void leave_critical_section(irqstate_t flags) { (void)flags; }
