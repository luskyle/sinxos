/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_smp_test.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __BSP_ARM64_RASPI4B_SRC_RASPI4B_SMP_TEST_H
#define __BSP_ARM64_RASPI4B_SRC_RASPI4B_SMP_TEST_H

struct raspi4b_smp_test_result_s
{
  unsigned int arrived;
  unsigned int cpu_mask;
  unsigned int calls;
  unsigned int counter;
  unsigned int iterations;
  unsigned int ipi_calls;
  unsigned int ipi_mask;
  int error;
};

int raspi4b_smp_selftest(struct raspi4b_smp_test_result_s *result);

#endif /* __BSP_ARM64_RASPI4B_SRC_RASPI4B_SMP_TEST_H */
