#pragma once
#include <stdbool.h>
typedef unsigned long irqstate_t;
bool up_interrupt_context(void);
