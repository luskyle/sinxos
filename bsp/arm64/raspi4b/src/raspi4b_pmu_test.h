/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pmu_test.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __BSP_ARM64_RASPI4B_SRC_RASPI4B_PMU_TEST_H
#define __BSP_ARM64_RASPI4B_SRC_RASPI4B_PMU_TEST_H

#include "sinxos/stdint.h"

struct raspi4b_pmu_test_result_s
{
  uint32_t cpu_mask;
  uint32_t started_cpus;
  uint32_t configured_cpus;
  uint8_t pmu_version;
  uint8_t counters;
  uint8_t implementer;
  uint64_t minimum_cycles;
  uint64_t maximum_cycles;
  uint64_t minimum_events;
  uint64_t maximum_events;
  uint64_t minimum_group_events;
  uint64_t maximum_group_events;
  uint32_t overflows;
  uint32_t group_cpus;
  uint32_t interrupt_overflows;
  uint32_t interrupt_dispatches;
  uint32_t injected_interrupts;
  int error;
};

int raspi4b_pmu_selftest(struct raspi4b_pmu_test_result_s *result);

#endif /* __BSP_ARM64_RASPI4B_SRC_RASPI4B_PMU_TEST_H */
