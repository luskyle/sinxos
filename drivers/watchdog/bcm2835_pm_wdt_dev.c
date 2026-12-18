/****************************************************************************
 * drivers/watchdog/bcm2835_pm_wdt_dev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/fs/ioctl.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "bcm2835_pm_wdt_dev.h"
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
#include "sinxos/arch/irq.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/sched.h"
#include "bcm2835_pm_guard.h"
#endif

static mutex_t g_wdt_mutex = NXMUTEX_INITIALIZER;

#ifdef CONFIG_BCM2835_PM_WDT_GUARD
struct wdt_file_s
{
  struct wdt_file_s *next;
  struct bcm2835_pm_wdt_dev_s *device;
  struct bcm2835_pm_wdt_s wdt;
  uint32_t timeout_ms;
};
static struct wdt_file_s *g_wdt_files;
static volatile bool g_wdt_device_fault;

static int wdt_unlock(int ret)
{
  (void)sched_lock();
  int sync = nxmutex_unlock(&g_wdt_mutex);
  if (sync != 0) { g_wdt_device_fault = true; }
  (void)sched_unlock();
  return sync == 0 ? ret : -EUCLEAN;
}
static int wdt_lock(void)
{
  if (up_interrupt_context()) { return -EPERM; }
  if (g_wdt_device_fault) { return -EUCLEAN; }
  if (nxmutex_is_hold(&g_wdt_mutex)) { return -EDEADLK; }
  int ret = nxmutex_timedlock(&g_wdt_mutex, 1000);
  if (ret != 0) { return ret > 0 ? -EIO : ret; }
  return g_wdt_device_fault ? wdt_unlock(-EUCLEAN) : 0;
}
static struct wdt_file_s *wdt_file(struct file *filep)
{
  if (filep == NULL || filep->f_inode == NULL) { return NULL; }
  for (struct wdt_file_s *f = g_wdt_files; f; f = f->next)
    if (f == filep->f_priv && f->device == filep->f_inode->i_private) { return f; }
  return NULL;
}
static int wdt_open(struct file *filep)
{
  if (filep == NULL || filep->f_inode == NULL || !filep->f_inode->i_private)
    { return -EINVAL; }
  int ret = wdt_lock();
  if (ret != 0) { return ret; }
  struct bcm2835_pm_wdt_dev_s *dev = filep->f_inode->i_private;
  /* VFS dup copies f_priv and calls open again. Allocate a distinct inactive
   * lease, preserving only that file's configured timeout, never its owner.
   */
  struct wdt_file_s *source = wdt_file(filep);
  struct wdt_file_s *f = kmm_zalloc(sizeof(*f));
  if (f == NULL) { return wdt_unlock(-ENOMEM); }
  ret = bcm2835_pm_wdt_initialize(&f->wdt, dev->wdt.base, dev->wdt.size);
  if (ret != 0) { kmm_free(f); return wdt_unlock(ret); }
  f->device = dev;
  f->timeout_ms = source ? source->timeout_ms : dev->timeout_ms;
  f->next = g_wdt_files;
  g_wdt_files = f;
  filep->f_priv = f;
  return wdt_unlock(0);
}
static int wdt_close(struct file *filep)
{
  int ret = wdt_lock();
  if (ret != 0) { return ret; }
  struct wdt_file_s *f = wdt_file(filep);
  if (f == NULL) { return wdt_unlock(-ENODEV); }
  struct bcm2835_pm_guard_status_s status;
  ret = bcm2835_pm_guard_status(&f->wdt, &status);
  if (ret != 0) { return wdt_unlock(ret); }
  if (status.retained) { return wdt_unlock(-EBUSY); }
  struct wdt_file_s **link = &g_wdt_files;
  while (*link != f) { link = &(*link)->next; }
  *link = f->next;
  filep->f_priv = NULL;
  kmm_free(f);
  return wdt_unlock(0);
}
#endif

static uint32_t wdt_seconds(uint32_t milliseconds)
{
  uint32_t seconds = (milliseconds + 999u) / 1000u;

  return seconds == 0 ? 1u : seconds;
}

static int wdt_dev_ioctl_locked(struct file *filep, int cmd, unsigned long arg)
{
  struct bcm2835_pm_wdt_dev_s *dev;
  struct bcm2835_pm_wdt_s *wdt;
  uint32_t *timeout;
  struct watchdog_status_s status;
  uint32_t milliseconds;
  bool running;
  int ret;

  if (filep == NULL || filep->f_inode == NULL)
    {
      return -EINVAL;
    }

  dev = filep->f_inode->i_private;
  if (dev == NULL)
    {
      return -EINVAL;
    }

#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  struct wdt_file_s *f = wdt_file(filep);
  if (f == NULL) { return -ENODEV; }
  wdt = &f->wdt;
  timeout = &f->timeout_ms;
#else
  wdt = &dev->wdt;
  timeout = &dev->timeout_ms;
#endif
  switch (cmd)
    {
    case WDIOC_START:
      return bcm2835_pm_wdt_start(wdt, wdt_seconds(*timeout));

    case WDIOC_STOP:
      return bcm2835_pm_wdt_stop(wdt);

    case WDIOC_KEEPALIVE:
      return bcm2835_pm_wdt_keepalive(wdt);

    case WDIOC_SETTIMEOUT:
      if (arg < 1000u ||
          arg > BCM2835_PM_WDT_MAX_SECONDS * 1000u)
        {
          return -EINVAL;
        }

#ifdef CONFIG_BCM2835_PM_WDT_GUARD
      struct bcm2835_pm_guard_status_s guard;
      ret = bcm2835_pm_guard_status(wdt, &guard);
      if (ret != 0) { return ret; }
      if (guard.fault || guard.terminal) { return -EUCLEAN; }
      if (guard.retained)
        {
          ret = bcm2835_pm_wdt_start(wdt, wdt_seconds((uint32_t)arg));
          if (ret != 0) { return ret; }
        }
#else
      ret = bcm2835_pm_wdt_is_running(wdt, &running);
      if (ret < 0)
        {
          return ret;
        }

      if (running)
        {
          ret = bcm2835_pm_wdt_start(wdt, wdt_seconds((uint32_t)arg));
          if (ret < 0)
            {
              return ret;
            }
        }
      else
        {
          ret = bcm2835_pm_wdt_set_timeout(wdt,
                                           wdt_seconds((uint32_t)arg));
          if (ret < 0)
            {
              return ret;
            }
        }
#endif

      *timeout = wdt_seconds((uint32_t)arg) * 1000u;
      return 0;

    case WDIOC_GETSTATUS:
      if (arg == 0)
        {
          return -EINVAL;
        }

      memset(&status, 0, sizeof(status));
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
      struct bcm2835_pm_guard_status_s current;
      ret = bcm2835_pm_guard_status(wdt, &current);
      if (ret != 0) { return ret; }
      if (current.fault || current.terminal) { return -EUCLEAN; }
#endif
      ret = bcm2835_pm_wdt_is_running(wdt, &running);
      if (ret < 0)
        {
          return ret;
        }

      ret = bcm2835_pm_wdt_get_timeleft_ms(wdt, &milliseconds);
      if (ret < 0)
        {
          return ret;
        }

      status.flags = WDFLAGS_RESET | (running ? WDFLAGS_ACTIVE : 0);
      status.timeout = *timeout;
      status.timeleft = running ? milliseconds : 0;
      memcpy((void *)(uintptr_t)arg, &status, sizeof(status));
      return 0;

    default:
      return -ENOTTY;
    }
}

static int wdt_dev_ioctl(struct file *filep, int cmd, unsigned long arg)
{
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  int ret = wdt_lock();
  if (ret != 0) { return ret; }
  return wdt_unlock(wdt_dev_ioctl_locked(filep, cmd, arg));
#else
  int ret = nxmutex_lock(&g_wdt_mutex);

  if (ret < 0)
    {
      return ret;
    }

  ret = wdt_dev_ioctl_locked(filep, cmd, arg);
  nxmutex_unlock(&g_wdt_mutex);
  return ret;
#endif
}

static const struct file_operations g_bcm2835_pm_wdt_fops =
{
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  .open = wdt_open,
  .close = wdt_close,
#endif
  .ioctl = wdt_dev_ioctl,
};

int bcm2835_pm_wdt_register(const char *path,
                            struct bcm2835_pm_wdt_dev_s *dev)
{
  if (path == NULL || dev == NULL || dev->timeout_ms < 1000u ||
      dev->timeout_ms > BCM2835_PM_WDT_MAX_SECONDS * 1000u ||
      dev->wdt.base == 0)
    {
      return -EINVAL;
    }

  dev->timeout_ms = wdt_seconds(dev->timeout_ms) * 1000u;
  return register_driver(path, &g_bcm2835_pm_wdt_fops, 0660, dev);
}
