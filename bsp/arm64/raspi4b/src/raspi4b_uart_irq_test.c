/* SPDX-License-Identifier: Apache-2.0 */

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/timers/watchdog.h"
#include "sinxos/stdint.h"
#include "sinxos/stdio.h"
#include "raspi4b_console.h"

static struct file g_uart_guard;
static int g_uart_guard_started;

int raspi4b_uart_irq_guard_start(void)
{
  struct watchdog_status_s status;
  int ret = file_open(&g_uart_guard, "/dev/watchdog0", O_RDWR);

  if (ret < 0)
    {
      return ret;
    }

  ret = file_ioctl(&g_uart_guard, WDIOC_GETSTATUS,
                    (unsigned long)(uintptr_t)&status);
  if (ret == 0 && (status.flags & WDFLAGS_ACTIVE) != 0)
    {
      ret = -EBUSY;
    }

  if (ret == 0)
    {
      ret = file_ioctl(&g_uart_guard, WDIOC_SETTIMEOUT, 15000);
    }

  if (ret == 0)
    {
      ret = file_ioctl(&g_uart_guard, WDIOC_START, 0);
    }

  if (ret < 0)
    {
      (void)file_close(&g_uart_guard);
      return ret;
    }

  g_uart_guard_started = 1;
  return 0;
}

int raspi4b_uart_irq_selftest(struct file *console)
{
  static const char digits[] = "0123456789abcdef";
  static const char ready[] = "UARTIRQTEST READY\n";
  char result[96];
  unsigned int block;
  unsigned int i;
  unsigned int interrupts;
  unsigned int received = 0;
  char byte;
  ssize_t transferred;
  int length;
  int ret = 0;

  if (!g_uart_guard_started)
    {
      return -ENODEV;
    }

  if (file_write(console, ready, sizeof(ready) - 1) != sizeof(ready) - 1)
    {
      ret = -EIO;
      goto out;
    }

  for (block = 0; block < 32; block++)
    {
      for (i = 0; i < 128; i++)
        {
          transferred = file_read(console, &byte, 1);
          if (transferred != 1 || byte != digits[(block + i) % 16])
            {
              ret = transferred < 0 ? (int)transferred : -EBADMSG;
              goto out;
            }

          received++;
        }

      ret = file_ioctl(&g_uart_guard, WDIOC_KEEPALIVE, 0);
      if (ret < 0)
        {
          goto out;
        }

      length = snprintf(result, sizeof(result), "UARTIRQTEST BLOCK %u\n", block);
      if (file_write(console, result, length) != length)
        {
          ret = -EIO;
          goto out;
        }
    }

out:
  /* A failed receive diagnostic keeps the reset guard running. */

  if (ret == 0 && file_ioctl(&g_uart_guard, WDIOC_STOP, 0) < 0)
    {
      ret = -EUCLEAN;
    }

  if (file_close(&g_uart_guard) < 0)
    {
      ret = -EUCLEAN;
    }

  g_uart_guard_started = 0;
  interrupts = raspi4b_console_rx_interrupts();
  if (ret == 0 && interrupts == 0)
    {
      ret = -EIO;
    }

  length = snprintf(result, sizeof(result),
                    "UARTIRQTEST %s bytes=%u irq=%u error=%d\n",
                    ret == 0 ? "PASS" : "FAIL", received, interrupts, ret);
  (void)file_write(console, result, length);
  return ret;
}
