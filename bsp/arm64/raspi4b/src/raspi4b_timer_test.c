/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_timer_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/libs/clock.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/libs/wdog.h"
#include "sinxos/limits.h"
#include "sinxos/sched.h"
#include "sinxos/signal.h"
#include "sinxos/stdint.h"
#include "sinxos/stdlib.h"
#include "sinxos/time.h"

#include "kernel/sched/sched.h"

#if defined(CONFIG_SMP) || defined(CONFIG_SCHED_TICKLESS) || \
    defined(CONFIG_ALARM_ARCH) || defined(CONFIG_TIMER_ARCH) || \
    defined(CONFIG_SUPPRESS_INTERRUPTS) || defined(CONFIG_SUPPRESS_TIMER_INTS)
#  error "Timer self-test requires periodic interrupts on a single CPU"
#endif

static volatile int g_test_result;
static volatile uint64_t g_elapsed_cycles;
static volatile unsigned int g_irq_dispatch_count;
static volatile int g_irq_dispatch_error;
static int g_irq_dispatch_token;
static struct tcb_s g_queue_nodes[66];
static struct wdog_s g_catchup_wdogs[3];
static volatile unsigned int g_catchup_count;
static volatile unsigned int g_catchup_order[3];
static volatile clock_t g_catchup_ticks[3];
static volatile int g_catchup_worker_started;
static volatile int g_catchup_worker_result;
static volatile clock_t g_catchup_worker_tick;
#ifdef CONFIG_BUILD_FLAT
static volatile unsigned int g_lifecycle_count;
static volatile int g_lifecycle_error;
static volatile int g_signal_ready;
static volatile int g_signal_done;
static volatile int g_signal_count;
static volatile int g_signal_error;
#endif
#if CONFIG_RR_INTERVAL == 0
static volatile unsigned int g_fifo_count;
static volatile char g_fifo_order[3];
static volatile int g_fifo_error;
#endif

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

static int irq_dispatch_test_handler(int irq, void *context, void *arg)
{
  if (irq != 7 || context == NULL || arg != &g_irq_dispatch_token ||
      !up_interrupt_context() || arch_get_exception_depth() != 1)
    {
      g_irq_dispatch_error = -EIO;
    }

  g_irq_dispatch_count++;
  return 0;
}

int raspi4b_irq_dispatch_selftest(void)
{
  uint64_t frequency = timer_frequency();
  uint64_t start;
  irqstate_t flags;
  int ret;

  if (frequency == 0 || irq_attach(-1, irq_dispatch_test_handler, NULL) !=
                        -EINVAL ||
      irq_attach(NR_IRQS, irq_dispatch_test_handler, NULL) != -EINVAL)
    {
      return -EINVAL;
    }

  g_irq_dispatch_count = 0;
  g_irq_dispatch_error = 0;
  ret = irq_attach(7, irq_dispatch_test_handler, &g_irq_dispatch_token);
  if (ret < 0)
    {
      return ret;
    }

  flags = up_irq_save();
  up_trigger_irq(7, 0);
  start = timer_counter();
  while (timer_counter() - start < frequency / 1000)
    {
      __asm__ volatile ("yield");
    }

  if (g_irq_dispatch_count != 0)
    {
      g_irq_dispatch_error = -EIO;
    }

  up_irq_restore(flags);
  start = timer_counter();
  while (g_irq_dispatch_count == 0 && timer_counter() - start < frequency)
    {
      __asm__ volatile ("yield");
    }

  if (g_irq_dispatch_count == 0)
    {
      return -ETIMEDOUT;
    }

  ret = g_irq_dispatch_count == 1 && arch_get_exception_depth() == 0 ?
        g_irq_dispatch_error : -EIO;
  if (irq_detach(7) < 0)
    {
      return -EIO;
    }

  return ret;
}

int raspi4b_irq_state_selftest(void)
{
  irqstate_t original;
  irqstate_t masked;
  irqstate_t inner;
  irqstate_t after_inner;
  irqstate_t after_outer;
  uint64_t frequency = timer_frequency();
  uint64_t start;
  uint64_t wait_cycles;
  clock_t before;
  clock_t blocked;

  if (frequency == 0 || frequency / TICK_PER_SEC == 0 ||
      frequency / TICK_PER_SEC > UINT64_MAX / 3)
    {
      return -EINVAL;
    }

  wait_cycles = frequency / TICK_PER_SEC * 3;
  original = up_irq_save();
  masked = irqstate();
  inner = up_irq_save();
  before = clock_systime_ticks();
  start = timer_counter();
  while (timer_counter() - start < wait_cycles)
    {
      __asm__ volatile ("yield");
    }

  up_irq_restore(inner);
  after_inner = irqstate();
  start = timer_counter();
  while (timer_counter() - start < wait_cycles)
    {
      __asm__ volatile ("yield");
    }

  blocked = clock_systime_ticks();
  up_irq_restore(original);
  after_outer = irqstate();

  if ((original & DAIF_IRQ_BIT) != 0 ||
      (masked & IRQ_SPSR_MASK) != IRQ_SPSR_MASK ||
      inner != masked || after_inner != masked || after_outer != original ||
      before != blocked)
    {
      return -EIO;
    }

  start = timer_counter();
  while (clock_systime_ticks() == before &&
         timer_counter() - start < frequency)
    {
      __asm__ volatile ("yield");
    }

  if (clock_systime_ticks() == before)
    {
      return -ETIMEDOUT;
    }

  original = up_irq_save();
  masked = irqstate();
  inner = up_irq_enable();
  after_inner = irqstate();
  up_irq_restore(original);
  after_outer = irqstate();
  if (inner != masked || after_inner != (original & ~IRQ_SPSR_MASK) ||
      after_outer != original)
    {
      return -EIO;
    }

  inner = up_irq_enable();
  after_inner = irqstate();
  up_irq_restore(original);
  after_outer = irqstate();
  return inner == original && after_inner == (original & ~IRQ_SPSR_MASK) &&
         after_outer == original ? 0 : -EIO;
}

static void catchup_callback(wdparm_t arg)
{
  unsigned int index = g_catchup_count;

  if (index < 3)
    {
      g_catchup_order[index] = (unsigned int)arg;
      g_catchup_ticks[index] = clock_systime_ticks();
    }

  g_catchup_count = index + 1;
}

static int catchup_test_worker(int argc, char *argv[])
{
  const struct timespec delay = {0, 10000000};
  int ret;

  (void)argc;
  (void)argv;
  g_catchup_worker_started = 1;
  ret = nanosleep(&delay, NULL);
  g_catchup_worker_tick = clock_systime_ticks();
  g_catchup_worker_result = ret < 0 ? -errno : 0;
  return 0;
}

int raspi4b_timer_catchup_selftest(unsigned long long *elapsed_ticks,
                                  unsigned long long *wake_ticks)
{
  static const sclock_t delays[] = {2, 4, 6};
  struct sched_param param;
  uint64_t frequency = timer_frequency();
  uint64_t start;
  uint64_t blocked_cycles;
  clock_t initial_ticks;
  clock_t final_ticks;
  irqstate_t flags;
  unsigned int i;
  int pid;
  int ret = 0;

  *wake_ticks = 0;
  if (frequency == 0 || frequency > UINT64_MAX / 25 ||
      frequency / TICK_PER_SEC == 0)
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

  g_catchup_worker_result = -EINPROGRESS;
  g_catchup_worker_started = 0;
  g_catchup_worker_tick = 0;
  pid = task_create("catchup-test", param.sched_priority + 1, 4096,
                    catchup_test_worker, NULL);
  if (pid < 0)
    {
      return -errno;
    }

  blocked_cycles = frequency / TICK_PER_SEC * 25;
  flags = enter_critical_section();
  g_catchup_count = 0;
  initial_ticks = clock_systime_ticks();
  if (!g_catchup_worker_started ||
      g_catchup_worker_result != -EINPROGRESS)
    {
      ret = -ERANGE;
    }

  for (i = 0; ret == 0 && i < 3; i++)
    {
      ret = wd_start(&g_catchup_wdogs[i], delays[i], catchup_callback, i);
      if (ret < 0)
        {
          break;
        }
    }

  if (ret == 0)
    {
      start = timer_counter();
      while (timer_counter() - start < blocked_cycles)
        {
          __asm__ volatile ("yield");
        }
    }

  leave_critical_section(flags);

  if (ret == 0)
    {
      start = timer_counter();
      while ((g_catchup_count < 3 ||
              g_catchup_worker_result == -EINPROGRESS) &&
             timer_counter() - start < frequency * 3)
        {
          __asm__ volatile ("yield");
        }
    }

  flags = enter_critical_section();
  final_ticks = clock_systime_ticks();
  for (i = 0; i < 3; i++)
    {
      if (WDOG_ISACTIVE(&g_catchup_wdogs[i]))
        {
          int cancel_ret = wd_cancel_irq(&g_catchup_wdogs[i]);
          if (cancel_ret < 0)
            {
              ret = cancel_ret;
            }
        }
    }

  if (ret == 0 && g_catchup_count != 3)
    {
      ret = g_catchup_count < 3 ? -ETIMEDOUT : -EIO;
    }

  if (ret == 0 && g_catchup_worker_result != 0)
    {
      ret = g_catchup_worker_result == -EINPROGRESS ?
            -ETIMEDOUT : g_catchup_worker_result;
    }

  if (ret == 0 &&
      (clock_t)(g_catchup_worker_tick - initial_ticks) < 20)
    {
      ret = -ERANGE;
    }

  if (ret == 0)
    {
      *wake_ticks = (clock_t)(g_catchup_worker_tick - initial_ticks);
    }

  for (i = 0; ret == 0 && i < 3; i++)
    {
      if (g_catchup_order[i] != i ||
          (clock_t)(g_catchup_ticks[i] - initial_ticks) !=
          (clock_t)(delays[i] + 1))
        {
          ret = -EIO;
        }
    }

  *elapsed_ticks = (clock_t)(final_ticks - initial_ticks);
  if (ret == 0 && *elapsed_ticks < 20)
    {
      ret = -ERANGE;
    }

  leave_critical_section(flags);
  if (g_catchup_worker_result == -EINPROGRESS)
    {
      int delete_ret;
      int delete_errno;

      sched_lock();
      if (g_catchup_worker_result != -EINPROGRESS)
        {
          sched_unlock();
        }
      else
        {
          delete_ret = task_delete(pid);
          delete_errno = errno;
          sched_unlock();
          if (delete_ret < 0)
            {
              return -delete_errno;
            }
        }
    }

  return ret;
}

int raspi4b_sched_queue_selftest(unsigned long long *elapsed_ticks)
{
  static const uint8_t priorities[] = {100, 40, 100, 120, 40, 80};
  static const uint8_t order[] = {3, 0, 2, 5, 1, 4};
  dq_queue_t queue = {0};
  struct tcb_s *current;
  struct tcb_s *previous = NULL;
  uint64_t start;
  unsigned int i;
  unsigned int j;

  for (i = 0; i < sizeof(priorities); i++)
    {
      bool head_changed;

      g_queue_nodes[i].sched_priority = priorities[i];
      head_changed = nxsched_add_prioritized(&g_queue_nodes[i], &queue);
      if (head_changed != (i == 0 || i == 3))
        {
          return -EIO;
        }
    }

  current = (struct tcb_s *)queue.head;
  for (i = 0; i < sizeof(order); i++)
    {
      if (current != &g_queue_nodes[order[i]] ||
          current->blink != previous)
        {
          return -EIO;
        }

      previous = current;
      current = current->flink;
    }

  if (current != NULL || queue.tail != (dq_entry_t *)previous)
    {
      return -EIO;
    }

  queue.head = NULL;
  queue.tail = NULL;
  for (i = 0; i < 64; i++)
    {
      bool should_change_head = queue.head == NULL ||
        (uint8_t)(10 + (i * 73 + 17) % 17) >
        ((struct tcb_s *)queue.head)->sched_priority;

      g_queue_nodes[i].sched_priority = 10 + (i * 73 + 17) % 17;
      if (nxsched_add_prioritized(&g_queue_nodes[i], &queue) !=
          should_change_head)
        {
          return -EIO;
        }

      current = (struct tcb_s *)queue.head;
      previous = NULL;
      for (j = 0; j <= i; j++)
        {
          if (current == NULL || current->blink != previous ||
              (previous != NULL &&
               (previous->sched_priority < current->sched_priority ||
                (previous->sched_priority == current->sched_priority &&
                 previous > current))))
            {
              return -EIO;
            }

          previous = current;
          current = current->flink;
        }

      if (current != NULL || queue.tail != (dq_entry_t *)previous)
        {
          return -EIO;
        }
    }

  queue.head = NULL;
  queue.tail = NULL;
  for (i = 0; i < 64; i++)
    {
      g_queue_nodes[i].sched_priority = 100;
      nxsched_add_prioritized(&g_queue_nodes[i], &queue);
    }

  g_queue_nodes[64].sched_priority = SCHED_PRIORITY_IDLE;
  dq_addlast((dq_entry_t *)&g_queue_nodes[64], &queue);
  g_queue_nodes[65].sched_priority = 100;
  start = timer_counter();
  for (i = 0; i < 100000; i++)
    {
      if (nxsched_add_prioritized(&g_queue_nodes[65], &queue) ||
          g_queue_nodes[65].blink != &g_queue_nodes[63] ||
          g_queue_nodes[65].flink != &g_queue_nodes[64])
        {
          return -EIO;
        }

      dq_rem((dq_entry_t *)&g_queue_nodes[65], &queue);
    }

  *elapsed_ticks = timer_counter() - start;
  return 0;
}

#if CONFIG_RR_INTERVAL == 0
static int fifo_test_worker(int argc, char *argv[])
{
  unsigned int index = g_fifo_count;

  if (argc != 2 || argv[1] == NULL || index >= 3)
    {
      g_fifo_error = -EINVAL;
      return 0;
    }

  g_fifo_order[index] = argv[1][0];
  g_fifo_count = index + 1;
  return 0;
}
#endif

int raspi4b_sched_fifo_selftest(void)
{
#if CONFIG_RR_INTERVAL != 0
  return -ENOTSUP;
#else
  static char *const names[] = {"1", "2", "3"};
  struct sched_param param;
  char *args[2] = {NULL, NULL};
  int pids[3];
  unsigned int created = 0;
  unsigned int i;
  int ret = 0;

  if (sched_getparam(0, &param) < 0)
    {
      return -errno;
    }

  if (param.sched_priority >= SCHED_PRIORITY_MAX)
    {
      return -ERANGE;
    }

  g_fifo_count = 0;
  g_fifo_error = 0;
  sched_lock();
  for (i = 0; i < 3; i++)
    {
      args[0] = names[i];
      pids[i] = task_create("fifo-test", param.sched_priority + 1, 4096,
                            fifo_test_worker, args);
      if (pids[i] < 0)
        {
          ret = -errno;
          break;
        }

      created++;
    }

  if (ret < 0)
    {
      for (i = 0; i < created; i++)
        {
          if (task_delete(pids[i]) < 0)
            {
              ret = -errno;
            }
        }

      sched_unlock();
      return ret;
    }

  if (g_fifo_count != 0)
    {
      ret = -EIO;
    }

  sched_unlock();
  if (ret < 0)
    {
      return ret;
    }

  if (g_fifo_error != 0)
    {
      return g_fifo_error;
    }

  if (g_fifo_count != 3 ||
      g_fifo_order[0] != '1' || g_fifo_order[1] != '2' ||
      g_fifo_order[2] != '3')
    {
      return -EIO;
    }

  return 0;
#endif
}

#ifdef CONFIG_BUILD_FLAT
static void signal_test_handler(int signo)
{
  struct timespec delay = {0, 20000000};

  if (signo != SIGUSR1)
    {
      g_signal_error = -EINVAL;
    }
  else if (arch_get_exception_depth() != 0)
    {
      g_signal_error = -ERANGE;
    }

  if (g_signal_count == 0 &&
      (nanosleep(&delay, NULL) != 0 || arch_get_exception_depth() != 0))
    {
      g_signal_error = -EIO;
    }

  g_signal_count++;
}

static int signal_test_worker(int argc, char *argv[])
{
  struct sigaction_s action = {0};
  struct timespec delay = {2, 0};
  struct timespec deadline;
  struct timespec remaining;
  sigset_t waitset;
  uint64_t start;
  uint64_t frequency = timer_frequency();
  int i;
  int ret;

  (void)argc;
  (void)argv;
  action.sa_handler = signal_test_handler;
  if (sigemptyset(&action.sa_mask) < 0 ||
      sigaction(SIGUSR1, &action, NULL) < 0)
    {
      g_signal_error = -errno;
      g_signal_done = 1;
      return 0;
    }

  action.sa_handler = SIG_IGN;
  if (sigaction(SIGUSR2, &action, NULL) < 0)
    {
      g_signal_error = -errno;
      g_signal_done = 1;
      return 0;
    }

  for (i = 0; i < 3; i++)
    {
      if (i == 2)
        {
          if (clock_gettime(CLOCK_MONOTONIC, &deadline) < 0)
            {
              g_signal_error = -errno;
              break;
            }

          deadline.tv_sec += 2;
        }

      g_signal_ready = i + 1;
      start = timer_counter();
      remaining.tv_sec = -1;
      remaining.tv_nsec = -1;
      if (i == 0)
        {
          ret = nanosleep(&delay, &remaining);
          if (ret != -1 || errno != EINTR)
            {
              g_signal_error = -EIO;
            }
        }
      else
        {
          ret = clock_nanosleep(CLOCK_MONOTONIC,
                                i == 2 ? TIMER_ABSTIME : 0,
                                i == 2 ? &deadline : &delay, &remaining);
          if (ret != EINTR)
            {
              g_signal_error = -EIO;
            }
        }

      if (g_signal_error != 0)
        {
          break;
        }

      if (g_signal_count != i + 1 ||
          arch_get_exception_depth() != 0 ||
          (i == 2 && (remaining.tv_sec != -1 || remaining.tv_nsec != -1)) ||
          (i != 2 &&
           (remaining.tv_sec < 0 || remaining.tv_nsec < 0 ||
            remaining.tv_nsec >= 1000000000 ||
            (remaining.tv_sec == 0 && remaining.tv_nsec == 0) ||
            remaining.tv_sec > delay.tv_sec ||
            (remaining.tv_sec == delay.tv_sec && remaining.tv_nsec != 0))) ||
          timer_counter() - start >= frequency * 2)
        {
          g_signal_error = -EIO;
          break;
        }
    }

  if (g_signal_error == 0)
    {
      delay.tv_sec = 0;
      delay.tv_nsec = 200000000;
      g_signal_ready = 4;
      start = timer_counter();
      ret = nanosleep(&delay, NULL);
      if (ret != 0 || g_signal_count != 3 ||
          timer_counter() - start < frequency * 18 / 100)
        {
          g_signal_error = -EIO;
        }
    }

  if (g_signal_error == 0)
    {
      delay.tv_sec = 2;
      delay.tv_nsec = 0;
      if (sigemptyset(&waitset) < 0 ||
          sigaddset(&waitset, SIGUSR1) < 0 ||
          sigprocmask(SIG_BLOCK, &waitset, NULL) < 0)
        {
          g_signal_error = -errno;
        }
      else
        {
          g_signal_ready = 5;
          ret = sigtimedwait(&waitset, NULL, &delay);
          if (ret != SIGUSR1 || g_signal_count != 3)
            {
              g_signal_error = -EIO;
            }

          if (sigprocmask(SIG_UNBLOCK, &waitset, NULL) < 0)
            {
              g_signal_error = -errno;
            }
        }
    }

  g_signal_done = 1;
  return 0;
}

int raspi4b_signal_selftest(void)
{
  struct sched_param param;
  struct timespec zero = {0, 0};
  struct timespec delay = {0, 20000000};
  struct timespec invalid = {0, 1000000000};
  sigset_t empty;
  uint64_t start;
  uint64_t frequency = timer_frequency();
  int i;
  int pid;

  if (frequency == 0 || sched_getparam(0, &param) < 0)
    {
      return -EIO;
    }

  if (param.sched_priority >= SCHED_PRIORITY_MAX)
    {
      return -ERANGE;
    }

  if (nanosleep(&invalid, NULL) != -1 || errno != EINVAL ||
      clock_nanosleep(CLOCK_MONOTONIC, 0, &invalid, NULL) != EINVAL ||
      nanosleep(&zero, NULL) != 0 ||
      clock_nanosleep(CLOCK_MONOTONIC, 0, &delay, NULL) != 0 ||
      sigemptyset(&empty) < 0 ||
      sigtimedwait(&empty, NULL, &delay) != -1 || errno != EAGAIN)
    {
      return -EIO;
    }

  g_signal_ready = 0;
  g_signal_done = 0;
  g_signal_count = 0;
  g_signal_error = 0;
  pid = task_create("signal-test", param.sched_priority + 1, 8192,
                    signal_test_worker, NULL);
  if (pid < 0)
    {
      return -errno;
    }

  for (i = 0; i < 5; i++)
    {
      start = timer_counter();
      while (g_signal_ready != i + 1 && !g_signal_done &&
             timer_counter() - start < frequency * 3)
        {
          __asm__ volatile ("yield");
        }

      if (g_signal_ready != i + 1 || g_signal_done)
        {
          if (!g_signal_done && task_delete(pid) < 0)
            {
              return -errno;
            }

          return g_signal_error != 0 ? g_signal_error : -EIO;
        }

      if (kill(pid, i == 3 ? SIGUSR2 : SIGUSR1) < 0)
        {
          int error = -errno;
          if (task_delete(pid) < 0)
            {
              return -errno;
            }

          return error;
        }
    }

  start = timer_counter();
  while (!g_signal_done && timer_counter() - start < frequency * 3)
    {
      __asm__ volatile ("yield");
    }

  if (!g_signal_done)
    {
      if (task_delete(pid) < 0)
        {
          return -errno;
        }

      return -ETIMEDOUT;
    }

  return g_signal_error;
}

static int lifecycle_test_worker(int argc, char *argv[])
{
  (void)argc;
  (void)argv;
  if (arch_get_exception_depth() != 0)
    {
      g_lifecycle_error = -EIO;
    }

  g_lifecycle_count++;
  return 0;
}

#  ifdef CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP
int raspi4b_heap_alignment_selftest(void)
{
  static const size_t invalid[] = {3, 0, sizeof(void *) / 2};
  unsigned int i;
  int sentinel;
  int ret;
  int error;
  void *memory;

  for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
    {
      memory = &sentinel;
      errno = EINTR;
      ret = posix_memalign(&memory, invalid[i], 32);
      error = errno;
      if (ret == 0)
        {
          free(memory);
          return -EIO;
        }

      if (ret != EINVAL || memory != &sentinel || error != EINTR)
        {
          return -EIO;
        }
    }

  memory = &sentinel;
  errno = EINTR;
  ret = posix_memalign(&memory, 64, SIZE_MAX);
  error = errno;
  if (ret == 0)
    {
      free(memory);
      return -EIO;
    }

  if (ret != ENOMEM || memory != &sentinel || error != EINTR)
    {
      return -EIO;
    }

  errno = EINTR;
  ret = posix_memalign(&memory, 64, 129);
  error = errno;
  if (ret != 0)
    {
      return -ret;
    }

  if (memory == NULL || ((uintptr_t)memory & 63) != 0 || error != EINTR)
    {
      free(memory);
      return -EIO;
    }

  ((uint8_t *)memory)[0] = 0x5a;
  ((uint8_t *)memory)[128] = 0xa5;
  free(memory);

  memory = kmm_memalign(0, 32);
  if (memory != NULL)
    {
      kmm_free(memory);
      return -EIO;
    }

  return 0;
}

int raspi4b_user_stack_selftest(int *stack_result,
                                unsigned long long *stack_size)
{
  static uint8_t buffer[64] __attribute__((aligned(16)));
  struct tcb_s tcb = {0};
  void *stack;
  size_t allocated_size;
  int ret;

  ret = up_use_stack(&tcb, buffer + 1, 1);
  *stack_result = ret;
  *stack_size = tcb.adj_stack_size;
  if (ret != -EINVAL || tcb.stack_alloc_ptr != NULL)
    {
      return -EIO;
    }

  ret = up_use_stack(&tcb, NULL, sizeof(buffer));
  if (ret != -EINVAL || tcb.stack_alloc_ptr != NULL)
    {
      return -EIO;
    }

  ret = up_use_stack(&tcb, buffer, 0);
  if (ret != -EINVAL || tcb.stack_alloc_ptr != NULL)
    {
      return -EIO;
    }

  ret = up_use_stack(&tcb, buffer, SIZE_MAX);
  if (ret != -EOVERFLOW || tcb.stack_alloc_ptr != NULL)
    {
      return -EIO;
    }

  ret = up_create_stack(&tcb, 4096, TCB_FLAG_TTYPE_TASK);
  if (ret < 0)
    {
      return ret;
    }

  stack = tcb.stack_alloc_ptr;
  allocated_size = tcb.adj_stack_size;
  ret = up_use_stack(&tcb, buffer + 1, 1);
  if (ret != -EINVAL || tcb.stack_alloc_ptr != stack ||
      tcb.adj_stack_size != allocated_size)
    {
      if (tcb.stack_alloc_ptr != NULL)
        {
          up_release_stack(&tcb, TCB_FLAG_TTYPE_TASK);
        }

      return -EIO;
    }

  ret = up_use_stack(&tcb, buffer, SIZE_MAX);
  if (ret != -EOVERFLOW || tcb.stack_alloc_ptr != stack ||
      tcb.adj_stack_size != allocated_size)
    {
      if (tcb.stack_alloc_ptr != NULL)
        {
          up_release_stack(&tcb, TCB_FLAG_TTYPE_TASK);
        }

      return -EIO;
    }

  up_release_stack(&tcb, TCB_FLAG_TTYPE_TASK);
  ret = up_use_stack(&tcb, buffer, sizeof(buffer) - 1);
  if (ret != 0 || tcb.stack_alloc_ptr != buffer ||
      tcb.adj_stack_size != sizeof(buffer) - 16 ||
      (tcb.flags & TCB_FLAG_FREE_STACK) != 0)
    {
      return -EIO;
    }

  ret = up_use_stack(&tcb, buffer + 1, 31);
  if (ret != 0 || tcb.stack_alloc_ptr != buffer + 1 ||
      tcb.adj_stack_size != 31 ||
      (tcb.flags & TCB_FLAG_FREE_STACK) != 0)
    {
      return -EIO;
    }

  if (up_stack_frame(&tcb, SIZE_MAX) != NULL ||
      tcb.stack_base_ptr != buffer + 1 || tcb.adj_stack_size != 31)
    {
      return -EIO;
    }

  if (up_stack_frame(&tcb, SIZE_MAX - 1) != NULL ||
      up_stack_frame(&tcb, 32) != NULL ||
      tcb.stack_base_ptr != buffer + 1 || tcb.adj_stack_size != 31)
    {
      return -EIO;
    }

  if (up_stack_frame(&tcb, 16) != buffer + 1 ||
      tcb.stack_base_ptr != buffer + 17 || tcb.adj_stack_size != 15)
    {
      return -EIO;
    }

  return 0;
}

int raspi4b_task_stack_overflow_selftest(int *stack_result,
                                         unsigned long long *stack_size)
{
  struct tcb_s tcb = {0};
  void *stack;
  size_t allocated_size;
  int ret = up_create_stack(&tcb, SIZE_MAX, TCB_FLAG_TTYPE_TASK);

  *stack_result = ret;
  *stack_size = tcb.adj_stack_size;
  if (ret == 0)
    {
      up_release_stack(&tcb, TCB_FLAG_TTYPE_TASK);
      return -EIO;
    }

  if (ret != -EOVERFLOW)
    {
      return -EIO;
    }

  ret = up_create_stack(&tcb, SIZE_MAX - 1, TCB_FLAG_TTYPE_TASK);
  if (ret == 0)
    {
      up_release_stack(&tcb, TCB_FLAG_TTYPE_TASK);
      return -EIO;
    }

  if (ret != -EOVERFLOW)
    {
      return -EIO;
    }

  ret = up_create_stack(&tcb, SIZE_MAX - 15, TCB_FLAG_TTYPE_TASK);
  if (ret == 0)
    {
      up_release_stack(&tcb, TCB_FLAG_TTYPE_TASK);
      return -EIO;
    }

  if (ret != -ENOMEM)
    {
      return -EIO;
    }

  ret = up_create_stack(&tcb, 4096, TCB_FLAG_TTYPE_TASK);
  if (ret < 0)
    {
      return ret;
    }

  stack = tcb.stack_alloc_ptr;
  allocated_size = tcb.adj_stack_size;
  ret = up_create_stack(&tcb, SIZE_MAX, TCB_FLAG_TTYPE_TASK);
  if (ret != -EOVERFLOW || tcb.stack_alloc_ptr != stack ||
      tcb.adj_stack_size != allocated_size)
    {
      if (tcb.stack_alloc_ptr != NULL)
        {
          up_release_stack(&tcb, TCB_FLAG_TTYPE_TASK);
        }

      return -EIO;
    }

  up_release_stack(&tcb, TCB_FLAG_TTYPE_TASK);
  return 0;
}

int raspi4b_task_alloc_failure_selftest(int *observed_errno,
                                        int *used_before, int *used_after)
{
  struct mallinfo info = kmm_mallinfo();
  struct sched_param param;
  unsigned int i;

  if (info.arena <= 0 || info.arena >= INT_MAX - 4096)
    {
      return -ERANGE;
    }

  if (sched_getparam(0, &param) < 0)
    {
      return -errno;
    }

  if (param.sched_priority >= SCHED_PRIORITY_MAX)
    {
      return -ERANGE;
    }

  for (i = 0; i < 33; i++)
    {
      int pid;

      errno = 0;
      pid = task_create("alloc-fail-test", param.sched_priority + 1, INT_MAX,
                        lifecycle_test_worker, NULL);
      *observed_errno = errno;
      if (pid >= 0 || *observed_errno != ENOMEM)
        {
          return -EIO;
        }

      if (i == 16)
        {
          *used_before = kmm_mallinfo().uordblks;
        }
    }

  *used_after = kmm_mallinfo().uordblks;
  return *used_after <= *used_before ? 0 : -EIO;
}

int raspi4b_task_args_failure_selftest(int *observed_errno,
                                       int *used_before, int *used_after)
{
  static char name[8192];
  struct sched_param param;
  dq_entry_t *head;
  dq_entry_t *tail;
  irqstate_t flags;
  unsigned int i;
  unsigned int attempt;
  unsigned int task_count = 0;
  unsigned int count;
  unsigned int completed;
  char *args[] = {name, NULL};
  int hash_ndx;
  int pid;

  if (sched_getparam(0, &param) < 0)
    {
      return -errno;
    }

  if (param.sched_priority >= SCHED_PRIORITY_MAX)
    {
      return -ERANGE;
    }

  for (i = 0; i < sizeof(name) - 1; i++)
    {
      name[i] = 'n';
    }

  flags = enter_critical_section();
  head = list_inactivetasks()->head;
  tail = list_inactivetasks()->tail;
  for (hash_ndx = 0; hash_ndx < g_npidhash; hash_ndx++)
    {
      if (g_pidhash[hash_ndx] != NULL)
        {
          task_count++;
        }
    }

  leave_critical_section(flags);

  for (attempt = 0; attempt < 33; attempt++)
    {
      errno = 0;
      pid = task_create(attempt % 2 == 0 ? name : "args-fail-test",
                        param.sched_priority + 1, 4096,
                        lifecycle_test_worker, attempt % 2 == 0 ? NULL : args);
      *observed_errno = errno;
      if (pid >= 0 ||
          *observed_errno != (attempt % 2 == 0 ? ENOMEM : ENAMETOOLONG))
        {
          return -EIO;
        }

      flags = enter_critical_section();
      count = 0;
      for (hash_ndx = 0; hash_ndx < g_npidhash; hash_ndx++)
        {
          if (g_pidhash[hash_ndx] != NULL)
            {
              count++;
            }
        }

      if (head != list_inactivetasks()->head ||
          tail != list_inactivetasks()->tail || count != task_count)
        {
          leave_critical_section(flags);
          return -EIO;
        }

      leave_critical_section(flags);

      completed = g_lifecycle_count;
      if (task_create("args-recovery", param.sched_priority + 1, 4096,
                      lifecycle_test_worker, NULL) < 0)
        {
          return -errno;
        }

      if (g_lifecycle_count != completed + 1)
        {
          return -EIO;
        }

      if (attempt == 16)
        {
          *used_before = kmm_mallinfo().uordblks;
        }
    }

  *used_after = kmm_mallinfo().uordblks;
  return *used_after <= *used_before ? 0 : -EIO;
}

int raspi4b_task_input_selftest(void)
{
  static const int priorities[] =
    {
      -1, SCHED_PRIORITY_IDLE, SCHED_PRIORITY_MAX + 1,
      SCHED_PRIORITY_MAX + 2, INT_MAX
    };
  unsigned int i;

  for (i = 0; i < sizeof(priorities) / sizeof(priorities[0]); i++)
    {
      int pid;
      int error;

      sched_lock();
      errno = 0;
      pid = task_create("invalid-priority", priorities[i], 4096,
                        lifecycle_test_worker, NULL);
      error = errno;
      if (pid >= 0)
        {
          int ret = task_delete(pid);
          error = errno;
          sched_unlock();
          return ret < 0 ? -error : -EIO;
        }

      sched_unlock();
      if (error != EINVAL)
        {
          return -EIO;
        }
    }

  return 0;
}
#  endif
#endif

int raspi4b_task_lifecycle_selftest(int *used_before, int *used_after)
{
#ifndef CONFIG_BUILD_FLAT
  (void)used_before;
  (void)used_after;
  return -ENOTSUP;
#else
  struct sched_param param;
  unsigned int i;

  if (sched_getparam(0, &param) < 0)
    {
      return -errno;
    }

  if (param.sched_priority >= SCHED_PRIORITY_MAX)
    {
      return -ERANGE;
    }

  g_lifecycle_count = 0;
  g_lifecycle_error = 0;
  for (i = 0; i < 132; i++)
    {
      if (task_create("lifecycle-test", param.sched_priority + 1, 4096,
                      lifecycle_test_worker, NULL) < 0)
        {
          return -errno;
        }

      if (g_lifecycle_count != i + 1 || g_lifecycle_error != 0)
        {
          return -EIO;
        }

      if (i == 67)
        {
          *used_before = kmm_mallinfo().uordblks;
        }
    }

  *used_after = kmm_mallinfo().uordblks;
  return *used_after <= *used_before ? 0 : -EIO;
#endif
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
