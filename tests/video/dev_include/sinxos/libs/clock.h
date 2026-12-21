#pragma once

#include <stdint.h>
#include <time.h>

#define USEC_PER_TICK 1000u
#define USEC2TICK(usec) \
  ((uint32_t)(((uint64_t)(usec) + USEC_PER_TICK - 1u) / USEC_PER_TICK))

clock_t clock_systime_ticks(void);
