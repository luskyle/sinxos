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
#ifdef CONFIG_RASPI4B_QEMU_UART_SELFTEST
#  include "sinxos/libs/clock.h"
#  include "sinxos/sched.h"
#  include "sinxos/stdio.h"
#  include "sinxos/time.h"
#  if !defined(CONFIG_SCHED_CPULOAD_SYSCLK) || defined(CONFIG_SCHED_CPULOAD_NONE)
#    error "UART scheduling diagnostic requires system-clock CPU load sampling"
#  endif
#endif
#ifdef CONFIG_RASPI4B_QEMU_UART_OVERRUN_SELFTEST
#  include "sinxos/arch/arch.h"
#endif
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
int raspi4b_irq_state_selftest(void);
int raspi4b_irq_dispatch_selftest(void);
int raspi4b_timer_catchup_selftest(unsigned long long *elapsed_ticks,
                                  unsigned long long *wake_ticks);
int raspi4b_sched_queue_selftest(unsigned long long *elapsed_ticks);
int raspi4b_sched_fifo_selftest(void);
int raspi4b_task_lifecycle_selftest(int *used_before, int *used_after);
#  if defined(CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP) && defined(CONFIG_BUILD_FLAT)
int raspi4b_heap_alignment_selftest(void);
int raspi4b_task_stack_overflow_selftest(int *stack_result,
                                         unsigned long long *stack_size);
int raspi4b_user_stack_selftest(int *stack_result,
                                unsigned long long *stack_size);
int raspi4b_task_alloc_failure_selftest(int *observed_errno,
                                        int *used_before, int *used_after);
int raspi4b_task_args_failure_selftest(int *observed_errno,
                                       int *used_before, int *used_after);
int raspi4b_task_input_selftest(void);
#  endif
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

#ifdef CONFIG_RASPI4B_QEMU_UART_SELFTEST
static int raspi4b_uart_load_worker(int argc, char *argv[])
{
  const struct timespec settle = {0, 100000000};
  const struct timespec sample = {1, 0};
  struct cpuload_s before;
  struct cpuload_s after;
  struct file file;
  char message[112];
  clock_t idle;
  clock_t total;
  ssize_t written;
  int length;
  int ret;

  (void)argc;
  (void)argv;
  if (nanosleep(&settle, NULL) < 0)
    {
      ret = -errno;
      raspi4b_console_error("UART load settle", ret);
      return ret;
    }

  ret = clock_cpuload(0, &before);
  if (ret < 0)
    {
      raspi4b_console_error("UART load sample", ret);
      return ret;
    }

  if (nanosleep(&sample, NULL) < 0)
    {
      ret = -errno;
      raspi4b_console_error("UART load wait", ret);
      return ret;
    }

  ret = clock_cpuload(0, &after);
  if (ret < 0)
    {
      raspi4b_console_error("UART load sample", ret);
      return ret;
    }

  if (after.total < before.total || after.active < before.active)
    {
      raspi4b_console_error("UART load counter rescaled", -ERANGE);
      return -ERANGE;
    }

  total = after.total - before.total;
  idle = after.active - before.active;
  if (total == 0 || idle > total)
    {
      raspi4b_console_error("UART load counters", -ERANGE);
      return -ERANGE;
    }

  length = snprintf(message, sizeof(message),
                    "\r\nUARTLOADTEST idle=%llu total=%llu\r\n",
                    (unsigned long long)idle, (unsigned long long)total);
  if (length <= 0 || (size_t)length >= sizeof(message))
    {
      raspi4b_console_error("UART load format", -EIO);
      return -EIO;
    }

  ret = file_open(&file, "/dev/console", O_WRONLY);
  if (ret < 0)
    {
      raspi4b_console_error("UART load open", ret);
      return ret;
    }

  written = file_write(&file, message, (size_t)length);
  if (written != length)
    {
      ret = written < 0 ? (int)written : -EIO;
      raspi4b_console_error("UART load write", ret);
    }

  {
    int close_ret = file_close(&file);
    if (close_ret < 0)
      {
        raspi4b_console_error("UART load close", close_ret);
        ret = close_ret;
      }
  }

  return ret;
}

static int raspi4b_uart_test_worker(int argc, char *argv[])
{
  static const char message[] = "UARTIDLETEST PASS\r\n";
  struct file file;
  ssize_t written;
  int ret;

  (void)argc;
  (void)argv;
  ret = file_open(&file, "/dev/console", O_WRONLY);
  if (ret < 0)
    {
      raspi4b_console_error("UART test open", ret);
      return ret;
    }

  written = file_write(&file, message, sizeof(message) - 1);
  if (written != (ssize_t)(sizeof(message) - 1))
    {
      ret = written < 0 ? (int)written : -EIO;
      raspi4b_console_error("UART test write", ret);
    }

  {
    int close_ret = file_close(&file);
    if (close_ret < 0)
      {
        raspi4b_console_error("UART test close", close_ret);
        ret = close_ret;
      }
  }

  return ret;
}

static int raspi4b_uart_test_start(void)
{
  struct sched_param param;

  if (sched_getparam(0, &param) < 0)
    {
      return -errno;
    }

  if (param.sched_priority <= SCHED_PRIORITY_MIN ||
      param.sched_priority >= SCHED_PRIORITY_MAX)
    {
      return -ERANGE;
    }

  if (task_create("uart-load-test", param.sched_priority + 1, 4096,
                  raspi4b_uart_load_worker, NULL) < 0)
    {
      return -errno;
    }

  if (task_create("uart-idle-test", param.sched_priority - 1, 4096,
                  raspi4b_uart_test_worker, NULL) < 0)
    {
      return -errno;
    }

  return 0;
}
#endif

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

#ifdef CONFIG_RASPI4B_QEMU_UART_OVERRUN_SELFTEST
  {
    static const char test_ready[] = "UARTOVERRUNTEST READY\n";
    static const char overflow[] = "UARTOVERRUNTEST OVERFLOW\n";
    static const char byte[] = "UARTOVERRUNTEST BYTE x\n";
    char ch;
    ssize_t read_ret;

    raspi4b_shell_write(&console, test_ready, sizeof(test_ready) - 1);
    up_udelay(3000000);
    read_ret = file_read(&console.file, &ch, 1);
    if (read_ret == -EOVERFLOW)
      {
        raspi4b_shell_write(&console, overflow, sizeof(overflow) - 1);
        ret = console.error;
      }
    else if (read_ret == 1 && ch == 'x')
      {
        raspi4b_shell_write(&console, byte, sizeof(byte) - 1);
        ret = console.error;
      }
    else
      {
        ret = read_ret < 0 ? (int)read_ret : -EIO;
        raspi4b_console_error("UART overflow test", ret);
      }

    close_ret = file_close(&console.file);
    if (close_ret < 0)
      {
        raspi4b_console_error("UART overflow test close", close_ret);
        return close_ret;
      }

    return ret;
  }
#endif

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
    unsigned long long catchup_ticks = 0;
    unsigned long long wake_ticks = 0;
    unsigned long long queue_ticks = 0;
    int used_before = 0;
    int used_after = 0;
#  if defined(CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP) && defined(CONFIG_BUILD_FLAT)
    int observed_errno = 0;
    int stack_result = 0;
    unsigned long long stack_size = 0;
    int failure_before = 0;
    int failure_after = 0;
#  endif
    int test_ret = raspi4b_irq_state_selftest();
    int length = snprintf(result, sizeof(result), "IRQSTATETEST %s error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL", test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format IRQ state self-test result", -EIO);
      }

    test_ret = raspi4b_irq_dispatch_selftest();
    length = snprintf(result, sizeof(result),
                      "IRQDISPATCHTEST %s error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL", test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format IRQ dispatch self-test result", -EIO);
      }

    test_ret = raspi4b_timer_selftest(&elapsed_us);
    length = snprintf(result, sizeof(result),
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

    test_ret = raspi4b_timer_catchup_selftest(&catchup_ticks, &wake_ticks);
    length = snprintf(result, sizeof(result),
                      "CATCHUPTEST %s ticks=%llu wake_ticks=%llu error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL",
                      catchup_ticks, wake_ticks, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format catch-up self-test result", -EIO);
      }

    test_ret = raspi4b_sched_queue_selftest(&queue_ticks);
    length = snprintf(result, sizeof(result),
                      "SCHEDQTEST %s counter_ticks=%llu error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL",
                      queue_ticks, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format scheduler self-test result", -EIO);
      }

    test_ret = raspi4b_sched_fifo_selftest();
    length = snprintf(result, sizeof(result),
                      "FIFOTEST %s error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL", test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format FIFO self-test result", -EIO);
      }

#  if defined(CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP) && defined(CONFIG_BUILD_FLAT)
    test_ret = raspi4b_heap_alignment_selftest();
    length = snprintf(result, sizeof(result),
                      "HEAPALIGNTEST %s error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL", test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format heap alignment self-test result", -EIO);
      }

    test_ret = raspi4b_task_input_selftest();
    length = snprintf(result, sizeof(result),
                      "TASKINPUTTEST %s error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL", test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format task input self-test result", -EIO);
      }

    test_ret = raspi4b_user_stack_selftest(&stack_result, &stack_size);
    length = snprintf(result, sizeof(result),
                      "USERSTACKTEST %s result=%d size=%llu error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL",
                      stack_result, stack_size, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format user stack self-test result", -EIO);
      }

    test_ret = raspi4b_task_stack_overflow_selftest(&stack_result, &stack_size);
    length = snprintf(result, sizeof(result),
                      "TASKSTACKTEST %s result=%d size=%llu error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL",
                      stack_result, stack_size, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format task stack self-test result", -EIO);
      }

    test_ret = raspi4b_task_alloc_failure_selftest(&observed_errno,
                                                   &failure_before,
                                                   &failure_after);
    length = snprintf(result, sizeof(result),
                      "TASKFAILTEST %s errno=%d before=%d after=%d error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL",
                      observed_errno, failure_before, failure_after, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format task failure self-test result", -EIO);
      }
#  endif

    test_ret = raspi4b_task_lifecycle_selftest(&used_before, &used_after);
    length = snprintf(result, sizeof(result),
                      "TASKLIFETEST %s before=%d after=%d error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL",
                      used_before, used_after, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format task lifecycle self-test result", -EIO);
      }
#  if defined(CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP) && defined(CONFIG_BUILD_FLAT)
    test_ret = raspi4b_task_args_failure_selftest(&observed_errno,
                                                  &failure_before,
                                                  &failure_after);
    length = snprintf(result, sizeof(result),
                      "TASKARGTEST %s errno=%d before=%d after=%d error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL",
                      observed_errno, failure_before, failure_after, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format task arguments self-test result", -EIO);
      }
#  endif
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

#ifdef CONFIG_RASPI4B_QEMU_UART_SELFTEST
  ret = raspi4b_uart_test_start();
  if (ret < 0)
    {
      raspi4b_console_error("start UART scheduling test", ret);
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
