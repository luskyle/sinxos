/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pmu_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/arch/arch.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/libs/semaphore.h"
#include "sinxos/sched.h"
#include "sinxos/stdbool.h"
#include "sinxos/string.h"
#include "sinxos/time.h"
#include "sinxos/unistd.h"

#include "drivers/perf/armv8_pmu.h"

#include "raspi4b_pmu.h"
#include "raspi4b_pmu_irq.h"
#include "raspi4b_pmu_test.h"

#if !defined(CONFIG_ARM64_PMU) || !defined(CONFIG_RASPI4B_PMU) || \
    !defined(CONFIG_RASPI4B_PMU_IRQ) || !defined(CONFIG_DEVICE_TREE) || \
    !defined(CONFIG_LIBC_FDT)
#  error "Raspberry Pi 4B PMU self-test requires PMU, PMU IRQ and DTB support"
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
  uint64_t group_events;
  unsigned int interrupt_dispatches;
  unsigned int injected_interrupts;
  bool overflow_seen;
  bool interrupt_overflow_seen;
  int error;
};

static struct pmu_test_cpu_s g_pmu_test_cpu[RASPI4B_PMU_CPUS];
static struct raspi4b_pmu_resources_s g_pmu_test_resources;
static struct raspi4b_pmu_irq_s g_pmu_test_irq[RASPI4B_PMU_CPUS];
static uint32_t g_pmu_test_started;
#ifdef CONFIG_SMP
static sem_t g_pmu_test_done_sem;
#endif

#ifdef CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP
void up_trigger_irq(int irq, cpu_set_t cpuset);
#endif

static uint64_t pmu_test_timer_counter(void)
{
  uint64_t value;
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (value));
  return value;
}

static uint64_t pmu_test_timer_frequency(void)
{
  uint64_t value;
  __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (value));
  return value;
}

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

static int pmu_test_irq_cleanup(struct raspi4b_pmu_irq_s *owner)
{
  struct armv8_pmu_group_values_s values;
  int ret;

  if (owner->identity == NULL)
    {
      return 0;
    }

  if (owner->fault)
    {
      return raspi4b_pmu_irq_recover_close(owner);
    }

  if (owner->running)
    {
      ret = raspi4b_pmu_irq_stop(owner, &values);
      if (ret < 0)
        {
          return owner->fault ? raspi4b_pmu_irq_recover_close(owner) :
                                ret;
        }
    }

  if (owner->attached)
    {
      return raspi4b_pmu_irq_close(owner);
    }

  return 0;
}

static int pmu_test_group_irq(struct armv8_pmu_s *pmu,
                              struct pmu_test_cpu_s *state,
                              unsigned int cpu)
{
  struct armv8_pmu_event_s events[2] =
    {
      { .counter = 0, .event = ARMV8_PMU_EVENT_CPU_CYCLES,
        .initial_value = UINT64_MAX - 4095u },
      { .counter = 1, .event = ARMV8_PMU_EVENT_CPU_CYCLES,
        .initial_value = 0 }
    };
  struct armv8_pmu_group_values_s values;
  struct raspi4b_pmu_irq_s *owner = &g_pmu_test_irq[cpu];
  uint64_t reload_value[ARMV8_PMU_MAX_COUNTERS] = { 0 };
  uint64_t frequency = pmu_test_timer_frequency();
  uint64_t start;
  int cleanup;
  int ret;

  if (frequency == 0 || pmu->info.counters < 2)
    {
      return frequency == 0 ? -ENODEV : -ENOTSUP;
    }

  if ((pmu->info.pmceid0 &
       (UINT64_C(1) << ARMV8_PMU_EVENT_INSTRUCTIONS)) != 0)
    {
      events[1].event = ARMV8_PMU_EVENT_INSTRUCTIONS;
    }

  reload_value[0] = UINT64_MAX - 8191u;

  ret = raspi4b_pmu_irq_attach(owner, pmu,
                               g_pmu_test_resources.interrupts[cpu]);
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi4b_pmu_irq_start_reload(owner, events, 2, 1u, 1u, 1u,
                                     reload_value);
  if (ret == 0)
    {
      start = pmu_test_timer_counter();
#ifdef CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP
      while (ret == 0 && !owner->fault && owner->dispatches < 2 &&
             pmu_test_timer_counter() - start < frequency / 2u)
        {
          struct armv8_pmu_group_values_s sample;

          ret = raspi4b_pmu_irq_read(owner, &sample);
          if (ret == 0 && (sample.pending_mask & 1u) != 0 &&
              sample.interrupts == state->injected_interrupts)
            {
              up_trigger_irq((int)owner->irq,
                             (cpu_set_t)(1u << cpu));
              state->injected_interrupts++;
            }

          __asm__ volatile ("yield");
        }
#endif
      while (owner->dispatches < 2 && !owner->fault &&
             pmu_test_timer_counter() - start < frequency / 2u)
        {
          __asm__ volatile ("yield");
        }

      if (owner->fault)
        {
          ret = owner->last_error;
        }
      else if (owner->dispatches < 2)
        {
          ret = -ETIME;
        }

      if (ret == 0)
        {
          ret = raspi4b_pmu_irq_read(owner, &values);
          if (ret == 0 &&
              ((values.overflow_mask & 1u) == 0 ||
               values.counts[1] == 0 || values.interrupts != 2 ||
               owner->dispatches != 2 || owner->handled != 2 ||
               owner->errors != 0))
            {
              ret = -EIO;
            }
        }

      cleanup = raspi4b_pmu_irq_stop(owner, &values);
      if (ret == 0)
        {
          ret = cleanup;
        }
      if (ret == 0 &&
          ((values.overflow_mask & 1u) == 0 || values.counts[1] == 0 ||
           values.interrupts != 2))
        {
          ret = -EIO;
        }
      if (ret == 0)
        {
          state->group_events = values.counts[1];
          state->interrupt_dispatches = owner->dispatches;
          state->interrupt_overflow_seen = true;
        }
    }

  state->interrupt_dispatches = owner->dispatches;
  cleanup = pmu_test_irq_cleanup(owner);
  if (cleanup < 0 || ret == 0)
    {
      ret = cleanup;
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

  __atomic_fetch_or(&g_pmu_test_started, 1u << cpu, __ATOMIC_RELEASE);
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
  if (error == 0)
    {
      error = pmu_test_group_irq(&pmu, &g_pmu_test_cpu[cpu], cpu);
    }
  g_pmu_test_cpu[cpu].error = error;
  return 0;
}

#ifdef CONFIG_SMP
static int pmu_test_worker(int argc, char *argv[])
{
  (void)argc;
  (void)argv;
  pmu_test_cpu(NULL);
  nxsem_post(&g_pmu_test_done_sem);
  for (;;)
    {
      usleep(1000000u);
    }

  return 0;
}
#endif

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
  uint64_t minimum_group = UINT64_MAX;
  uint64_t maximum_group = 0;
  uint32_t overflows = 0;
  uint32_t group_cpus = 0;
  uint32_t interrupt_overflows = 0;
  uint32_t interrupt_dispatches = 0;
  uint32_t injected_interrupts = 0;
#ifdef CONFIG_SMP
  struct sched_param param;
  struct timespec deadline;
  pid_t pids[RASPI4B_PMU_CPUS];
  unsigned int created = 0;
#endif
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

  g_pmu_test_resources = resources;
  memset(g_pmu_test_cpu, 0, sizeof(g_pmu_test_cpu));
  memset(g_pmu_test_irq, 0, sizeof(g_pmu_test_irq));
  g_pmu_test_started = 0;
  CPU_ZERO(&cpuset);
  for (cpu = 0; cpu < configured; cpu++)
    {
      CPU_SET(cpu, &cpuset);
    }

#ifdef CONFIG_SMP
  if (sched_getparam(0, &param) < 0)
    {
      return -errno;
    }
  if (param.sched_priority >= SCHED_PRIORITY_MAX)
    {
      return -ERANGE;
    }

  ret = nxsem_init(&g_pmu_test_done_sem, 0, 0);
  if (ret < 0)
    {
      return ret;
    }
  if (clock_gettime(CLOCK_REALTIME, &deadline) < 0)
    {
      nxsem_destroy(&g_pmu_test_done_sem);
      return -errno;
    }
  deadline.tv_sec += 10;

  sched_lock();
  for (cpu = 0; cpu < configured; cpu++)
    {
      pids[cpu] = task_create("pmu-test", param.sched_priority + 1,
                              16384, pmu_test_worker, NULL);
      if (pids[cpu] < 0)
        {
          ret = -errno;
          break;
        }

      created++;
      CPU_ZERO(&cpuset);
      CPU_SET(cpu, &cpuset);
      if (sched_setaffinity(pids[cpu], sizeof(cpuset), &cpuset) < 0)
        {
          ret = -errno;
          break;
        }
    }

  if (ret < 0)
    {
      for (cpu = 0; cpu < created; cpu++)
        {
          task_delete(pids[cpu]);
        }

      nxsem_destroy(&g_pmu_test_done_sem);
      sched_unlock();
      return ret;
    }

  sched_unlock();
  for (cpu = 0; cpu < configured; cpu++)
    {
      ret = nxsem_timedwait_uninterruptible(&g_pmu_test_done_sem,
                                             &deadline);
      if (ret < 0)
        {
          break;
        }
    }

  for (cpu = 0; cpu < configured; cpu++)
    {
      task_delete(pids[cpu]);
    }
  nxsem_destroy(&g_pmu_test_done_sem);

#else
  pmu_test_cpu(NULL);
#endif

  result->configured_cpus = configured;
  result->started_cpus = __atomic_load_n(&g_pmu_test_started,
                                         __ATOMIC_ACQUIRE);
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

      if (g_pmu_test_cpu[cpu].group_events < minimum_group)
        {
          minimum_group = g_pmu_test_cpu[cpu].group_events;
        }
      if (g_pmu_test_cpu[cpu].group_events > maximum_group)
        {
          maximum_group = g_pmu_test_cpu[cpu].group_events;
        }
      if (g_pmu_test_cpu[cpu].interrupt_overflow_seen)
        {
          group_cpus++;
          interrupt_overflows++;
        }
      interrupt_dispatches += g_pmu_test_cpu[cpu].interrupt_dispatches;
      injected_interrupts += g_pmu_test_cpu[cpu].injected_interrupts;
    }

  if (ret == 0 && (result->started_cpus != ((1u << configured) - 1u) ||
                   group_cpus != configured ||
                   interrupt_dispatches < configured))
    {
      ret = -EIO;
    }

  result->minimum_cycles = minimum == UINT64_MAX ? 0 : minimum;
  result->maximum_cycles = maximum;
  result->minimum_events = minimum_event == UINT64_MAX ? 0 : minimum_event;
  result->maximum_events = maximum_event;
  result->minimum_group_events = minimum_group == UINT64_MAX ? 0 :
                                 minimum_group;
  result->maximum_group_events = maximum_group;
  result->overflows = overflows;
  result->group_cpus = group_cpus;
  result->interrupt_overflows = interrupt_overflows;
  result->interrupt_dispatches = interrupt_dispatches;
  result->injected_interrupts = injected_interrupts;
  result->error = ret;
  return ret;
}
