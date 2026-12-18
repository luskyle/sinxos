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

static mutex_t g_wdt_mutex = NXMUTEX_INITIALIZER;

static uint32_t wdt_seconds(uint32_t milliseconds)
{
  uint32_t seconds = (milliseconds + 999u) / 1000u;

  return seconds == 0 ? 1u : seconds;
}

static int wdt_dev_ioctl_locked(struct file *filep, int cmd, unsigned long arg)
{
  struct bcm2835_pm_wdt_dev_s *dev;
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

  switch (cmd)
    {
    case WDIOC_START:
      return bcm2835_pm_wdt_start(&dev->wdt,
                                  wdt_seconds(dev->timeout_ms));

    case WDIOC_STOP:
      return bcm2835_pm_wdt_stop(&dev->wdt);

    case WDIOC_KEEPALIVE:
      return bcm2835_pm_wdt_keepalive(&dev->wdt);

    case WDIOC_SETTIMEOUT:
      if (arg < 1000u ||
          arg > BCM2835_PM_WDT_MAX_SECONDS * 1000u)
        {
          return -EINVAL;
        }

      ret = bcm2835_pm_wdt_is_running(&dev->wdt, &running);
      if (ret < 0)
        {
          return ret;
        }

      if (running)
        {
          ret = bcm2835_pm_wdt_start(&dev->wdt, wdt_seconds((uint32_t)arg));
          if (ret < 0)
            {
              return ret;
            }
        }
      else
        {
          ret = bcm2835_pm_wdt_set_timeout(&dev->wdt,
                                           wdt_seconds((uint32_t)arg));
          if (ret < 0)
            {
              return ret;
            }
        }

      dev->timeout_ms = wdt_seconds((uint32_t)arg) * 1000u;
      return 0;

    case WDIOC_GETSTATUS:
      if (arg == 0)
        {
          return -EINVAL;
        }

      memset(&status, 0, sizeof(status));
      ret = bcm2835_pm_wdt_is_running(&dev->wdt, &running);
      if (ret < 0)
        {
          return ret;
        }

      ret = bcm2835_pm_wdt_get_timeleft_ms(&dev->wdt, &milliseconds);
      if (ret < 0)
        {
          return ret;
        }

      status.flags = WDFLAGS_RESET | (running ? WDFLAGS_ACTIVE : 0);
      status.timeout = dev->timeout_ms;
      status.timeleft = running ? milliseconds : 0;
      memcpy((void *)(uintptr_t)arg, &status, sizeof(status));
      return 0;

    default:
      return -ENOTTY;
    }
}

static int wdt_dev_ioctl(struct file *filep, int cmd, unsigned long arg)
{
  int ret = nxmutex_lock(&g_wdt_mutex);

  if (ret < 0)
    {
      return ret;
    }

  ret = wdt_dev_ioctl_locked(filep, cmd, arg);
  nxmutex_unlock(&g_wdt_mutex);
  return ret;
}

static const struct file_operations g_bcm2835_pm_wdt_fops =
{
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
