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
#ifdef CONFIG_RASPI4B_NET_SELFTEST
#  include "sinxos/libs/net/net.h"
#  include "sinxos/netinet/in.h"
#  include "sinxos/stdio.h"
#endif
#ifdef CONFIG_RASPI4B_LOOPBACK_SELFTEST
#  include "sinxos/libs/signal.h"
#  include "sinxos/string.h"
#  include "sinxos/sys/time.h"
#endif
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
    defined(CONFIG_RASPI4B_GENET_SELFTEST) || defined(CONFIG_RASPI4B_SD_READONLY) || \
    defined(CONFIG_RASPI4B_EL2_SELFTEST) || defined(CONFIG_RASPI4B_EXCEPTION_SELFTEST)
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
#  ifdef CONFIG_BUILD_FLAT
int raspi4b_signal_selftest(void);
#  endif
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
#ifdef CONFIG_RASPI4B_MAILBOX_SELFTEST
#  include "raspi4b_mailbox.h"
#endif
#ifdef CONFIG_RASPI4B_PCIE_SELFTEST
#  include "raspi4b_pcie.h"
#endif
#ifdef CONFIG_RASPI4B_EL2_SELFTEST
extern uint64_t g_raspi4b_el2_hcr;
extern uint64_t g_raspi4b_el2_vbar;
extern bool g_raspi4b_el2_seen;
#  ifdef CONFIG_RASPI4B_EL2_AMO_SELFTEST
#    include "sinxos/arch/arm64/arm64_arch.h"
extern uint64_t g_raspi4b_el2_hcr_before;
#  endif
#endif
#ifdef CONFIG_RASPI4B_EXCEPTION_SELFTEST
int raspi4b_exception_selftest(void);
#endif
#ifdef CONFIG_RASPI4B_GENET_SELFTEST
#  include "raspi4b_genet.h"
#endif
#ifdef CONFIG_RASPI4B_GENET_PHY_SELFTEST
#  include <arch/chip/chip.h>
extern char _sbss[];
extern char _ebss[];
int raspi4b_cache_selftest(unsigned int *line_size, uintptr_t *address,
                           size_t *length);
int raspi4b_cache_geometry_selftest(unsigned long *expected,
                                    unsigned long *observed);
#endif
#ifdef CONFIG_RASPI4B_GENET_PHY_RESTART_SELFTEST
int raspi4b_genet_restart_selftest(
  const struct raspi4b_genet_resources_s *resources);
#endif
#ifdef CONFIG_RASPI4B_GENET_PHY_INIT_SELFTEST
int raspi4b_genet_phy_init_selftest(
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_phy_init_result_s *result);
#endif
#ifdef CONFIG_RASPI4B_GENET_MAC_SELFTEST
int raspi4b_genet_mac_selftest(
  const struct raspi4b_genet_resources_s *resources,
  const unsigned char address[6]);
int raspi4b_genet_mac_link_selftest(
  const struct raspi4b_genet_resources_s *resources,
  const struct raspi4b_genet_link_s *link);
#endif
#ifdef CONFIG_RASPI4B_GENET_RGMII_SELFTEST
int raspi4b_genet_rgmii_selftest(
  const struct raspi4b_genet_resources_s *resources,
  uint32_t *original_port, uint32_t *original_oob);
#endif
#ifdef CONFIG_RASPI4B_GENET_DMA_STOP_SELFTEST
int raspi4b_genet_dma_stop_selftest(
  const struct raspi4b_genet_resources_s *resources);
#endif
#ifdef CONFIG_RASPI4B_GENET_DMA_LOOPBACK_SELFTEST
int raspi4b_genet_loopback_selftest(
  const void *fdt, unsigned int fdt_size,
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_loopback_result_s *result);
#endif
#ifdef CONFIG_RASPI4B_RNG200_SELFTEST
int raspi4b_rng200_selftest(void);
#endif
#ifdef CONFIG_RASPI4B_THERMAL_SELFTEST
int raspi4b_thermal_selftest(int *millidegrees, uint32_t *raw);
#endif

#ifdef CONFIG_RASPI4B_NET_SELFTEST
static int raspi4b_net_selftest(void)
{
  struct socket sockets[2] = { 0 };
  struct sockaddr_in address = { 0 };
  int opened = 0;
  int ret;
  int close_ret;

  address.sin_family = AF_INET;
  address.sin_port = HTONS(55555);
  address.sin_addr.s_addr = INADDR_ANY;

  for (opened = 0; opened < 2; opened++)
    {
      ret = psock_socket(PF_INET, SOCK_DGRAM, 0, &sockets[opened]);
      if (ret < 0)
        {
          goto out;
        }
    }

  ret = psock_bind(&sockets[0], (const struct sockaddr *)&address,
                   sizeof(address));
  if (ret < 0)
    {
      goto out;
    }

  ret = psock_bind(&sockets[1], (const struct sockaddr *)&address,
                   sizeof(address));
  if (ret != -EADDRINUSE)
    {
      ret = ret < 0 ? ret : -EIO;
      goto out;
    }

  ret = psock_close(&sockets[0]);
  if (ret < 0)
    {
      goto out;
    }

  ret = psock_bind(&sockets[1], (const struct sockaddr *)&address,
                   sizeof(address));

out:
  while (opened > 0)
    {
      opened--;
      if (sockets[opened].s_conn != NULL)
        {
          close_ret = psock_close(&sockets[opened]);
          if (ret == 0 && close_ret < 0)
            {
              ret = close_ret;
            }
        }
    }

  return ret;
}
#endif

#ifdef CONFIG_RASPI4B_LOOPBACK_SELFTEST
static int raspi4b_loopback_selftest(void)
{
  static const char payload[] = "sinxos-loopback";
  struct socket sockets[2] = { 0 };
  struct sockaddr_in address = { 0 };
  struct timeval timeout = { .tv_sec = 2, .tv_usec = 0 };
  char received[sizeof(payload)] = { 0 };
  int opened = 0;
  int ret;
  int close_ret;
  int i;
  ssize_t transferred;

  for (opened = 0; opened < 2; opened++)
    {
      ret = psock_socket(PF_INET, SOCK_DGRAM, 0, &sockets[opened]);
      if (ret < 0)
        {
          goto out;
        }
    }

  address.sin_family = AF_INET;
  address.sin_port = HTONS(55556);
  address.sin_addr.s_addr = HTONL(INADDR_LOOPBACK);
  ret = psock_bind(&sockets[0], (const struct sockaddr *)&address,
                   sizeof(address));
  if (ret < 0)
    {
      goto out;
    }

  ret = psock_setsockopt(&sockets[1], SOL_SOCKET, SO_SNDTIMEO,
                         &timeout, sizeof(timeout));
  if (ret < 0)
    {
      goto out;
    }

  transferred = psock_sendto(&sockets[1], payload, sizeof(payload), 0,
                             (const struct sockaddr *)&address,
                             sizeof(address));
  if (transferred != sizeof(payload))
    {
      ret = transferred < 0 ? (int)transferred : -EIO;
      goto out;
    }

  ret = -ETIMEDOUT;
  for (i = 0; i < 100; i++)
    {
      transferred = psock_recvfrom(&sockets[0], received, sizeof(received),
                                   MSG_DONTWAIT, NULL, NULL);
      if (transferred != -EAGAIN)
        {
          ret = transferred < 0 ? (int)transferred :
                transferred == sizeof(payload) &&
                memcmp(received, payload, sizeof(payload)) == 0 ? 0 : -EIO;
          break;
        }

      close_ret = nxsig_usleep(20000);
      if (close_ret < 0)
        {
          ret = close_ret;
          break;
        }
    }

out:
  while (opened > 0)
    {
      opened--;
      close_ret = psock_close(&sockets[opened]);
      if (ret == 0 && close_ret < 0)
        {
          ret = close_ret;
        }
    }

  return ret;
}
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

#ifdef CONFIG_RASPI4B_RNG200_SELFTEST
  {
    char result[96];
    int test_ret = raspi4b_rng200_selftest();
    int length = snprintf(result, sizeof(result), "RNG200TEST %s error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL", test_ret);

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format RNG200 self-test result", -EIO);
      }
  }
#endif

#ifdef CONFIG_RASPI4B_THERMAL_SELFTEST
  {
    char result[128];
    int temperature = 0;
    uint32_t raw = 0;
    int test_ret = raspi4b_thermal_selftest(&temperature, &raw);
    int length = snprintf(result, sizeof(result),
                          "THERMALTEST %s error=%d temp_mC=%d raw=0x%08x\n",
                          test_ret == 0 ? "PASS" : "FAIL", test_ret,
                          temperature, (unsigned int)raw);

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format thermal self-test result", -EIO);
      }
  }
#endif

#ifdef CONFIG_RASPI4B_NET_SELFTEST
  {
    char result[96];
    int test_ret = raspi4b_net_selftest();
    int length;

    length = snprintf(result, sizeof(result), "NETTEST %s error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL", test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format network self-test result", -EIO);
      }
  }
#endif

#ifdef CONFIG_RASPI4B_LOOPBACK_SELFTEST
  {
    char result[96];
    int test_ret = raspi4b_loopback_selftest();
    int length = snprintf(result, sizeof(result), "LOOPBACKTEST %s error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL", test_ret);

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format loopback self-test result", -EIO);
      }
  }
#endif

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

#ifdef CONFIG_RASPI4B_EL2_SELFTEST
  {
    uint64_t vbar_el1;
    char result[160];
    int length;

    __asm__ volatile ("mrs %0, vbar_el1" : "=r" (vbar_el1));
    length = snprintf(result, sizeof(result),
                      "EL2TEST %s hcr=0x%016llx vbar2=0x%016llx "
                      "vbar1=0x%016llx\n",
                      g_raspi4b_el2_seen ? "PASS" : "UNAVAILABLE",
                      (unsigned long long)g_raspi4b_el2_hcr,
                      (unsigned long long)g_raspi4b_el2_vbar,
                      (unsigned long long)vbar_el1);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format EL2 diagnostic", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_EL2_AMO_SELFTEST
  {
    char result[160];
    bool ok = g_raspi4b_el2_seen &&
              (g_raspi4b_el2_hcr & HCR_AMO_BIT) == 0 &&
              ((g_raspi4b_el2_hcr ^ g_raspi4b_el2_hcr_before) &
               ~((uint64_t)HCR_AMO_BIT)) == 0;
    int length = snprintf(result, sizeof(result),
                          "EL2AMOTEST %s before=0x%016llx after=0x%016llx\n",
                          ok ? "PASS" : "FAIL",
                          (unsigned long long)g_raspi4b_el2_hcr_before,
                          (unsigned long long)g_raspi4b_el2_hcr);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format EL2 AMO diagnostic", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_EXCEPTION_SELFTEST
  {
    char result[96];
    int test_ret = raspi4b_exception_selftest();
    int length = snprintf(result, sizeof(result),
                          "BRKTEST %s error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL", test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format breakpoint diagnostic", -EIO);
      }
  }
#endif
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
    char result[192];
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
#ifdef CONFIG_RASPI4B_MAILBOX_SELFTEST
  {
    char result[128];
    uint32_t revision = 0;
    uint32_t temperature = 0;
    uint32_t uart_hz = 0;
    int test_ret = raspi4b_mailbox_selftest(&revision, &temperature, &uart_hz);
    int length = snprintf(result, sizeof(result),
                          "MAILBOXTEST %s error=%d revision=0x%08x temp_mC=%u uart_hz=%u\n",
                          test_ret == 0 ? "PASS" : "FAIL",
                          test_ret, revision, temperature, uart_hz);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format mailbox self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_PCIE_SELFTEST
  {
    char result[256];
    struct raspi4b_pcie_resources_s info = { 0 };
    int test_ret = raspi4b_pcie_resources(fdt_get(), fdt_get_size(), &info);
    int length = snprintf(result, sizeof(result),
                          "PCIETEST %s error=%d reg=0x%llx/0x%llx irq=%u,%u flags=0x%x,0x%x mem=0x%llx/0x%llx/0x%llx dma=0x%llx/0x%llx/0x%llx\n",
                          test_ret == 0 ? "PASS" : "FAIL", test_ret,
                          info.address, info.size, info.irq[0], info.irq[1],
                          info.irq_flags[0], info.irq_flags[1], info.pci_address,
                          info.cpu_address, info.window_size, info.dma_address,
                          info.dma_cpu_address, info.dma_size);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format PCIe resource result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_GENET_SELFTEST
  {
    char result[160];
    struct raspi4b_genet_resources_s info = { 0 };
    int test_ret = raspi4b_genet_discover(fdt_get(), fdt_get_size(), &info);
    int length = snprintf(result, sizeof(result),
                          "GENETTEST %s addr=0x%llx size=0x%llx mdio=0x%llx/0x%llx irq=%u,%u flags=0x%x,0x%x phy=%u error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL", info.address,
                          info.size, info.mdio_address, info.mdio_size,
                          info.irq[0], info.irq[1],
                          info.irq_flags[0], info.irq_flags[1],
                          info.phy_address, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format GENET resource result", -EIO);
      }
    {
      unsigned long long dma = 0;
      int dma_ret = raspi4b_genet_dma_translate(fdt_get(), fdt_get_size(),
                                                0x1000, 0x1000, &dma);

      length = snprintf(result, sizeof(result),
                        "GENETDMATEST %s sample=0x1000/0x1000 dma=0x%llx error=%d\n",
                        dma_ret == 0 ? "PASS" : "FAIL", dma, dma_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET DMA result", -EIO);
        }
    }
#ifdef CONFIG_RASPI4B_GENET_PHY_SELFTEST
    {
      unsigned char mac[6];
      int mac_ret = raspi4b_genet_mac_address(fdt_get(), fdt_get_size(),
                                               mac);

      length = snprintf(result, sizeof(result),
                        "GENETMACTEST %s error=%d\n",
                        mac_ret == 0 ? "PASS" : "FAIL", mac_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET MAC address result", -EIO);
        }
#ifdef CONFIG_RASPI4B_GENET_MAC_SELFTEST
      if (mac_ret == 0)
        {
          mac_ret = raspi4b_genet_mac_selftest(&info, mac);
        }

      length = snprintf(result, sizeof(result),
                        "GENETMACWRITETEST %s error=%d\n",
                        mac_ret == 0 ? "PASS" : "FAIL", mac_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET MAC write result", -EIO);
        }
#endif
    }
    {
      unsigned long expected = 0;
      unsigned long observed = 0;
      int cache_ret = raspi4b_cache_geometry_selftest(&expected, &observed);

      length = snprintf(result, sizeof(result),
                        "GENETGEOMETRYTEST %s l1=%lu read=%lu error=%d\n",
                        cache_ret == 0 ? "PASS" : "FAIL",
                        expected, observed, cache_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format cache geometry result", -EIO);
        }
    }
    {
      unsigned int line_size = 0;
      uintptr_t address = 0;
      size_t buffer_length = 0;
      unsigned long long dma_address = 0;
      int cache_ret = raspi4b_cache_selftest(&line_size, &address,
                                              &buffer_length);
      int dma_ret = cache_ret;

      length = snprintf(result, sizeof(result),
                        "GENETCACHETEST %s line=%u error=%d\n",
                        cache_ret == 0 ? "PASS" : "FAIL",
                        line_size, cache_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET cache result", -EIO);
        }

      if (dma_ret == 0)
        {
          /* The flat Pi 4B RAM mapping is identity mapped. */

          if (address < (uintptr_t)_sbss || address >= (uintptr_t)_ebss ||
              buffer_length > (uintptr_t)_ebss - address ||
              address >= CONFIG_RAM_END ||
              buffer_length > CONFIG_RAM_END - address)
            {
              dma_ret = -ERANGE;
            }
          else
            {
              dma_ret = raspi4b_genet_dma_translate(
                fdt_get(), fdt_get_size(), address, buffer_length,
                &dma_address);
            }
        }

      length = snprintf(result, sizeof(result),
                        "GENETDMABUFTEST %s addr=0x%llx size=%lu dma=0x%llx error=%d\n",
                        dma_ret == 0 ? "PASS" : "FAIL",
                        (unsigned long long)address,
                        (unsigned long)buffer_length, dma_address, dma_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET DMA buffer result", -EIO);
        }
    }

    {
      struct raspi4b_genet_state_s state = { 0 };
      int state_ret = test_ret;

      if (state_ret == 0)
        {
          state_ret = raspi4b_genet_read_state(&info, &state);
        }

      length = snprintf(result, sizeof(result),
                        "GENETREGTEST %s revision=0x%08x mac=0x%08x rx_dma=0x%08x tx_dma=0x%08x error=%d\n",
                        state_ret == 0 ? "PASS" : "FAIL", state.revision,
                        state.mac_command, state.rx_dma_control,
                        state.tx_dma_control, state_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET register result", -EIO);
        }

      length = snprintf(result, sizeof(result),
                        "GENETDMASTATUS %s rx=0x%08x tx=0x%08x error=%d\n",
                        state_ret == 0 ? "PASS" : "FAIL",
                        state.rx_dma_status, state.tx_dma_status, state_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET DMA status result", -EIO);
        }
#ifdef CONFIG_RASPI4B_GENET_DMA_STOP_SELFTEST
      {
        int stop_ret = state_ret;

        if (stop_ret == 0)
          {
            stop_ret = raspi4b_genet_dma_stop_selftest(&info);
          }

        length = snprintf(result, sizeof(result),
                          "GENETDMASTOPTEST %s error=%d\n",
                          stop_ret == 0 ? "PASS" : "FAIL", stop_ret);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }
        else
          {
            raspi4b_console_error("format GENET DMA stop result", -EIO);
          }
      }
#endif
    }

    {
      unsigned long id = 0;
      unsigned int status = 0;
      int phy_ret = test_ret;

      if (phy_ret == 0)
        {
          phy_ret = raspi4b_genet_phy_id(&info, &id);
        }

      if (phy_ret == 0)
        {
          phy_ret = raspi4b_genet_phy_read(&info, 1, &status);
        }

      if (phy_ret == 0)
        {
          phy_ret = raspi4b_genet_phy_read(&info, 1, &status);
        }

      length = snprintf(result, sizeof(result),
                        "GENETPHYTEST %s id=0x%08lx status=0x%04x link=%u autoneg=%u error=%d\n",
                        phy_ret == 0 ? "PASS" : "FAIL",
                        id, status, (status >> 2) & 1u,
                        (status >> 5) & 1u, phy_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET PHY result", -EIO);
        }
    }
    {
      struct raspi4b_genet_link_s link = { 0 };
      int link_ret = test_ret;

      if (link_ret == 0)
        {
          link_ret = raspi4b_genet_negotiated_link(&info, &link);
        }

      length = snprintf(result, sizeof(result),
                        "GENETLINKTEST %s speed=%u full=%u error=%d\n",
                        link_ret == 0 ? "PASS" : "FAIL",
                        link.speed_mbps, link.full_duplex, link_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET link result", -EIO);
        }
#ifdef CONFIG_RASPI4B_GENET_MAC_SELFTEST
      if (link_ret == 0)
        {
          link_ret = raspi4b_genet_mac_link_selftest(&info, &link);
        }

      length = snprintf(result, sizeof(result),
                        "GENETMACLINKTEST %s speed=%u full=%u error=%d\n",
                        link_ret == 0 ? "PASS" : "FAIL",
                        link.speed_mbps, link.full_duplex, link_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET MAC link result", -EIO);
        }
#endif
    }
#ifdef CONFIG_RASPI4B_GENET_RGMII_SELFTEST
    {
      uint32_t original_port = 0;
      uint32_t original_oob = 0;
      int rgmii_ret = test_ret;

      if (rgmii_ret == 0)
        {
          rgmii_ret = raspi4b_genet_rgmii_selftest(&info, &original_port,
                                                  &original_oob);
        }

      length = snprintf(result, sizeof(result),
                        "GENETRGMIITEST %s mode=rgmii-rxid error=%d original=0x%08x/0x%08x\n",
                        rgmii_ret == 0 ? "PASS" : "FAIL", rgmii_ret,
                        original_port, original_oob);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET RGMII result", -EIO);
        }
    }
#endif
#ifdef CONFIG_RASPI4B_GENET_DMA_LOOPBACK_SELFTEST
    {
      struct raspi4b_genet_loopback_result_s loopback = { 0 };
      int loopback_ret = test_ret;

      if (loopback_ret == 0)
        {
          loopback_ret = raspi4b_genet_loopback_selftest(
            fdt_get(), fdt_get_size(), &info, &loopback);
        }

      length = snprintf(result, sizeof(result),
                        "GENETLOOPBACKTEST %s tx=%u rx=%u speed=%u full=%u error=%d\n",
                        loopback_ret == 0 ? "PASS" : "FAIL",
                        loopback.tx_length, loopback.rx_length,
                        loopback.speed_mbps, loopback.full_duplex,
                        loopback_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET loopback result", -EIO);
        }
    }
#endif
#ifdef CONFIG_RASPI4B_GENET_PHY_INIT_SELFTEST
    {
      struct raspi4b_genet_phy_init_result_s init = { 0 };
      int init_ret = test_ret;

      if (init_ret == 0)
        {
          init_ret = raspi4b_genet_phy_init_selftest(&info, &init);
        }

      length = snprintf(result, sizeof(result),
                        "GENETPHYINITTEST %s original=0x%04x/0x%04x/0x%04x speed=%u full=%u error=%d\n",
                        init_ret == 0 ? "PASS" : "FAIL",
                        init.original_control, init.original_advertise,
                        init.original_gig_control, init.speed_mbps,
                        init.full_duplex, init_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET PHY init result", -EIO);
        }
    }
#endif
#ifdef CONFIG_RASPI4B_GENET_PHY_RESTART_SELFTEST
    {
      int restart_ret = test_ret;

      if (restart_ret == 0)
        {
          restart_ret = raspi4b_genet_restart_selftest(&info);
        }

      length = snprintf(result, sizeof(result),
                        "GENETRESTARTTEST %s error=%d\n",
                        restart_ret == 0 ? "PASS" : "FAIL", restart_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET restart result", -EIO);
        }
    }
#endif
#endif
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

#  ifdef CONFIG_BUILD_FLAT
    test_ret = raspi4b_signal_selftest();
    length = snprintf(result, sizeof(result),
                      "SIGNALTEST %s error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL", test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format signal self-test result", -EIO);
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
