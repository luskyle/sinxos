#ifndef __TESTS_PMU_SINXOS_ARCH_ARCH_H
#define __TESTS_PMU_SINXOS_ARCH_ARCH_H

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

typedef uint32_t cpu_set_t;

int up_cpu_index(void);
bool up_interrupt_context(void);
void up_enable_irq(int irq);
void up_disable_irq(int irq);
#ifdef CONFIG_SMP
void up_affinity_irq(int irq, cpu_set_t cpuset);
#endif

#endif
