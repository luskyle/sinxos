/****************************************************************************
 * tests/usb/test_raspi4b_xhci_owner.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c"
#include "owner_fixture.h"

static unsigned int cases;

static void reset_independent_machine(void)
{
  memset(&owner_fixture, 0, sizeof(owner_fixture));
  owner_fixture.task = 1;
  g_xhci_owner.mutex = (mutex_t)NXMUTEX_INITIALIZER;
  g_xhci_owner.fault = 0;
}

static void waiting_after_failure(void)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  assert(owner_fixture.sched_depth == 0 && raspi4b_xhci_owner_error() != 0);
  unsigned int locks = owner_fixture.locks;
  owner_fixture.task = 2;
  assert(owner->lock(owner->context) == -EUCLEAN && owner_fixture.locks == locks);
  owner_fixture.task = 1;
}

static void fault_while_waiting(void)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  owner->quarantine(owner->context, -EIO);
}

int main(void)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  assert(owner == raspi4b_xhci_owner());
  for (unsigned int round = 0; round < 257; round++)
    {
      assert(!raspi4b_xhci_owner_held());
      assert(owner->lock(owner->context) == 0 && raspi4b_xhci_owner_held());
      unsigned int locks = owner_fixture.locks;
      assert(owner->lock(owner->context) == -EDEADLK && owner_fixture.locks == locks);
      owner_fixture.task = 2;
      assert(!raspi4b_xhci_owner_held());
      assert(owner->lock(owner->context) == -ETIMEDOUT);
      assert(owner->unlock(owner->context) == -EPERM);
      owner_fixture.task = 1;
      assert(owner->unlock(owner->context) == 0 && !raspi4b_xhci_owner_held());
      assert(!raspi4b_xhci_owner_error());
      cases++;
    }
  for (unsigned int released = 0; released < 2; released++)
    for (unsigned int positive = 0; positive < 2; positive++)
      {
        reset_independent_machine();
        assert(owner->lock(owner->context) == 0);
        owner_fixture.unlock_error = positive ? 1 : -ETIMEDOUT;
        owner_fixture.release_on_error = released;
        owner_fixture.after_release = waiting_after_failure;
        assert(owner->unlock(owner->context) == -EUCLEAN);
        assert(raspi4b_xhci_owner_error() == (positive ? -EIO : -ETIMEDOUT));
        unsigned int locks = owner_fixture.locks, unlocks = owner_fixture.unlocks;
        assert(owner->lock(owner->context) == -EUCLEAN);
        assert(owner->unlock(owner->context) == -EUCLEAN);
        assert(locks == owner_fixture.locks && unlocks == owner_fixture.unlocks);
        assert(!raspi4b_xhci_owner_held());
        owner->quarantine(owner->context, -ENODEV);
        assert(raspi4b_xhci_owner_error() == (positive ? -EIO : -ETIMEDOUT));
        cases++;
      }
  for (unsigned int positive = 0; positive < 2; positive++)
    {
      reset_independent_machine();
      owner_fixture.lock_error = positive ? 1 : -ETIMEDOUT;
      assert(owner->lock(owner->context) == (positive ? -EIO : -ETIMEDOUT));
      assert(!raspi4b_xhci_owner_held() && !raspi4b_xhci_owner_error() && !owner_fixture.unlocks);
      cases++;
    }
  for (unsigned int fail_release = 0; fail_release < 2; fail_release++)
    {
      reset_independent_machine();
      owner_fixture.after_acquire = fault_while_waiting;
      owner_fixture.unlock_error = fail_release ? -EIO : 0;
      assert(owner->lock(owner->context) == -EUCLEAN && !raspi4b_xhci_owner_held());
      assert(owner_fixture.unlocks == 1 && raspi4b_xhci_owner_error() == -EIO);
      cases++;
    }
  reset_independent_machine();
  assert(owner->lock(NULL) == -EINVAL && owner->unlock(NULL) == -EINVAL);
  owner->quarantine(NULL, -EIO);
  assert(!raspi4b_xhci_owner_error() && !owner_fixture.locks && !owner_fixture.unlocks);
  owner_fixture.irq = true;
  assert(owner->lock(owner->context) == -EPERM && owner->unlock(owner->context) == -EPERM);
  owner_fixture.irq = false;
  assert(!owner_fixture.locks && !owner_fixture.unlocks);
  assert(owner->lock(owner->context) == 0);
  owner_fixture.irq = true;
  assert(!raspi4b_xhci_owner_held() && owner->unlock(owner->context) == -EPERM);
  owner_fixture.irq = false;
  assert(owner->unlock(owner->context) == 0);
  assert(owner->unlock(owner->context) == -EPERM);
  owner->quarantine(owner->context, 0);
  assert(raspi4b_xhci_owner_error() == -EIO && owner->lock(owner->context) == -EUCLEAN);
  cases += 5;
  printf("Pi 4B xHCI shared owner passed: %u scenarios; task/IRQ admission, "
         "bounded locking, release-before-wakeup quarantine and wait races verified.\n", cases);
  return 0;
}
