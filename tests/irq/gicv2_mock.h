/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <stdint.h>

#define CONFIG_GICR_BASE 0x10000UL
#define NR_IRQS 160
#define DEBUGASSERT(condition) assert(condition)

uint32_t getreg32(unsigned long address);
void putreg32(uint32_t value, unsigned long address);
uint64_t *arm64_doirq(int irq, uint64_t *regs);
uint64_t *arm64_decodeirq(uint64_t *regs);
uint64_t *arm64_decodefiq(uint64_t *regs);
