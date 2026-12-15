/* SPDX-License-Identifier: Apache-2.0 */

#include "sinxos/stdio.h"
#include "sinxos/arch/arch.h"
#include "kernel/sched/sched.h"
#include "kernel/wdog/wdog.h"
#include "kernel/clock/clock.h"

static unsigned int g_locks;
static unsigned int g_steps;
static unsigned int g_callbacks;
static clock_t g_observed[4];
static struct wdog_s g_wdog;
struct list_node g_wdactivelist;
volatile clock_t g_system_ticks;

static inline irqstate_t test_lock(void)
{
  return g_locks++;
}

static inline void test_unlock(irqstate_t flags)
{
  if (--g_locks != flags)
    {
      __builtin_trap();
    }
}

#undef enter_critical_section
#undef leave_critical_section
#define enter_critical_section() test_lock()
#define leave_critical_section(flags) test_unlock(flags)

#include "kernel/sched/sched_processtimer.c"

#define CHECK(c) do { if (!(c)) { \
  printf("Tick test failed at %d: %s\n", __LINE__, #c); return 1; \
} } while (0)

clock_t clock_systime_ticks(void)
{
  return g_system_ticks;
}

void clock_timer(void)
{
  g_steps++;
  g_system_ticks++;
}

#ifdef CONFIG_SYSTEMTICK_HOOK
static unsigned int g_hooks;
void board_timerhook(void)
{
  g_hooks++;
}
#endif

void wd_timer(clock_t now)
{
  if (!list_is_empty(&g_wdactivelist) &&
      clock_compare(g_wdog.expired, now))
    {
      list_delete(&g_wdog.node);
      if (g_callbacks >= 4)
        {
          __builtin_trap();
        }

      g_observed[g_callbacks++] = now;
      if (g_callbacks == 1)
        {
          g_wdog.expired = now + 3;
          list_add_tail(&g_wdactivelist, &g_wdog.node);
        }
    }
}

int main(void)
{
  list_initialize(&g_wdactivelist);
  nxsched_process_ticks(0);
  CHECK(g_system_ticks == 0 && g_steps == 0 && g_locks == 0);
  nxsched_process_ticks(1);
  CHECK(g_system_ticks == 1 && g_steps == 1 && g_locks == 0);
  g_system_ticks = 0;
  g_steps = 0;
#ifdef CONFIG_SYSTEMTICK_HOOK
  g_hooks = 0;
#endif
  nxsched_process_ticks(1000);
  CHECK(g_system_ticks == 1000);
#ifdef TEST_SINGLE_TICKS
  CHECK(g_steps == 1000);
#else
  CHECK(g_steps == 0);
#endif
#ifdef CONFIG_SYSTEMTICK_HOOK
  CHECK(g_steps == 1000 && g_hooks == 1000);
#endif

  g_steps = 0;
  g_system_ticks = 0;
  g_wdog.expired = 3;
  list_add_tail(&g_wdactivelist, &g_wdog.node);
  nxsched_process_ticks(25);
  CHECK(g_system_ticks == 25 && g_callbacks == 2);
  CHECK(g_observed[0] == 3 && g_observed[1] == 6);
#ifndef TEST_SINGLE_TICKS
  CHECK(g_steps == 2);
#endif

  g_callbacks = 0;
  g_system_ticks = 0;
  g_wdog.expired = 25;
  list_add_tail(&g_wdactivelist, &g_wdog.node);
  nxsched_process_ticks(24);
  CHECK(g_system_ticks == 24 && g_callbacks == 0);
  nxsched_process_ticks(1);
  CHECK(g_system_ticks == 25 && g_callbacks == 1 && g_observed[0] == 25);
  list_delete(&g_wdog.node);

  g_callbacks = 0;
  g_system_ticks = (clock_t)-4;
  g_wdog.expired = 1;
  list_add_tail(&g_wdactivelist, &g_wdog.node);
  nxsched_process_ticks(10);
  CHECK(g_system_ticks == 6 && g_callbacks == 2);
  CHECK(g_observed[0] == 1 && g_observed[1] == 4);

  g_callbacks = 0;
  g_system_ticks = 20;
  g_wdog.expired = 19;
  list_add_tail(&g_wdactivelist, &g_wdog.node);
  nxsched_process_ticks(1);
  CHECK(g_callbacks == 1 && g_observed[0] == 21);
  list_delete(&g_wdog.node);
  CHECK(g_locks == 0);
#ifndef TEST_SINGLE_TICKS
  g_steps = 0;
  g_system_ticks = 0;
  nxsched_process_ticks((uint64_t)UINT32_MAX + 10);
  CHECK(g_system_ticks == (clock_t)((uint64_t)UINT32_MAX + 10));
  CHECK(g_steps == 2);
#endif
  printf("Periodic tick tests passed.\n");
  return 0;
}
