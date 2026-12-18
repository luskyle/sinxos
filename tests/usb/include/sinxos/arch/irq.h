#pragma once
#include <stdbool.h>
bool up_interrupt_context(void);
typedef unsigned long irqstate_t;
irqstate_t enter_critical_section(void);
void leave_critical_section(irqstate_t);
