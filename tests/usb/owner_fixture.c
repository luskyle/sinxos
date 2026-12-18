/****************************************************************************
 * tests/usb/owner_fixture.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stddef.h>
#include "owner_fixture.h"

struct owner_fixture_s owner_fixture = { .task = 1 };
static unsigned long critical_depth;
unsigned long enter_critical_section(void) { return critical_depth++; }
void leave_critical_section(unsigned long flags)
{ assert(critical_depth == flags + 1); critical_depth = flags; }

bool up_interrupt_context(void) { return owner_fixture.irq; }
bool nxmutex_is_hold(mutex_t *mutex) { return mutex->holder == owner_fixture.task; }

int nxmutex_timedlock(mutex_t *mutex, unsigned int milliseconds)
{
  assert(milliseconds == 1000 && !owner_fixture.irq && !owner_fixture.sched_depth);
  owner_fixture.locks++;
  if (owner_fixture.lock_error) { return owner_fixture.lock_error; }
  if (mutex->holder != -1) { return -ETIMEDOUT; }
  mutex->holder = owner_fixture.task;
  if (owner_fixture.after_acquire) { owner_fixture.after_acquire(); }
  return 0;
}

int nxmutex_unlock(mutex_t *mutex)
{
  assert(!owner_fixture.irq && owner_fixture.sched_depth == 1 && nxmutex_is_hold(mutex));
  owner_fixture.unlocks++;
  if (owner_fixture.unlock_error && !owner_fixture.release_on_error)
    { return owner_fixture.unlock_error; }
  mutex->holder = -1;
  return owner_fixture.unlock_error;
}

int sched_lock(void)
{
  assert(!owner_fixture.irq && owner_fixture.sched_depth == 0);
  owner_fixture.sched_depth++;
  return 0;
}

int sched_unlock(void)
{
  assert(!owner_fixture.irq && owner_fixture.sched_depth == 1);
  owner_fixture.sched_depth--;
  if (owner_fixture.after_release)
    {
      void (*hook)(void) = owner_fixture.after_release;
      owner_fixture.after_release = NULL;
      hook();
    }
  return 0;
}
