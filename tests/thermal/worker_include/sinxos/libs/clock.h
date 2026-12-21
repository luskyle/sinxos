#pragma once

#include <stdint.h>

#define USEC_PER_TICK 10000u

typedef uint32_t clock_t;

clock_t clock_systime_ticks(void);
