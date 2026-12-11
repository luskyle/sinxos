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
#if defined(CONFIG_DEVICE_TREE) || defined(CONFIG_RASPI4B_TIMER_SELFTEST) || \
    defined(CONFIG_RASPI4B_GPIO_SELFTEST) || defined(CONFIG_RASPI4B_EMMC2_SELFTEST) || \
    defined(CONFIG_RASPI4B_SD_READONLY)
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
#ifdef CONFIG_RASPI4B_GPIO_SELFTEST
int raspi4b_gpio_selftest(void);
#endif
#ifdef CONFIG_RASPI4B_EMMC2_SELFTEST
#  include "raspi4b_emmc2.h"
int raspi4b_emmc2_selftest(struct raspi4b_emmc2_info_s *info);
#endif
#ifdef CONFIG_RASPI4B_SD_READONLY
#  include "raspi4b_sd.h"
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
#ifdef CONFIG_RASPI4B_SD_FAT
  {
    char result[96];
    int status = raspi4b_sd_fat_status();
    int length = status == 0 ?
      snprintf(result, sizeof(result), "SD: FAT root mounted read-write\n") :
      snprintf(result, sizeof(result),
               "SD: FAT root unavailable at %s: %d\n",
               raspi4b_sd_stage(), status);

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format FAT root result", -EIO);
      }
  }
#ifdef CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP
  if (raspi4b_sd_fat_status() == 0)
    {
      char result[80];
      int test_ret = raspi4b_sd_partition_selftest();
      int length = snprintf(result, sizeof(result),
                            "SDPARTTEST %s error=%d\n",
                            test_ret == 0 ? "PASS" : "FAIL", test_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format SD partition self-test result", -EIO);
        }
    }
#endif
#elif defined(CONFIG_RASPI4B_SD_READONLY) && \
    !defined(CONFIG_RASPI4B_SD_READ_SELFTEST) && \
    !defined(CONFIG_RASPI4B_SD_WRITE_SELFTEST)
  {
    char result[96];
    int sd_ret = raspi4b_sd_register();
    int length;

    if (sd_ret == 0)
      {
#ifdef CONFIG_RASPI4B_SD_WRITE
        length = snprintf(result, sizeof(result),
                          "SD: /dev/mmcsd0 registered (writes enabled)\n");
#else
        length = snprintf(result, sizeof(result),
                          "SD: /dev/mmcsd0 ready (read-only)\n");
#endif
      }
    else
      {
        length = snprintf(result, sizeof(result),
                          "SD: initialization failed at %s: %d\n",
                          raspi4b_sd_stage(), sd_ret);
      }

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format SD initialization result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_SD_READ_SELFTEST
  {
    char result[160];
    struct raspi4b_sd_test_result_s info = { 0 };
    int test_ret = raspi4b_sd_selftest(&info);
    int length = snprintf(result, sizeof(result),
                          "SDREADTEST %s stage=%s sectors=%llu first=%08x second=%08x last=%08x error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL",
                          raspi4b_sd_stage(), (unsigned long long)info.sectors,
                          info.first_crc, info.second_crc, info.last_crc,
                          test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format SD read self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_SD_WRITE_SELFTEST
  {
    char result[112];
    uint64_t sectors = 0;
    int test_ret = raspi4b_sd_write_selftest(&sectors);
    int length = snprintf(result, sizeof(result),
                          "SDWRITETEST %s stage=%s sectors=%llu error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL",
                          raspi4b_sd_stage(), (unsigned long long)sectors,
                          test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format SD write self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_EMMC2_SELFTEST
  {
    char result[128];
    struct raspi4b_emmc2_info_s info = { 0 };
    int test_ret = raspi4b_emmc2_selftest(&info);
    int length = snprintf(result, sizeof(result),
                          "EMMC2TEST %s present=%u state=0x%08x caps=0x%08x error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL",
                          (info.present_state >> 16) & 1u,
                          info.present_state, info.capabilities, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format eMMC2 self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_GPIO_SELFTEST
  {
    char result[96];
    int test_ret = raspi4b_gpio_selftest();
    int length = snprintf(result, sizeof(result),
                          "GPIOTEST %s mode=%s error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL",
#ifdef CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP
                          "qemu-output",
#else
                          "hardware-readonly",
#endif
                          test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format GPIO self-test result", -EIO);
      }
  }
#endif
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
