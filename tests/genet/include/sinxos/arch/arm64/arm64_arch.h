#pragma once

#include <stdint.h>

uint32_t getreg32(unsigned long address);
void putreg32(uint32_t value, unsigned long address);
