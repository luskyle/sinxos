#pragma once

#include <stdint.h>

void up_udelay(unsigned int microseconds);
void up_mdelay(unsigned int milliseconds);
void up_putc(int ch);
void up_enable_irq(int irq);
void up_disable_irq(int irq);
void up_clean_dcache(uintptr_t start, uintptr_t end);
void up_invalidate_dcache(uintptr_t start, uintptr_t end);
void up_flush_dcache(uintptr_t start, uintptr_t end);
