#pragma once

#include <stdint.h>

uint32_t getreg32(unsigned long address);
void putreg32(uint32_t value, unsigned long address);
void test_dsb(void);

#define ARM64_DSB() test_dsb()
