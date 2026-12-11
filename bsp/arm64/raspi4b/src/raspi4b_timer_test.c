/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_timer_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/sched.h"
#include "sinxos/stdint.h"
#include "sinxos/time.h"

#if defined(CONFIG_SMP) || defined(CONFIG_SCHED_TICKLESS) || \
    defined(CONFIG_ALARM_ARCH) || defined(CONFIG_TIMER_ARCH) || \
    defined(CONFIG_SUPPRESS_INTERRUPTS) || defined(CONFIG_SUPPRESS_TIMER_INTS)
#  error "Timer self-test requires periodic interrupts on a single CPU"
#endif

static volatile int g_test_result;
static volatile uint64_t g_elapsed_cycles;

static uint64_t timer_counter(void)
{
  uint64_t value;
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (value));
  return value;
}

static uint64_t timer_frequency(void)
{
  uint64_t value;
  __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (value));
  return value;
}

static int timer_test_worker(int argc, char *argv[])
{
  const struct timespec delay = { 0, 300000000 };
  uint64_t start = timer_counter();
  int ret;

  (void)argc;
  (void)argv;

  ret = nanosleep(&delay, NULL);
  g_elapsed_cycles = timer_counter() - start;
  g_test_result = ret < 0 ? -errno : 0;
  return 0;
}

int raspi4b_timer_selftest(unsigned long long *elapsed_us)
{
  struct sched_param param;
  uint64_t frequency = timer_frequency();
  uint64_t start;
  int pid;

  if (frequency == 0 || frequency > UINT64_MAX / 3000000)
    {
      return -EINVAL;
    }

  if (sched_getparam(0, &param) < 0)
    {
      return -errno;
    }

  if (param.sched_priority >= SCHED_PRIORITY_MAX)
    {
      return -ERANGE;
    }

  g_test_result = -EINPROGRESS;
  g_elapsed_cycles = 0;
  start = timer_counter();
  pid = task_create("timer-test", param.sched_priority + 1, 4096,
                    timer_test_worker, NULL);
  if (pid < 0)
    {
      return -errno;
    }

  while (g_test_result == -EINPROGRESS &&
         timer_counter() - start < frequency * 3)
    {
      __asm__ volatile ("yield");
    }

  if (g_test_result == -EINPROGRESS)
    {
      int delete_ret;
      int delete_errno;

      sched_lock();
      if (g_test_result != -EINPROGRESS)
        {
          sched_unlock();
        }
      else
        {
          delete_ret = task_delete(pid);
          delete_errno = errno;
          sched_unlock();
          return delete_ret < 0 ? -delete_errno : -ETIMEDOUT;
        }
    }

  if (g_test_result < 0)
    {
      return g_test_result;
    }

  if (g_elapsed_cycles > frequency * 3)
    {
      return -ERANGE;
    }

  *elapsed_us = g_elapsed_cycles * 1000000 / frequency;
  return *elapsed_us >= 250000 && *elapsed_us <= 1500000 ? 0 : -ERANGE;
}
