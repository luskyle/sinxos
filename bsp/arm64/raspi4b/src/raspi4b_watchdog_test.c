#include "sinxos-conf.h"

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/timers/watchdog.h"
#include "sinxos/stdint.h"

#include "raspi4b_pm.h"

static int watchdog_status(struct file *file,
                            struct watchdog_status_s *status)
{
  return file_ioctl(file, WDIOC_GETSTATUS, (unsigned long)(uintptr_t)status);
}

int raspi4b_watchdog_selftest(struct raspi4b_watchdog_test_result_s *result)
{
  struct file file = { 0 };
  struct watchdog_status_s status;
  int cleanup;
  bool started = false;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }

  *result = (struct raspi4b_watchdog_test_result_s){ 0 };
  ret = file_open(&file, "/dev/watchdog0", O_RDWR);
  if (ret < 0)
    {
      return ret;
    }

  ret = watchdog_status(&file, &status);
  if (ret < 0 || (status.flags & WDFLAGS_ACTIVE) != 0)
    {
      file_close(&file);
      return ret < 0 ? ret : -EBUSY;
    }

  ret = file_ioctl(&file, WDIOC_SETTIMEOUT, 2501);
  if (ret < 0)
    {
      goto out;
    }

  ret = file_ioctl(&file, WDIOC_START, 0);
  if (ret < 0)
    {
      goto out;
    }

  started = true;
  up_mdelay(1100);
  ret = watchdog_status(&file, &status);
  if (ret < 0)
    {
      goto out;
    }

  result->before_feed_ms = status.timeleft;
  if (status.timeout != 3000 ||
      (status.flags & (WDFLAGS_ACTIVE | WDFLAGS_RESET)) !=
        (WDFLAGS_ACTIVE | WDFLAGS_RESET) ||
      status.timeleft == 0 || status.timeleft > 2200)
    {
      ret = -EIO;
      goto out;
    }

  ret = file_ioctl(&file, WDIOC_KEEPALIVE, 0);
  if (ret == 0)
    {
      ret = watchdog_status(&file, &status);
    }

  if (ret < 0)
    {
      goto out;
    }

  result->after_feed_ms = status.timeleft;
  if (status.timeleft < 2800 || status.timeleft > 3000 ||
      status.timeleft <= result->before_feed_ms + 500u)
    {
      ret = -EIO;
      goto out;
    }

  ret = file_ioctl(&file, WDIOC_STOP, 0);
  if (ret < 0)
    {
      goto out;
    }

  started = false;
  up_mdelay(3200);
  ret = watchdog_status(&file, &status);
  if (ret < 0 || status.timeout != 3000 || status.timeleft != 0 ||
      (status.flags & WDFLAGS_ACTIVE) != 0)
    {
      ret = ret < 0 ? ret : -EIO;
      goto out;
    }

  ret = file_ioctl(&file, WDIOC_START, 0);
  if (ret < 0)
    {
      goto out;
    }

  started = true;
  ret = watchdog_status(&file, &status);
  if (ret < 0)
    {
      goto out;
    }

  result->restart_ms = status.timeleft;
  result->timeout_ms = status.timeout;
  if (status.timeout != 3000 || status.timeleft < 2800 ||
      status.timeleft > 3000 || (status.flags & WDFLAGS_ACTIVE) == 0)
    {
      ret = -EIO;
    }

out:
  if (started)
    {
      cleanup = file_ioctl(&file, WDIOC_STOP, 0);
      if (cleanup < 0)
        {
          ret = cleanup;
        }
    }

  cleanup = file_close(&file);
  return ret < 0 ? ret : cleanup;
}

int raspi4b_watchdog_reset_test(bool arm)
{
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
  /* Intentional timeout owns a live file lease until reset. Do not close an
   * active file or open a different file to stop somebody else's watchdog.
   * A failed START/STOP/close retains this context for failure diagnosis.
   */
  static struct file file;
  static bool opened;
  struct watchdog_status_s status;
  int ret;

  if (arm)
    {
      if (opened) { return -EBUSY; }
      ret = file_open(&file, "/dev/watchdog0", O_RDWR);
      if (ret != 0) { return ret; }
      opened = true;
      ret = watchdog_status(&file, &status);
      if (ret == 0 && (status.flags & WDFLAGS_ACTIVE) != 0)
        { ret = -EBUSY; }
      if (ret == 0) { ret = file_ioctl(&file, WDIOC_SETTIMEOUT, 3000); }
      if (ret == 0)
        {
          ret = file_ioctl(&file, WDIOC_START, 0);
          if (ret == 0) { return 0; }
        }
      /* close refuses any retained/uncertain START. Preserve the file then. */
      if (file_close(&file) == 0) { opened = false; }
      return ret;
    }

  if (!opened) { return -ENODEV; }
  ret = file_ioctl(&file, WDIOC_STOP, 0);
  if (ret != 0) { return ret; }
  ret = file_close(&file);
  if (ret == 0) { opened = false; }
  return ret;
#else
  struct file file = { 0 };
  struct watchdog_status_s status;
  int cleanup;
  int ret = file_open(&file, "/dev/watchdog0", O_RDWR);

  if (ret < 0)
    {
      return ret;
    }

  if (arm)
    {
      ret = watchdog_status(&file, &status);
      if (ret == 0 && (status.flags & WDFLAGS_ACTIVE) != 0)
        {
          ret = -EBUSY;
        }

      if (ret == 0)
        {
          ret = file_ioctl(&file, WDIOC_SETTIMEOUT, 3000);
        }

      if (ret == 0)
        {
          ret = file_ioctl(&file, WDIOC_START, 0);
        }
    }
  else
    {
      ret = file_ioctl(&file, WDIOC_STOP, 0);
    }

  cleanup = file_close(&file);
  return ret < 0 ? ret : cleanup;
#endif
}
