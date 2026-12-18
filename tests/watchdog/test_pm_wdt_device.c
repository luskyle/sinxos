#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/fs/fs.h"
#include "sinxos/libs/mutex.h"
#include "drivers/watchdog/bcm2835_pm_wdt_dev.h"

#define BASE 0x100000u

static const struct file_operations *registered_ops;
static void *registered_dev;
static uint32_t rstc;
static uint32_t wdog;
static bool locked;
static int lock_error;

int nxmutex_lock(mutex_t *mutex)
{
  assert(mutex != NULL && !locked);
  if (lock_error < 0)
    {
      return lock_error;
    }

  locked = true;
  return 0;
}

int nxmutex_unlock(mutex_t *mutex)
{
  assert(mutex != NULL && locked);
  locked = false;
  return 0;
}

uint32_t getreg32(unsigned long address)
{
  assert(locked);
  assert(address == BASE + 0x1cu || address == BASE + 0x24u);
  return address == BASE + 0x1cu ? rstc : wdog;
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(locked);
  assert(address == BASE + 0x1cu || address == BASE + 0x24u);
  if (address == BASE + 0x1cu)
    {
      rstc = value;
    }
  else
    {
      wdog = value;
    }
}

void test_dsb(void)
{
  assert(locked);
}

int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv)
{
  assert(strcmp(path, "/dev/watchdog0") == 0 && mode == 0660);
  registered_ops = ops;
  registered_dev = priv;
  return 0;
}

int main(void)
{
  struct bcm2835_pm_wdt_dev_s device = { .timeout_ms = 10000 };
  struct inode inode = { .i_private = &device };
  struct file file = { .f_inode = &inode };
  struct watchdog_status_s status;
  unsigned long status_arg = (unsigned long)(uintptr_t)&status;

  assert(bcm2835_pm_wdt_initialize(&device.wdt, BASE, 0x114u) == 0);
  assert(bcm2835_pm_wdt_register(NULL, &device) == -EINVAL);
  assert(bcm2835_pm_wdt_register("/dev/watchdog0", NULL) == -EINVAL);
  device.timeout_ms = 999;
  assert(bcm2835_pm_wdt_register("/dev/watchdog0", &device) == -EINVAL);
  device.timeout_ms = 15001;
  assert(bcm2835_pm_wdt_register("/dev/watchdog0", &device) == -EINVAL);
  device.timeout_ms = 2501;
  assert(bcm2835_pm_wdt_register("/dev/watchdog0", &device) == 0);
  assert(registered_dev == &device && device.timeout_ms == 3000);
  assert(registered_ops->ioctl(&file, WDIOC_GETSTATUS, status_arg) == 0);
  assert(status.flags == WDFLAGS_RESET);
  assert(status.timeout == 3000 && status.timeleft == 0);
  assert(registered_ops->ioctl(&file, WDIOC_KEEPALIVE, 0) == -EINVAL);
  assert(registered_ops->ioctl(&file, WDIOC_START, 0) == 0);
  wdog = 1u << 16;
  assert(registered_ops->ioctl(&file, WDIOC_KEEPALIVE, 0) == 0);
  assert(wdog == (0x5a000000u | (3u << 16)));
  assert(registered_ops->ioctl(&file, WDIOC_GETSTATUS, status_arg) == 0);
  assert(status.flags == (WDFLAGS_ACTIVE | WDFLAGS_RESET));
  assert(status.timeout == 3000 && status.timeleft == 3000);
  assert(registered_ops->ioctl(&file, WDIOC_STOP, 0) == 0);
  assert(device.timeout_ms == 3000);
  assert(registered_ops->ioctl(&file, WDIOC_START, 0) == 0);
  assert(wdog == (0x5a000000u | (3u << 16)));
  assert(registered_ops->ioctl(&file, WDIOC_SETTIMEOUT, 4001) == 0);
  assert(wdog == (0x5a000000u | (5u << 16)));
  assert(device.timeout_ms == 5000);
  assert(registered_ops->ioctl(&file, WDIOC_SETTIMEOUT, 999) == -EINVAL);
  assert(registered_ops->ioctl(&file, WDIOC_SETTIMEOUT, 15001) == -EINVAL);
  assert(device.timeout_ms == 5000);
  assert(registered_ops->ioctl(&file, WDIOC_STOP, 0) == 0);
  assert(registered_ops->ioctl(&file, WDIOC_SETTIMEOUT, 7000) == 0);
  assert(registered_ops->ioctl(&file, WDIOC_GETSTATUS, status_arg) == 0);
  assert(status.flags == WDFLAGS_RESET && status.timeout == 7000);
  assert(status.timeleft == 0);
  assert(registered_ops->ioctl(&file, WDIOC_GETSTATUS, 0) == -EINVAL);
  assert(registered_ops->ioctl(&file, 0xdead, 0) == -ENOTTY);
  assert(registered_ops->ioctl(NULL, WDIOC_START, 0) == -EINVAL);
  file.f_inode = NULL;
  assert(registered_ops->ioctl(&file, WDIOC_START, 0) == -EINVAL);
  file.f_inode = &inode;
  inode.i_private = NULL;
  assert(registered_ops->ioctl(&file, WDIOC_START, 0) == -EINVAL);
  inode.i_private = &device;
  lock_error = -EINTR;
  assert(registered_ops->ioctl(&file, WDIOC_START, 0) == -EINTR);
  assert(!locked);
  puts("BCM2835 PM watchdog device tests passed.");
  return 0;
}
