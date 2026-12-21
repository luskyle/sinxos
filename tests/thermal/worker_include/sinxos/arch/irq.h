#pragma once

#include <stdbool.h>

typedef unsigned long irqstate_t;

extern _Thread_local bool test_irq;
extern _Thread_local unsigned int critical_depth;

static inline irqstate_t enter_critical_section(void)
{
  return critical_depth++;
}

static inline void leave_critical_section(irqstate_t flags)
{
  if (critical_depth != flags + 1u)
    {
      __builtin_trap();
    }
  critical_depth = flags;
}

static inline bool up_interrupt_context(void)
{
  return test_irq;
}
