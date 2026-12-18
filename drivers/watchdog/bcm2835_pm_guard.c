/****************************************************************************
 * drivers/watchdog/bcm2835_pm_guard.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/sched.h"
#include "sinxos/string.h"
#include "bcm2835_pm_guard_internal.h"

#define PM_GUARD_MARGIN_TICKS 66u /* Slightly more than 1 ms at 65536 Hz. */

static struct
{
  struct bcm2835_pm_wdt_s hardware;
  struct
  {
    const struct bcm2835_pm_wdt_s *key;
    uint64_t deadline;
    unsigned int seconds;
  } lease[BCM2835_PM_GUARD_CLIENTS];
  uint64_t frequency;
  uint64_t last;
  uint32_t programmed;
  int error;
  bool bound;
  bool clocked;
  bool fault;
  bool terminal;
} g_guard;
static mutex_t g_guard_lock = NXMUTEX_INITIALIZER;
static irqstate_t g_raw_flags;
static bool g_emergency;
static struct
{
  const struct bcm2835_pm_wdt_s *key;
  uint64_t deadline;
  unsigned int seconds;
  int index;
} g_removed;
static void emergency_rearm(void);

static int normal(int ret) { return ret > 0 ? -EIO : ret; }
static int fail(int ret)
{
  if (!g_guard.error) { g_guard.error = normal(ret); }
  g_guard.fault = true;
  return normal(ret);
}
static int unlock(int ret)
{
  (void)sched_lock();
  int sync = nxmutex_unlock(&g_guard_lock);
  if (sync != 0)
    {
      fail(-EUCLEAN);
      if (g_removed.key)
        {
          irqstate_t flags = enter_critical_section();
          g_guard.lease[g_removed.index].key = g_removed.key;
          g_guard.lease[g_removed.index].deadline = g_removed.deadline;
          g_guard.lease[g_removed.index].seconds = g_removed.seconds;
          emergency_rearm();
          leave_critical_section(flags);
        }
    }
  g_removed.key = NULL;
  (void)sched_unlock();
  return sync == 0 ? ret : -EUCLEAN;
}
static int lock(void)
{
  if (up_interrupt_context()) { return -EPERM; }
  if (g_guard.fault || g_guard.terminal) { return -EUCLEAN; }
  if (nxmutex_is_hold(&g_guard_lock)) { return -EDEADLK; }
  int ret = normal(nxmutex_timedlock(&g_guard_lock, 1000));
  if (ret != 0) { return ret; }
  if (g_guard.fault || g_guard.terminal) { return unlock(-EUCLEAN); }
  return 0;
}
static int check_window(const struct bcm2835_pm_wdt_s *wdt)
{
  if (wdt == NULL || !wdt->base || (wdt->base & 3u) ||
      wdt->size < 0x28u || wdt->base > UINTPTR_MAX - 0x27u)
    { return -EINVAL; }
  if (g_guard.bound &&
      (g_guard.hardware.base != wdt->base || g_guard.hardware.size != wdt->size))
    { return -EXDEV; }
  return 0;
}
static int slot(const struct bcm2835_pm_wdt_s *key)
{
  for (unsigned int i = 0; i < BCM2835_PM_GUARD_CLIENTS; i++)
    if (g_guard.lease[i].key == key) { return i; }
  return -1;
}
static unsigned int clients(void)
{
  unsigned int count = 0;
  for (unsigned int i = 0; i < BCM2835_PM_GUARD_CLIENTS; i++)
    if (g_guard.lease[i].key) { count++; }
  return count;
}
static uint64_t earliest(void)
{
  uint64_t deadline = UINT64_MAX;
  for (unsigned int i = 0; i < BCM2835_PM_GUARD_CLIENTS; i++)
    if (g_guard.lease[i].key && g_guard.lease[i].deadline < deadline)
      { deadline = g_guard.lease[i].deadline; }
  return deadline;
}

static int inactive(const struct bcm2835_pm_wdt_s *wdt)
{
  uint32_t control, ticks;
  int ret = bcm2835_pm_wdt_snapshot(wdt, &control, &ticks);
  if (ret != 0) { return ret; }
  /* Do not replace an unmanaged reset mode, including one the public
   * is_running() full-reset query does not recognize.
   */
  return (control & 0x30u) != 0 ? -EBUSY : 0;
}

/* A STOP may have changed the shared timer before its completion or mutex
 * release became uncertain. Restore protection once using the ORIGINAL
 * earliest deadline, not a new timeout. If time is no longer trustworthy,
 * request an immediate reset. No caller object is dereferenced, no retries.
 * The global fault remains latched even if these emergency writes succeed.
 */
static void emergency_rearm(void)
{
  if (g_guard.terminal) { return; }
  uint32_t ticks = 1u;
  uint64_t frequency = read_sysreg(cntfrq_el0);
  uint64_t counter = read_sysreg(cntvct_el0);
  uint64_t deadline = earliest();
  if (g_guard.clocked && frequency == g_guard.frequency &&
      counter >= g_guard.last && counter < deadline)
    {
      uint64_t left = deadline - counter;
      uint64_t value = left / frequency * 65536u +
                       left % frequency * 65536u / frequency;
      if (value > PM_GUARD_MARGIN_TICKS && value <= 0xfffffu)
        { ticks = value - PM_GUARD_MARGIN_TICKS; }
    }
  g_emergency = true;
  g_guard.programmed = ticks;
  (void)bcm2835_pm_wdt_hw_arm(&g_guard.hardware, ticks);
  g_emergency = false;
}
static int now(uint64_t *value)
{
  uint64_t frequency = read_sysreg(cntfrq_el0);
  uint64_t counter = read_sysreg(cntvct_el0);
  if (frequency < 1000u || frequency > UINT32_MAX ||
      (g_guard.clocked &&
       (frequency != g_guard.frequency || counter < g_guard.last)))
    { return fail(-EIO); }
  g_guard.frequency = frequency;
  g_guard.last = counter;
  g_guard.clocked = true;
  *value = counter;
  return 0;
}
static int verify(bool active,uint32_t *remaining)
{
  bool running;
  uint32_t rstc, wdog;
  int ret = bcm2835_pm_wdt_is_running(&g_guard.hardware, &running);
  if (ret == 0)
    { ret = bcm2835_pm_wdt_snapshot(&g_guard.hardware, &rstc, &wdog); }
  if (ret != 0) { return fail(ret); }
  if (running != active) { return fail(-EIO); }
  if (active && (!(wdog & 0xfffffu) ||
                 (wdog & 0xfffffu) > g_guard.programmed))
    { return fail(-EIO); }
  if (remaining) { *remaining = wdog & 0xfffffu; }
  return 0;
}

/* All calls hold the lifecycle mutex. Only the short counter/MMIO handoff
 * disables local IRQs/preemption; no USB or client callback runs here.
 */
static int arm(uint64_t deadline)
{
  if (g_guard.terminal) { return -EUCLEAN; }
  uint64_t counter;
  int ret = now(&counter);
  if (ret != 0) { return ret; }
  if (counter >= deadline) { return fail(-ETIMEDOUT); }
  uint64_t left = deadline - counter;
  uint64_t ticks = left / g_guard.frequency * 65536u +
                   left % g_guard.frequency * 65536u / g_guard.frequency;
  /* Do not round a short remaining deadline up into a new full interval.
   * Reserve >1ms for the register handoff, then check time again afterwards.
   */
  if (ticks <= PM_GUARD_MARGIN_TICKS) { return fail(-ETIMEDOUT); }
  ticks -= PM_GUARD_MARGIN_TICKS;
  if (ticks > 0xfffffu) { return fail(-EOVERFLOW); }
  uint64_t before = counter;
  g_guard.programmed = ticks;
  ret = bcm2835_pm_wdt_hw_arm(&g_guard.hardware, ticks);
  uint32_t remaining = 0;
  if (ret == 0) { ret = verify(true, &remaining); }
  if (ret != 0) { return fail(ret); }
  ret = now(&counter);
  if (ret != 0) { return ret; }
  uint64_t duration = ((uint64_t)remaining * g_guard.frequency + 65535u) / 65536u;
  if (counter >= deadline || duration > deadline - counter)
    {
      /* Read WDOG BEFORE the final CNTVCT sample, so this is a conservative
       * upper bound on expiry. An unexpectedly slow register handoff must
       * not silently extend another client's deadline. Request an immediate
       * reset once, latch fault, and never feed again.
       */
      (void)bcm2835_pm_wdt_hw_arm(&g_guard.hardware, 1u);
      return fail(-ETIMEDOUT);
    }
  uint64_t elapsed = counter - before;
  uint64_t elapsed_ticks = elapsed / g_guard.frequency * 65536u +
    (elapsed % g_guard.frequency * 65536u + g_guard.frequency - 1u) /
      g_guard.frequency;
  if ((uint64_t)remaining + elapsed_ticks + 1u < ticks)
    { return fail(-EIO); } /* Dropped/corrupted WDOG write, not countdown. */
  return 0;
}
static int live(uint64_t *counter)
{
  if (g_guard.terminal) { return -EUCLEAN; }
  int ret = now(counter);
  if (ret != 0) { return ret; }
  if (clients() && *counter >= earliest()) { return fail(-ETIMEDOUT); }
  return clients() ? verify(true, NULL) : 0;
}

int bcm2835_pm_guard_initialize(const struct bcm2835_pm_wdt_s *wdt)
{
  int ret = lock();
  if (ret != 0) { return ret; }
  return unlock(slot(wdt) >= 0 ? -EBUSY : 0);
}

bool bcm2835_pm_guard_hardware_owned(void)
{
  return !up_interrupt_context() &&
         (g_emergency || nxmutex_is_hold(&g_guard_lock));
}

int bcm2835_pm_guard_start(struct bcm2835_pm_wdt_s *wdt,unsigned int seconds)
{
  if (!seconds || seconds > BCM2835_PM_WDT_MAX_SECONDS) { return -EINVAL; }
  int ret = lock();
  if (ret != 0) { return ret; }
  ret = check_window(wdt);
  if (ret != 0) { return unlock(ret); }
  uint64_t counter;
  irqstate_t flags = enter_critical_section();
  ret = live(&counter);
  int index = slot(wdt);
  if (ret == 0 && !clients())
    {
      ret = inactive(wdt);
    }
  if (ret == 0 && index < 0)
    {
      for (unsigned int i = 0; i < BCM2835_PM_GUARD_CLIENTS; i++)
        if (!g_guard.lease[i].key) { index = i; break; }
      if (index < 0) { ret = -ENOSPC; }
    }
  uint64_t duration = seconds * g_guard.frequency;
  if (ret == 0 && counter > UINT64_MAX - duration) { ret = fail(-EOVERFLOW); }
  if (ret == 0)
    {
      if (!g_guard.bound)
        {
          g_guard.hardware = *wdt;
          g_guard.bound = true;
        }
      /* Publish the retained key BEFORE any hardware write. Never
       * dereference it later: even a failed client's stack may disappear.
       */
      g_guard.lease[index].key = wdt;
      g_guard.lease[index].seconds = seconds;
      g_guard.lease[index].deadline = counter + duration;
      ret = arm(earliest());
      if (ret == 0) { wdt->reload_ticks = seconds << 16; }
    }
  leave_critical_section(flags);
  return unlock(normal(ret));
}

int bcm2835_pm_guard_keepalive(struct bcm2835_pm_wdt_s *wdt)
{
  int ret = lock();
  if (ret != 0) { return ret; }
  ret = check_window(wdt);
  if (ret != 0) { return unlock(ret); }
  int index = slot(wdt);
  if (index < 0) { return unlock(-EINVAL); }
  irqstate_t flags = enter_critical_section();
  uint64_t counter;
  ret = live(&counter);
  uint64_t duration = g_guard.lease[index].seconds * g_guard.frequency;
  if (ret == 0 && counter > UINT64_MAX - duration) { ret = fail(-EOVERFLOW); }
  if (ret == 0)
    {
      g_guard.lease[index].deadline = counter + duration;
      ret = arm(earliest());
    }
  leave_critical_section(flags);
  return unlock(ret);
}

int bcm2835_pm_guard_stop(struct bcm2835_pm_wdt_s *wdt)
{
  int ret = lock();
  if (ret != 0) { return ret; }
  ret = check_window(wdt);
  if (ret != 0) { return unlock(ret); }
  int index = slot(wdt);
  if (index < 0) { return unlock(0); } /* No lease to withdraw. */
  irqstate_t flags = enter_critical_section();
  uint64_t counter;
  ret = live(&counter);
  if (ret == 0)
    {
      /* Keep the key until the new hardware state has been proved. A failed
       * stop retains every client, including this one, and latches fault.
       */
      uint64_t saved = g_guard.lease[index].deadline;
      g_guard.lease[index].deadline = UINT64_MAX;
      if (clients() > 1u) { ret = arm(earliest()); }
      else
        {
          ret = bcm2835_pm_wdt_hw_stop(&g_guard.hardware);
          if (ret == 0) { ret = verify(false, NULL); }
        }
      g_guard.lease[index].deadline = saved;
      if (ret == 0)
        {
          g_removed.key = g_guard.lease[index].key;
          g_removed.deadline = saved;
          g_removed.seconds = g_guard.lease[index].seconds;
          g_removed.index = index;
          g_guard.lease[index].key = NULL;
        }
      else
        {
          fail(ret);
          emergency_rearm();
        }
    }
  leave_critical_section(flags);
  return unlock(ret);
}

int bcm2835_pm_guard_raw_lock(const struct bcm2835_pm_wdt_s *wdt)
{
  int ret = lock();
  if (ret != 0) { return ret; }
  irqstate_t flags = enter_critical_section();
  if (g_guard.terminal) { ret = -EUCLEAN; }
  if (ret == 0) { ret = check_window(wdt); }
  if (ret == 0 && clients()) { ret = -EBUSY; }
  if (ret == 0)
    {
      ret = inactive(wdt);
    }
  if (ret == 0) { g_raw_flags = flags; return 0; }
  leave_critical_section(flags);
  return unlock(normal(ret));
}

int bcm2835_pm_guard_raw_unlock(int ret)
{
  leave_critical_section(g_raw_flags);
  return unlock(normal(ret));
}

int bcm2835_pm_guard_terminal(uintptr_t base,size_t size)
{
  struct bcm2835_pm_wdt_s window = { .base = base, .size = size };
  /* Explicit reset/poweroff must remain usable after a failed lock or guard.
   * Other mutators either run wholly in this critical section or recheck
   * terminal before writing. There is no waiting on an uncertain mutex.
   */
  irqstate_t flags = enter_critical_section();
  int ret = check_window(&window);
  if (ret == 0) { g_guard.terminal = true; }
  leave_critical_section(flags);
  return ret;
}

int bcm2835_pm_guard_status(const struct bcm2835_pm_wdt_s *wdt,
                            struct bcm2835_pm_guard_status_s *status)
{
  if (wdt == NULL || status == NULL) { return -EINVAL; }
  if (up_interrupt_context()) { return -EPERM; }
  /* Pure snapshot of atomically published retained keys. No hardware access,
   * mutex wait, feed or mutation, so faults can still be diagnosed/retained.
   */
  irqstate_t flags = enter_critical_section();
  *status = (struct bcm2835_pm_guard_status_s)
    {.clients = clients(),.earliest_counter = earliest(),
     .frequency = g_guard.frequency,.error = g_guard.error,
     .retained = slot(wdt) >= 0,.fault = g_guard.fault,
     .terminal = g_guard.terminal};
  leave_critical_section(flags);
  return 0;
}
