/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/sched.h"

#include "raspi4b_xhci_owner.h"

#define XHCI_OWNER_TIMEOUT_MS 1000u

static struct
{
  mutex_t mutex;
  volatile int fault; /* Sticky; single-core task/IRQ visible, no recovery API. */
} g_xhci_owner = { NXMUTEX_INITIALIZER, 0 };

static void quarantine(void *context, int error)
{
  if (context == &g_xhci_owner && g_xhci_owner.fault == 0)
    { g_xhci_owner.fault = error < 0 ? error : -EIO; }
}

static int release(void)
{
  /* This BSP is single-core and lock users are tasks. nxmutex_unlock may
   * wake a waiter: keep it pending until a failed unlock is quarantined.
   * These two scheduler calls return OK in the current OS implementation;
   * no long I/O, polling or IRQ masking occurs in this section.
   */
  (void)sched_lock();
  int ret = nxmutex_unlock(&g_xhci_owner.mutex);
  if (ret != 0) { quarantine(&g_xhci_owner, ret); }
  (void)sched_unlock();
  return ret == 0 ? 0 : -EUCLEAN;
}

static int lock(void *context)
{
  if (context != &g_xhci_owner) { return -EINVAL; }
  if (up_interrupt_context()) { return -EPERM; }
  if (g_xhci_owner.fault) { return -EUCLEAN; }
  if (nxmutex_is_hold(&g_xhci_owner.mutex)) { return -EDEADLK; }
  int ret = nxmutex_timedlock(&g_xhci_owner.mutex, XHCI_OWNER_TIMEOUT_MS);
  if (ret != 0) { return ret < 0 ? ret : -EIO; }
  if (g_xhci_owner.fault)
    {
      /* Quarantine may have occurred while waiting. This is a newly
       * acquired lock, not a retry of somebody else's uncertain unlock.
       */
      (void)release();
      return -EUCLEAN;
    }
  return 0;
}

static int unlock(void *context)
{
  if (context != &g_xhci_owner) { return -EINVAL; }
  if (up_interrupt_context()) { return -EPERM; }
  if (g_xhci_owner.fault) { return -EUCLEAN; }
  if (!nxmutex_is_hold(&g_xhci_owner.mutex)) { return -EPERM; }
  return release();
}

const struct scsi_block_owner_s *raspi4b_xhci_owner(void)
{
  static const struct scsi_block_owner_s ops =
    { lock, unlock, quarantine, &g_xhci_owner };
  return &ops;
}

bool raspi4b_xhci_owner_held(void)
{
  return !up_interrupt_context() && g_xhci_owner.fault == 0 &&
         nxmutex_is_hold(&g_xhci_owner.mutex);
}

int raspi4b_xhci_owner_error(void)
{
  return g_xhci_owner.fault;
}
