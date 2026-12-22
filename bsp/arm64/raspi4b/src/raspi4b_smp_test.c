/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_smp_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/arch/arch.h"
#include "sinxos/libs/clock.h"
#include "sinxos/libs/spinlock.h"
#include "sinxos/sched.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"
#include "sinxos/time.h"

#include "kernel/sched/sched.h"

#include "raspi4b_smp_test.h"

#if !defined(CONFIG_SMP) || CONFIG_SMP_NCPUS != 4 || !defined(CONFIG_SPINLOCK)
#  error "Raspberry Pi 4B SMP self-test requires four CPUs and spinlocks"
#endif

#define SMP_TEST_ITERATIONS 20000u
#define SMP_TEST_ALL_CPUS   ((1u << CONFIG_SMP_NCPUS) - 1u)

/****************************************************************************
 * Private Data
 ****************************************************************************/

static spinlock_t g_smp_test_lock = SP_UNLOCKED;
static volatile unsigned int g_smp_test_arrived;
static volatile unsigned int g_smp_test_done;
static volatile unsigned int g_smp_test_cpu_mask;
static volatile unsigned int g_smp_test_release;
static volatile unsigned int g_smp_test_counter;
static volatile int g_smp_test_error;
static volatile uint64_t g_smp_test_deadline;
static volatile unsigned int g_smp_test_ipi_mask;
static volatile unsigned int g_smp_test_ipi_calls;
static int g_smp_test_ipi_token;

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static uint64_t smp_test_counter(void)
{
  uint64_t value;
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (value));
  return value;
}

static uint64_t smp_test_frequency(void)
{
  uint64_t value;
  __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (value));
  return value;
}

static void smp_test_record_error(int error)
{
  irqstate_t flags = spin_lock_irqsave(&g_smp_test_lock);

  if (g_smp_test_error == 0)
    {
      g_smp_test_error = error;
    }

  spin_unlock_irqrestore(&g_smp_test_lock, flags);
}

static int smp_test_worker(int argc, char *argv[])
{
  struct timespec delay = { 0, 20000000 };
  unsigned int cpu = (unsigned int)this_cpu();
  unsigned int bit;
  unsigned int iteration;
  irqstate_t flags;

  (void)argc;
  (void)argv;

  if (cpu >= CONFIG_SMP_NCPUS)
    {
      smp_test_record_error(-EIO);
      return 0;
    }

  bit = 1u << cpu;
  flags = spin_lock_irqsave(&g_smp_test_lock);
  if ((g_smp_test_cpu_mask & bit) != 0)
    {
      if (g_smp_test_error == 0)
        {
          g_smp_test_error = -EIO;
        }
    }

  g_smp_test_cpu_mask |= bit;
  g_smp_test_arrived++;
  if (g_smp_test_arrived == CONFIG_SMP_NCPUS)
    {
      g_smp_test_release = 1;
    }

  spin_unlock_irqrestore(&g_smp_test_lock, flags);

  while (!g_smp_test_release)
    {
      if (smp_test_counter() >= g_smp_test_deadline)
        {
          smp_test_record_error(-ETIMEDOUT);
          goto out;
        }

      __asm__ volatile ("yield");
    }

  if (nanosleep(&delay, NULL) < 0)
    {
      smp_test_record_error(-EIO);
      goto out;
    }

  for (iteration = 0; iteration < SMP_TEST_ITERATIONS; iteration++)
    {
      flags = spin_lock_irqsave(&g_smp_test_lock);
      g_smp_test_counter++;
      spin_unlock_irqrestore(&g_smp_test_lock, flags);
    }

out:
  flags = spin_lock_irqsave(&g_smp_test_lock);
  g_smp_test_done |= bit;
  spin_unlock_irqrestore(&g_smp_test_lock, flags);
  return 0;
}

static int smp_test_ipi_handler(void *arg)
{
  unsigned int cpu = (unsigned int)this_cpu();
  irqstate_t flags;

  if (arg != &g_smp_test_ipi_token || cpu >= CONFIG_SMP_NCPUS)
    {
      return -EINVAL;
    }

  flags = spin_lock_irqsave(&g_smp_test_lock);
  g_smp_test_ipi_calls++;
  g_smp_test_ipi_mask |= 1u << cpu;
  spin_unlock_irqrestore(&g_smp_test_lock, flags);
  return 0;
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

int raspi4b_smp_selftest(struct raspi4b_smp_test_result_s *result)
{
  struct sched_param param;
  cpu_set_t cpuset;
  cpu_set_t ipi_cpus;
  uint64_t frequency = smp_test_frequency();
  uint64_t start;
  pid_t pids[CONFIG_SMP_NCPUS];
  unsigned int created = 0;
  unsigned int cpu;
  int ret = 0;

  if (result == NULL || frequency == 0)
    {
      return -EINVAL;
    }

  memset(result, 0, sizeof(*result));
  result->iterations = SMP_TEST_ITERATIONS;

  if (sched_getparam(0, &param) < 0)
    {
      return -errno;
    }

  if (param.sched_priority >= SCHED_PRIORITY_MAX)
    {
      return -ERANGE;
    }

  g_smp_test_arrived = 0;
  g_smp_test_done = 0;
  g_smp_test_cpu_mask = 0;
  g_smp_test_release = 0;
  g_smp_test_counter = 0;
  g_smp_test_error = 0;
  g_smp_test_ipi_mask = 0;
  g_smp_test_ipi_calls = 0;
  g_smp_test_deadline = smp_test_counter() + frequency * 2;

  sched_lock();
  for (cpu = 0; cpu < CONFIG_SMP_NCPUS; cpu++)
    {
      pids[cpu] = task_create("smp-test", param.sched_priority + 1,
                              8192, smp_test_worker, NULL);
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

      sched_unlock();
      return ret;
    }

  sched_unlock();

  start = smp_test_counter();
  while (g_smp_test_done != SMP_TEST_ALL_CPUS &&
         smp_test_counter() - start < frequency * 3)
    {
      sched_yield();
    }

  result->arrived = g_smp_test_arrived;
  result->cpu_mask = g_smp_test_cpu_mask;
  result->calls = 0;
  result->counter = g_smp_test_counter;
  result->error = g_smp_test_error;

  if (g_smp_test_done != SMP_TEST_ALL_CPUS)
    {
      for (cpu = 0; cpu < CONFIG_SMP_NCPUS; cpu++)
        {
          if ((g_smp_test_done & (1u << cpu)) == 0)
            {
              task_delete(pids[cpu]);
            }
        }

      return -ETIMEDOUT;
    }

  if (g_smp_test_error < 0 || result->arrived != CONFIG_SMP_NCPUS ||
      result->cpu_mask != SMP_TEST_ALL_CPUS ||
      result->counter != SMP_TEST_ITERATIONS * CONFIG_SMP_NCPUS ||
      g_smp_test_lock != SP_UNLOCKED)
    {
      return g_smp_test_error < 0 ? g_smp_test_error : -EIO;
    }

  CPU_ZERO(&ipi_cpus);
  for (cpu = 0; cpu < CONFIG_SMP_NCPUS; cpu++)
    {
      CPU_SET(cpu, &ipi_cpus);
    }

  ret = nxsched_smp_call(ipi_cpus, smp_test_ipi_handler,
                         &g_smp_test_ipi_token);
  result->ipi_calls = g_smp_test_ipi_calls;
  result->ipi_mask = g_smp_test_ipi_mask;
  if (ret < 0 || result->ipi_calls != CONFIG_SMP_NCPUS ||
      result->ipi_mask != SMP_TEST_ALL_CPUS)
    {
      return ret < 0 ? ret : -EIO;
    }

  return 0;
}
