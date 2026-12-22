/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pmu_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/arch/arch.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/sched.h"
#include "sinxos/stdbool.h"
#include "sinxos/string.h"

#include "drivers/perf/armv8_pmu.h"

#include "raspi4b_pmu.h"
#include "raspi4b_pmu_test.h"

#if !defined(CONFIG_ARM64_PMU) || !defined(CONFIG_RASPI4B_PMU) || \
    !defined(CONFIG_DEVICE_TREE) || !defined(CONFIG_LIBC_FDT)
#  error "Raspberry Pi 4B PMU self-test requires the ARM64 PMU and DTB support"
#endif

#ifdef CONFIG_SMP
#  define PMU_TEST_ACTIVE_CPUS CONFIG_SMP_NCPUS
#else
#  define PMU_TEST_ACTIVE_CPUS 1u
#endif

struct pmu_test_cpu_s
{
  struct armv8_pmu_info_s info;
  uint64_t cycles;
  uint64_t events;
  bool overflow_seen;
  int error;
};

static struct pmu_test_cpu_s g_pmu_test_cpu[RASPI4B_PMU_CPUS];

static int pmu_test_event(struct armv8_pmu_s *pmu,
                          struct pmu_test_cpu_s *state, bool overflow_test)
{
  struct armv8_pmu_event_s config =
    { .counter = 0, .event = ARMV8_PMU_EVENT_CPU_CYCLES,
      .initial_value = overflow_test ? UINT64_MAX - 1023u : 0 };
  bool overflow = false;
  uint64_t count = 0;
  unsigned int index;
  int cleanup;
  int ret;

  ret = armv8_pmu_event_start(pmu, &config);
  if (ret < 0)
    {
      if (pmu->state == ARMV8_PMU_FAULT)
        {
          cleanup = armv8_pmu_recover_close(pmu);
          if (cleanup < 0)
            {
              ret = cleanup;
            }
        }
      return ret;
    }

  if (overflow_test)
    {
      for (index = 0; index < 65536u && !overflow; index++)
        {
          __asm__ volatile ("isb" ::: "memory");
          ret = armv8_pmu_event_read(pmu, &count, &overflow);
          if (ret < 0)
            {
              break;
            }
        }

      if (ret == 0 && !overflow)
        {
          ret = -ETIME;
        }
    }
  else
    {
      for (index = 0; index < 512u; index++)
        {
          __asm__ volatile ("isb; nop" ::: "memory");
        }

      ret = armv8_pmu_event_read(pmu, &count, &overflow);
      if (ret == 0 && (count == 0 || overflow))
        {
          ret = count == 0 ? -ERANGE : -EOVERFLOW;
        }
    }

  cleanup = armv8_pmu_event_stop(pmu, &count, &overflow);
  if (ret == 0)
    {
      ret = cleanup;
    }

  if (pmu->state == ARMV8_PMU_FAULT)
    {
      cleanup = armv8_pmu_recover_close(pmu);
      if (cleanup < 0)
        {
          ret = cleanup;
        }
    }

  if (ret == 0)
    {
      if (overflow_test)
        {
          state->overflow_seen = overflow;
        }
      else
        {
          state->events = count;
        }
    }

  return ret;
}

static int pmu_test_cpu(void *arg)
{
  struct armv8_pmu_s pmu = { 0 };
  unsigned int cpu = (unsigned int)this_cpu();
  unsigned int index;
  int error;
  int cleanup;

  (void)arg;

  if (cpu >= RASPI4B_PMU_CPUS)
    {
      return 0;
    }

  g_pmu_test_cpu[cpu].error = -EIO;
  error = armv8_pmu_initialize(&pmu, armv8_pmu_native_ops(), NULL, cpu,
                               RASPI4B_PMU_CPUS);
  if (error == 0)
    {
      error = armv8_pmu_probe(&pmu, &g_pmu_test_cpu[cpu].info);
    }

  if (error == 0 &&
      (g_pmu_test_cpu[cpu].info.pmu_version == 0 ||
       g_pmu_test_cpu[cpu].info.implementer != 0x41))
    {
      error = -ENOTSUP;
    }

  if (error == 0)
    {
      error = armv8_pmu_cycle_start(&pmu);
    }

  if (error == 0)
    {
      for (index = 0; index < 512; index++)
        {
          __asm__ volatile ("isb; nop" ::: "memory");
        }

      error = armv8_pmu_cycle_read(&pmu, &g_pmu_test_cpu[cpu].cycles);
      if (error == 0 && g_pmu_test_cpu[cpu].cycles == 0)
        {
          error = -ERANGE;
        }

      cleanup = armv8_pmu_cycle_stop(&pmu,
                                     &g_pmu_test_cpu[cpu].cycles);
      if (error == 0)
        {
          error = cleanup;
        }
      else if (cleanup < 0 && pmu.state == ARMV8_PMU_FAULT)
        {
          armv8_pmu_recover_close(&pmu);
        }
    }
  else if (pmu.state == ARMV8_PMU_FAULT)
    {
      cleanup = armv8_pmu_recover_close(&pmu);
      if (error == 0)
        {
          error = cleanup;
        }
    }

  if (error == 0)
    {
      error = pmu_test_event(&pmu, &g_pmu_test_cpu[cpu], false);
    }
  if (error == 0)
    {
      error = pmu_test_event(&pmu, &g_pmu_test_cpu[cpu], true);
      if (error == 0 && !g_pmu_test_cpu[cpu].overflow_seen)
        {
          error = -EIO;
        }
    }

  g_pmu_test_cpu[cpu].error = error;
  return 0;
}

int raspi4b_pmu_selftest(struct raspi4b_pmu_test_result_s *result)
{
  struct raspi4b_pmu_resources_s resources;
  cpu_set_t cpuset;
  unsigned int configured;
  unsigned int cpu;
  uint64_t minimum = UINT64_MAX;
  uint64_t maximum = 0;
  uint64_t minimum_event = UINT64_MAX;
  uint64_t maximum_event = 0;
  uint32_t overflows = 0;
  int ret = 0;

  if (result == NULL)
    {
      return -EINVAL;
    }

  memset(result, 0, sizeof(*result));
  configured = (unsigned int)PMU_TEST_ACTIVE_CPUS;
  if (configured == 0 || configured > RASPI4B_PMU_CPUS)
    {
      return -ENOTSUP;
    }

  ret = raspi4b_pmu_discover(fdt_get(), fdt_get_size(), &resources);
  if (ret < 0)
    {
      return ret;
    }

  memset(g_pmu_test_cpu, 0, sizeof(g_pmu_test_cpu));
  CPU_ZERO(&cpuset);
  for (cpu = 0; cpu < configured; cpu++)
    {
      CPU_SET(cpu, &cpuset);
    }

#ifdef CONFIG_SMP
  ret = nxsched_smp_call(cpuset, pmu_test_cpu, NULL);
  if (ret < 0)
    {
      return ret;
    }
#else
  ret = pmu_test_cpu(NULL);
  if (ret < 0)
    {
      return ret;
    }
#endif

  result->configured_cpus = configured;
  for (cpu = 0; cpu < configured; cpu++)
    {
      if (g_pmu_test_cpu[cpu].error < 0)
        {
          if (ret == 0)
            {
              ret = g_pmu_test_cpu[cpu].error;
            }
          continue;
        }

      result->cpu_mask |= 1u << cpu;
      if (result->pmu_version == 0)
        {
          result->pmu_version = g_pmu_test_cpu[cpu].info.pmu_version;
          result->counters = g_pmu_test_cpu[cpu].info.counters;
          result->implementer = g_pmu_test_cpu[cpu].info.implementer;
        }
      else if (result->pmu_version !=
                 g_pmu_test_cpu[cpu].info.pmu_version ||
               result->counters != g_pmu_test_cpu[cpu].info.counters ||
               result->implementer !=
                 g_pmu_test_cpu[cpu].info.implementer)
        {
          ret = -EIO;
        }

      if (g_pmu_test_cpu[cpu].cycles < minimum)
        {
          minimum = g_pmu_test_cpu[cpu].cycles;
        }
      if (g_pmu_test_cpu[cpu].cycles > maximum)
        {
          maximum = g_pmu_test_cpu[cpu].cycles;
        }

      if (g_pmu_test_cpu[cpu].events < minimum_event)
        {
          minimum_event = g_pmu_test_cpu[cpu].events;
        }
      if (g_pmu_test_cpu[cpu].events > maximum_event)
        {
          maximum_event = g_pmu_test_cpu[cpu].events;
        }
      if (g_pmu_test_cpu[cpu].overflow_seen)
        {
          overflows++;
        }
    }

  result->minimum_cycles = minimum == UINT64_MAX ? 0 : minimum;
  result->maximum_cycles = maximum;
  result->minimum_events = minimum_event == UINT64_MAX ? 0 : minimum_event;
  result->maximum_events = maximum_event;
  result->overflows = overflows;
  result->error = ret;
  return ret;
}
