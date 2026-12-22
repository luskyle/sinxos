/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pmu.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __BSP_ARM64_RASPI4B_SRC_RASPI4B_PMU_H
#define __BSP_ARM64_RASPI4B_SRC_RASPI4B_PMU_H

#include "sinxos/stdint.h"

#define RASPI4B_PMU_CPUS          4u
#define RASPI4B_PMU_INTERRUPT_BASE 48u

struct raspi4b_pmu_resources_s
{
  int node;
  unsigned int interrupts[RASPI4B_PMU_CPUS];
  unsigned int flags[RASPI4B_PMU_CPUS];
  int cpu_nodes[RASPI4B_PMU_CPUS];
  unsigned int cpus;
};

int raspi4b_pmu_discover(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_pmu_resources_s *resources);

#endif /* __BSP_ARM64_RASPI4B_SRC_RASPI4B_PMU_H */
