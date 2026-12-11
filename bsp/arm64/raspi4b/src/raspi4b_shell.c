/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_shell.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/shell.h"
#if defined(CONFIG_DEVICE_TREE) || defined(CONFIG_RASPI4B_TIMER_SELFTEST)
#  include "sinxos/stdio.h"
#endif
#ifdef CONFIG_DEVICE_TREE
#  include "sinxos/libs/fdt.h"
#endif

#include "raspi4b_console.h"
#include "raspi4b_reset.h"

#ifdef CONFIG_RASPI4B_TIMER_SELFTEST
int raspi4b_timer_selftest(unsigned long long *elapsed_us);
#endif

struct raspi4b_shell_console_s
{
  struct file file;
  int error;
};

static int raspi4b_shell_read_char(void *arg, char *ch)
{
  struct raspi4b_shell_console_s *console = arg;
  ssize_t ret;

  if (console->error < 0)
    {
      return console->error;
    }

  ret = file_read(&console->file, ch, 1);
  if (ret != 1)
    {
      console->error = ret < 0 ? (int)ret : -EIO;
      raspi4b_console_error("read /dev/console", console->error);
      return console->error;
    }

  return 0;
}

static int raspi4b_shell_write_bytes(struct raspi4b_shell_console_s *console,
                                     const char *data, size_t length)
{
  while (length > 0)
    {
      ssize_t ret = file_write(&console->file, data, length);
      if (ret <= 0)
        {
          return ret < 0 ? (int)ret : -EIO;
        }

      data += ret;
      length -= ret;
    }

  return 0;
}

static void raspi4b_shell_write(void *arg, const char *data, size_t length)
{
  struct raspi4b_shell_console_s *console = arg;
  size_t start = 0;
  size_t i;
  int ret = 0;

  if (console->error < 0)
    {
      return;
    }

  for (i = 0; i < length && ret == 0; i++)
    {
      if (data[i] == '\n')
        {
          ret = raspi4b_shell_write_bytes(console, data + start, i - start);
          if (ret == 0)
            {
              ret = raspi4b_shell_write_bytes(console, "\r\n", 2);
            }

          start = i + 1;
        }
    }

  if (ret == 0)
    {
      ret = raspi4b_shell_write_bytes(console, data + start, length - start);
    }

  if (ret < 0)
    {
      console->error = ret;
      raspi4b_console_error("write /dev/console", ret);
    }
}

static int raspi4b_shell_reboot(void *arg)
{
  (void)arg;
  return raspi4b_reset();
}

int sinxos_shell_main(int argc, char *argv[])
{
  struct raspi4b_shell_console_s console = { 0 };
  const struct sinxos_shell_io_s io =
  {
    .arg       = &console,
    .read_char = raspi4b_shell_read_char,
    .write     = raspi4b_shell_write,
    .prompt    = "sinxos-rpi4b> ",
    .reboot    = raspi4b_shell_reboot,
  };
  static const char ready[] = "SinxOS Raspberry Pi 4B shell ready\n";
  int ret;
  int close_ret;

  (void)argc;
  (void)argv;

  ret = file_open(&console.file, "/dev/console", O_RDWR);
  if (ret < 0)
    {
      raspi4b_console_error("open /dev/console", ret);
      return ret;
    }

  raspi4b_shell_write(&console, ready, sizeof(ready) - 1);
#ifdef CONFIG_RASPI4B_TIMER_SELFTEST
  {
    char result[96];
    unsigned long long elapsed_us = 0;
    int test_ret = raspi4b_timer_selftest(&elapsed_us);
    int length = snprintf(result, sizeof(result),
                          "TIMERTEST %s elapsed_us=%llu error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL",
                          elapsed_us, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format timer self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_DEVICE_TREE
  if (fdt_get() != NULL)
    {
      char fdt_status[80];
      int length = snprintf(fdt_status, sizeof(fdt_status),
                            "DTB: registered (%u bytes)\n",
                            fdt_get_size());
      if (length > 0 && (size_t)length < sizeof(fdt_status))
        {
          raspi4b_shell_write(&console, fdt_status, (size_t)length);
        }
    }
  else
    {
      static const char unavailable[] = "DTB: unavailable\n";
      raspi4b_shell_write(&console, unavailable, sizeof(unavailable) - 1);
    }
#endif

  ret = console.error < 0 ? console.error : sinxos_shell_run(&io);
  close_ret = file_close(&console.file);
  if (close_ret < 0)
    {
      raspi4b_console_error("close /dev/console", close_ret);
      if (ret >= 0)
        {
          ret = close_ret;
        }
    }

  return ret;
}
