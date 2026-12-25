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
    defined(CONFIG_RASPI4B_SMP_SELFTEST) || \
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
#ifdef CONFIG_RASPI4B_PINCTRL_SELFTEST
#  include "raspi4b_pinctrl.h"
#endif
#ifdef CONFIG_RASPI4B_RNG200_SELFTEST
#  include "raspi4b_rng200.h"
#endif
#ifdef CONFIG_RASPI4B_FIRMWARE_SELFTEST
#  include "raspi4b_clock.h"
#  include "raspi4b_firmware.h"
#endif
#ifdef CONFIG_RASPI4B_DMA_SELFTEST
#  include "raspi4b_dma.h"
#endif
#ifdef CONFIG_RASPI4B_PM_SELFTEST
#  include "raspi4b_pm.h"
#endif
#ifdef CONFIG_RASPI4B_WATCHDOG_SELFTEST
#  include "sinxos/arch/arch.h"
#endif
#ifdef CONFIG_RASPI4B_SD_DMA_SELFTEST
#  include "raspi4b_sd.h"
#endif
#if defined(CONFIG_RASPI4B_SDIO_SELFTEST)
#  include "raspi4b_sdio.h"
#endif
#ifdef CONFIG_RASPI4B_WIFI_RUNTIME_SELFTEST
#  include "raspi4b_wifi.h"
#endif
#ifdef CONFIG_RASPI4B_USB_HID_RUNTIME
#  include "raspi4b_hid_inputdev_shell.h"
#endif
#ifdef CONFIG_RASPI4B_BT_CLI
#  include "raspi4b_bt_runtime_shell.h"
#endif
#ifdef CONFIG_RASPI4B_LED_CLI
#  include "raspi4b_led_shell.h"
#endif
#ifdef CONFIG_RASPI4B_GPIO_CLI
#  include "raspi4b_gpio_shell.h"
#endif
#ifdef CONFIG_RASPI4B_OTP_CLI
#  include "raspi4b_otp_shell.h"
#endif
#ifdef CONFIG_RASPI4B_THERMAL_CLI
#  include "raspi4b_thermal_shell.h"
#endif
#ifdef CONFIG_RASPI4B_PWM_CLI
#  include "raspi4b_pwm_shell.h"
#endif
#ifdef CONFIG_RASPI4B_I2C_CLI
#  include "raspi4b_i2c_shell.h"
#endif
#ifdef CONFIG_RASPI4B_SPI_CLI
#  include "raspi4b_spi_shell.h"
#endif
#ifdef CONFIG_RASPI4B_CAMERA_CAPTURE_CLI
#  include "raspi4b_camera_capture_shell.h"
#endif
#ifdef CONFIG_RASPI4B_I2S_CLI
#  include "raspi4b_i2s_shell.h"
#endif
#ifdef CONFIG_RASPI4B_UART_CLI
#  include "raspi4b_uart_shell.h"
#endif
#ifdef CONFIG_RASPI4B_SD_CLI
#  include "raspi4b_sd_shell.h"
#endif
#ifdef CONFIG_RASPI4B_WATCHDOG_CLI
#  include "raspi4b_watchdog_shell.h"
#endif
#ifdef CONFIG_RASPI4B_RNG200_CLI
#  include "raspi4b_rng200_shell.h"
#endif
#ifdef CONFIG_RASPI4B_FRAMEBUFFER_CLI
#  include "raspi4b_fb_shell.h"
#endif
#ifdef CONFIG_RASPI4B_EDID_CLI
#  include "raspi4b_edid_shell.h"
#endif
#ifdef CONFIG_RASPI4B_HDMI_CEC_CLI
#  include "raspi4b_hdmi_cec_shell.h"
#endif
#ifdef CONFIG_RASPI4B_HDMI_DISPLAY_CLI
#  include "raspi4b_hdmi_display_shell.h"
#endif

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
#ifdef CONFIG_RASPI4B_SMP_SELFTEST
#  include "raspi4b_smp_test.h"
#endif
#ifdef CONFIG_RASPI4B_PMU_SELFTEST
#  include "raspi4b_pmu_test.h"
#endif
#ifdef CONFIG_RASPI4B_V3D_SELFTEST
#  include "raspi4b_v3d.h"
#  include "sinxos/string.h"
#endif
#ifdef CONFIG_RASPI4B_V3D_RESET_SELFTEST
#  include "raspi4b_v3d_reset.h"
#endif
#ifdef CONFIG_RASPI4B_V3D_DEVICE_SELFTEST
#  include "raspi4b_v3d_device.h"
#endif
#ifdef CONFIG_RASPI4B_V3D_IRQ_SELFTEST
#  include "raspi4b_v3d_irq.h"
#endif
#ifdef CONFIG_RASPI4B_V3D_MMU_SELFTEST
#  include "raspi4b_v3d_mmu.h"
#endif
#ifdef CONFIG_RASPI4B_V3D_QUEUE_SELFTEST
#  include "raspi4b_v3d_queue.h"
#endif
#ifdef CONFIG_RASPI4B_RPIVID_SELFTEST
#  include "raspi4b_rpivid.h"
#endif
#ifdef CONFIG_RASPI4B_RPIVID_DEVICE_SELFTEST
#  include "raspi4b_rpivid_device.h"
#endif
#ifdef CONFIG_RASPI4B_RPIVID_IRQ_SELFTEST
#  include "raspi4b_rpivid_irq.h"
#endif
#ifdef CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST
#  include "raspi4b_rpivid_command.h"
#endif
#ifdef CONFIG_RASPI4B_RPIVID_DECODE_SELFTEST
#  include "raspi4b_rpivid_decode_test.h"
#endif
#ifdef CONFIG_RASPI4B_RPIVID_DEPENDENT_DECODE_SELFTEST
#  include "raspi4b_rpivid_dependent_decode_test.h"
#endif
#ifdef CONFIG_RASPI4B_RPIVID_TILE_DECODE_SELFTEST
#  include "raspi4b_rpivid_tile_decode_test.h"
#endif
#ifdef CONFIG_RASPI4B_RPIVID_P_DECODE_SELFTEST
#  include "raspi4b_rpivid_p_decode_test.h"
#endif
#ifdef CONFIG_RASPI4B_RPIVID_B_DECODE_SELFTEST
#  include "raspi4b_rpivid_b_decode_test.h"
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
#ifdef CONFIG_RASPI4B_XHCI_SELFTEST
#  include "raspi4b_xhci.h"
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
#ifdef CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST
int raspi4b_genet_physical_selftest(
  const void *fdt, unsigned int fdt_size,
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_physical_result_s *result);
#endif
#ifdef CONFIG_RASPI4B_THERMAL_SELFTEST
int raspi4b_thermal_selftest(int *millidegrees, uint32_t *raw);
#endif
#ifdef CONFIG_RASPI4B_DMA_SELFTEST
int raspi4b_dma_selftest(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_dma_test_result_s *result);
#endif
#ifdef CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST
int raspi4b_dma_irq_shared_selftest(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_dma_test_result_s *result);
#endif
#ifdef CONFIG_RASPI4B_PM_SELFTEST
int raspi4b_pm_selftest(struct raspi4b_pm_test_result_s *result);
#endif
#ifdef CONFIG_RASPI4B_SD_DMA_SELFTEST
int raspi4b_sd_dma_selftest(struct raspi4b_sd_dma_result_s *result);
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
#if defined(CONFIG_RASPI4B_USB_HID_RUNTIME) || defined(CONFIG_RASPI4B_BT_CLI) || \
    defined(CONFIG_RASPI4B_LED_CLI) || defined(CONFIG_RASPI4B_GPIO_CLI) || defined(CONFIG_RASPI4B_OTP_CLI) || \
    defined(CONFIG_RASPI4B_THERMAL_CLI) || defined(CONFIG_RASPI4B_PWM_CLI) || \
    defined(CONFIG_RASPI4B_I2C_CLI) || defined(CONFIG_RASPI4B_SPI_CLI) || defined(CONFIG_RASPI4B_CAMERA_CAPTURE_CLI) || defined(CONFIG_RASPI4B_I2S_CLI) || defined(CONFIG_RASPI4B_UART_CLI) || defined(CONFIG_RASPI4B_SD_CLI) || defined(CONFIG_RASPI4B_WATCHDOG_CLI) || defined(CONFIG_RASPI4B_RNG200_CLI) || defined(CONFIG_RASPI4B_FRAMEBUFFER_CLI) || \
    defined(CONFIG_RASPI4B_EDID_CLI) || defined(CONFIG_RASPI4B_HDMI_CEC_CLI) || \
    defined(CONFIG_RASPI4B_HDMI_DISPLAY_CLI)
  struct sinxos_shell_command_s extra_commands[19];
  unsigned int extra_count = 0;
#  ifdef CONFIG_RASPI4B_USB_HID_RUNTIME
  extra_commands[extra_count++] = g_raspi4b_hid_command;
#  endif
#  ifdef CONFIG_RASPI4B_BT_CLI
  extra_commands[extra_count++] = g_raspi4b_bt_command;
#  endif
#  ifdef CONFIG_RASPI4B_LED_CLI
  extra_commands[extra_count++] = g_raspi4b_led_command;
#  endif
#  ifdef CONFIG_RASPI4B_GPIO_CLI
  extra_commands[extra_count++] = g_raspi4b_gpio_command;
#  endif
#  ifdef CONFIG_RASPI4B_OTP_CLI
  extra_commands[extra_count++] = g_raspi4b_otp_command;
#  endif
#  ifdef CONFIG_RASPI4B_THERMAL_CLI
  extra_commands[extra_count++] = g_raspi4b_thermal_command;
#  endif
#  ifdef CONFIG_RASPI4B_PWM_CLI
  extra_commands[extra_count++] = g_raspi4b_pwm_command;
#  endif
#  ifdef CONFIG_RASPI4B_I2C_CLI
  extra_commands[extra_count++] = g_raspi4b_i2c_command;
#  endif
#  ifdef CONFIG_RASPI4B_SPI_CLI
  extra_commands[extra_count++] = g_raspi4b_spi_command;
#  endif
#  ifdef CONFIG_RASPI4B_CAMERA_CAPTURE_CLI
  extra_commands[extra_count++] = g_raspi4b_camera_command;
#  endif
#  ifdef CONFIG_RASPI4B_I2S_CLI
  extra_commands[extra_count++] = g_raspi4b_i2s_command;
#  endif
#  ifdef CONFIG_RASPI4B_UART_CLI
  extra_commands[extra_count++] = g_raspi4b_uart_command;
#  endif
#  ifdef CONFIG_RASPI4B_SD_CLI
  extra_commands[extra_count++] = g_raspi4b_sd_command;
#  endif
#  ifdef CONFIG_RASPI4B_WATCHDOG_CLI
  extra_commands[extra_count++] = g_raspi4b_watchdog_command;
#  endif
#  ifdef CONFIG_RASPI4B_RNG200_CLI
  extra_commands[extra_count++] = g_raspi4b_rng_command;
#  endif
#  ifdef CONFIG_RASPI4B_FRAMEBUFFER_CLI
  extra_commands[extra_count++] = g_raspi4b_fb_command;
#  endif
#  ifdef CONFIG_RASPI4B_EDID_CLI
  extra_commands[extra_count++] = g_raspi4b_edid_command;
#  endif
#  ifdef CONFIG_RASPI4B_HDMI_CEC_CLI
  extra_commands[extra_count++] = g_raspi4b_hdmi_cec_command;
#  endif
#  ifdef CONFIG_RASPI4B_HDMI_DISPLAY_CLI
  extra_commands[extra_count++] = g_raspi4b_hdmi_display_command;
#  endif
#endif
  const struct sinxos_shell_io_s io =
  {
    .arg       = &console,
    .read_char = raspi4b_shell_read_char,
    .write     = raspi4b_shell_write,
    .prompt    = "sinxos-rpi4b> ",
    .reboot    = raspi4b_shell_reboot,
#if defined(CONFIG_RASPI4B_USB_HID_RUNTIME) || defined(CONFIG_RASPI4B_BT_CLI) || \
    defined(CONFIG_RASPI4B_LED_CLI) || defined(CONFIG_RASPI4B_GPIO_CLI) || defined(CONFIG_RASPI4B_OTP_CLI) || \
    defined(CONFIG_RASPI4B_THERMAL_CLI) || defined(CONFIG_RASPI4B_PWM_CLI) || \
    defined(CONFIG_RASPI4B_I2C_CLI) || defined(CONFIG_RASPI4B_SPI_CLI) || defined(CONFIG_RASPI4B_CAMERA_CAPTURE_CLI) || defined(CONFIG_RASPI4B_I2S_CLI) || defined(CONFIG_RASPI4B_UART_CLI) || defined(CONFIG_RASPI4B_SD_CLI) || defined(CONFIG_RASPI4B_WATCHDOG_CLI) || defined(CONFIG_RASPI4B_RNG200_CLI) || defined(CONFIG_RASPI4B_FRAMEBUFFER_CLI) || \
    defined(CONFIG_RASPI4B_EDID_CLI) || defined(CONFIG_RASPI4B_HDMI_CEC_CLI) || \
    defined(CONFIG_RASPI4B_HDMI_DISPLAY_CLI)
    .commands = extra_commands,
    .command_count = extra_count,
#endif
  };
  static const char ready[] = "SinxOS Raspberry Pi 4B shell ready\n";
  int ret;
  int close_ret;
#if defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST)
  int usb_pcie_error = -ENODEV;
#endif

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

#ifdef CONFIG_RASPI4B_FIRMWARE_SELFTEST
  {
    char result[256];
    struct raspi4b_firmware_test_result_s firmware;
    int test_ret = raspi4b_firmware_selftest(&firmware);
    int length;

    if (test_ret == 0)
      {
        length = snprintf(result, sizeof(result),
                          "FWFIRMTEST PASS error=0 gpio_state=0x%02x gpio_out=0x%02x act=%d pwr=%d sd_io_uv=%u sd_vcc_uv=%u regs=%u\n",
                          (unsigned int)firmware.gpio_state_mask,
                          (unsigned int)firmware.gpio_config_mask,
                          firmware.act_led_on ? 1 : 0,
                          firmware.pwr_led_on ? 1 : 0,
                          (unsigned int)firmware.sd_io_uv,
                          (unsigned int)firmware.sd_vcc_uv,
                          (unsigned int)firmware.regulators_checked);
      }
    else
      {
        length = snprintf(result, sizeof(result),
                          "FWFIRMTEST FAIL error=%d\n", test_ret);
      }

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format firmware self-test result", -EIO);
      }
  }
  {
    char result[256];
    struct raspi4b_clock_test_result_s clock_result;
    int test_ret = raspi4b_clock_selftest(&clock_result);
    int length;

    if (test_ret == 0)
      {
        length = snprintf(result, sizeof(result),
                          "CLOCKTEST PASS error=0 osc_hz=%u cprman_uart_hz=%u fw_uart_hz=%u uart_src=%u cprman_emmc2_hz=%u fw_emmc2_hz=%u emmc2_src=%u uart_en=%d fw_uart_en=%d\n",
                          (unsigned int)clock_result.oscillator_hz,
                          (unsigned int)clock_result.cprman_uart_hz,
                          (unsigned int)clock_result.firmware_uart_hz,
                          clock_result.uart_source,
                          (unsigned int)clock_result.cprman_emmc2_hz,
                          (unsigned int)clock_result.firmware_emmc2_hz,
                          clock_result.emmc2_source,
                          clock_result.uart_enabled ? 1 : 0,
                          clock_result.firmware_uart_enabled ? 1 : 0);
      }
    else
      {
        length = snprintf(result, sizeof(result),
                          "CLOCKTEST FAIL error=%d\n", test_ret);
      }

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format clock self-test result", -EIO);
      }
  }
  {
    char result[192];
    struct raspi4b_bsc_clock_observation_s core;
    int test_ret = raspi4b_clock_bsc_observe(&core);
    int length;
    if (test_ret == 0)
      {
        length = snprintf(result, sizeof(result),
                          "CORECLOCKINFO error=0 min_hz=%u max_hz=%u "
                          "configured_hz=%u before_hz=%u after_hz=%u lease=none\n",
                          core.limits.minimum_hz, core.limits.maximum_hz,
                          core.limits.configured_hz, core.observed_before_hz,
                          core.observed_after_hz);
      }
    else
      {
        length = snprintf(result, sizeof(result),
                          "CORECLOCKINFO error=%d lease=none\n", test_ret);
      }
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format core clock observation", -EIO);
      }
  }
#endif


#ifdef CONFIG_RASPI4B_DMA_SELFTEST
  {
    char result[512];
    struct raspi4b_dma_test_result_s dma;
    int test_ret;
#ifdef CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST
    test_ret = raspi4b_dma_irq_shared_selftest(fdt_get(), fdt_get_size(),
                                                &dma);
#elif defined(CONFIG_RASPI4B_DMA_IRQ_SELFTEST)
    test_ret = raspi4b_dma_irq_selftest(fdt_get(), fdt_get_size(), &dma);
#else
    test_ret = raspi4b_dma_selftest(fdt_get(), fdt_get_size(), &dma);
#endif
    int length;

    if (test_ret == 0)
      {
#ifdef CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST
        length = snprintf(result, sizeof(result),
                          "DMASHAREDIRQTEST PASS error=0 irq=%u irq_count=%u irq_waits=%u en=0x%08x en_after=0x%08x restored=%u detached=%u\n",
                          dma.irq, dma.irq_count, dma.irq_waits,
                          (unsigned int)dma.controller_enable,
                          (unsigned int)dma.controller_enable_after,
                          dma.controller_enable_restored ? 1u : 0u,
                          dma.irq_detached ? 1u : 0u);
#elif defined(CONFIG_RASPI4B_DMA_IRQ_SELFTEST)
        length = snprintf(result, sizeof(result),
                          "DMAIRQTEST PASS error=0 channel=%u lite=%d irq=%u irq_count=%u irq_waits=%u bytes=%u copies=%u en=0x%08x en_after=0x%08x restored=%u ints=0x%08x detached=%u\n",
                          dma.channel, dma.lite ? 1 : 0, dma.irq,
                          dma.irq_count, dma.irq_waits, dma.bytes, dma.copies,
                          (unsigned int)dma.controller_enable,
                          (unsigned int)dma.controller_enable_after,
                          dma.controller_enable_restored ? 1u : 0u,
                          (unsigned int)dma.controller_int_after,
                          dma.irq_detached ? 1u : 0u);
#else
        length = snprintf(result, sizeof(result),
                          "DMATEST PASS error=0 channel=%u lite=%d bytes=%u copies=%u src_dma=0x%08x dst_dma=0x%08x sg_blocks=%u sg_bytes=%u sg_next=0x%08x\n",
                          dma.channel, dma.lite ? 1 : 0,
                          (unsigned int)dma.bytes, dma.copies,
                          (unsigned int)dma.source_dma,
                          (unsigned int)dma.destination_dma,
                          dma.chain_blocks, dma.chain_bytes,
                          (unsigned int)dma.chain_next);
#endif
      }
    else
      {
#ifdef CONFIG_RASPI4B_DMA_SHARED_IRQ_SELFTEST
        length = snprintf(result, sizeof(result),
                          "DMASHAREDIRQTEST FAIL error=%d stage=%u irq=%u irq_count=%u irq_waits=%u detached=%u restored=%u en=0x%08x en_after=0x%08x\n",
                          test_ret, dma.stage, dma.irq, dma.irq_count,
                          dma.irq_waits, dma.irq_detached ? 1u : 0u,
                          dma.controller_enable_restored ? 1u : 0u,
                          (unsigned int)dma.controller_enable,
                          (unsigned int)dma.controller_enable_after);
#elif defined(CONFIG_RASPI4B_DMA_IRQ_SELFTEST)
        length = snprintf(result, sizeof(result),
                          "DMAIRQTEST FAIL error=%d stage=%u channel=%u irq=%u irq_count=%u irq_waits=%u detached=%u restored=%u cs=0x%08x addr=0x%08x en=0x%08x en_after=0x%08x ints=0x%08x\n",
                          test_ret, dma.stage, dma.channel, dma.irq,
                          dma.irq_count, dma.irq_waits,
                          dma.irq_detached ? 1u : 0u,
                          dma.controller_enable_restored ? 1u : 0u,
                          dma.last_cs, dma.last_addr,
                          (unsigned int)dma.controller_enable,
                          (unsigned int)dma.controller_enable_after,
                          (unsigned int)dma.controller_int_after);
#else
        length = snprintf(result, sizeof(result),
                          "DMATEST FAIL error=%d stage=%u channel=%u cs=0x%08x addr=0x%08x debug=0x%08x src=0x%08x dst=0x%08x cb=0x%08x/%08x/%08x/%08x/%08x idx=%u got=%u want=%u en=0x%08x ints=0x%08x\n",
                          test_ret, dma.stage, dma.channel,
                          (unsigned int)dma.last_cs,
                          (unsigned int)dma.last_addr,
                          (unsigned int)dma.last_debug,
                          (unsigned int)dma.source_dma,
                          (unsigned int)dma.destination_dma,
                          (unsigned int)dma.control_dma,
                          (unsigned int)dma.cb_info,
                          (unsigned int)dma.cb_source,
                          (unsigned int)dma.cb_destination,
                          (unsigned int)dma.cb_length,
                          dma.mismatch_index,
                          dma.mismatch_actual,
                          dma.mismatch_expected,
                          (unsigned int)dma.controller_enable,
                          (unsigned int)dma.controller_int_status);
#endif
      }

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format DMA self-test result", -EIO);
      }
  }
#endif


#ifdef CONFIG_RASPI4B_PM_SELFTEST
  {
    char result[256];
    struct raspi4b_pm_test_result_s pm;
    int test_ret = raspi4b_pm_selftest(&pm);
    int length;

    if (test_ret == 0)
      {
        length = snprintf(result, sizeof(result),
                          "PMTEST PASS error=0 wdt=%d timeleft=%u timeout_rb=%u domains=%u on=%u exists=0x%06x onmask=0x%06x clocks=%u regs=%u\n",
                          pm.watchdog_running ? 1 : 0,
                          (unsigned int)pm.timeleft_ms,
                          (unsigned int)pm.timeout_readback_ms,
                          pm.power_domains, pm.power_on,
                          (unsigned int)pm.power_exists_mask,
                          (unsigned int)pm.power_on_mask,
                          pm.clock_count, pm.reg_count);
      }
    else
      {
        length = snprintf(result, sizeof(result),
                          "PMTEST FAIL error=%d\n", test_ret);
      }

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format PM self-test result", -EIO);
      }
  }
#endif


#ifdef CONFIG_RASPI4B_WATCHDOG_SELFTEST
  {
    char result[192];
    struct raspi4b_watchdog_test_result_s watchdog;
    int test_ret = raspi4b_watchdog_selftest(&watchdog);
    int length = snprintf(result, sizeof(result),
                          "WATCHDOGTEST %s error=%d timeout_ms=%u before=%u after=%u restart=%u\n",
                          test_ret == 0 ? "PASS" : "FAIL", test_ret,
                          (unsigned int)watchdog.timeout_ms,
                          (unsigned int)watchdog.before_feed_ms,
                          (unsigned int)watchdog.after_feed_ms,
                          (unsigned int)watchdog.restart_ms);

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

#ifdef CONFIG_RASPI4B_WATCHDOG_RESET_SELFTEST
    if (test_ret == 0)
      {
        test_ret = raspi4b_watchdog_reset_test(true);
        if (test_ret == 0)
          {
            static const char armed[] =
              "WATCHDOGRESET ARMED timeout_ms=3000\n";

            raspi4b_shell_write(&console, armed, sizeof(armed) - 1u);
            up_mdelay(6000);
            test_ret = raspi4b_watchdog_reset_test(false);
            if (test_ret == 0)
              {
                test_ret = -ETIMEDOUT;
              }
          }
      }

    length = snprintf(result, sizeof(result),
                      "WATCHDOGRESET FAIL error=%d\n", test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
#endif
  }
#endif

#ifdef CONFIG_RASPI4B_SD_DMA_SELFTEST
  {
    char result[160];
    struct raspi4b_sd_dma_result_s sd;
    int test_ret = raspi4b_sd_dma_selftest(&sd);
    int length;

    if (test_ret == 0)
      {
        length = snprintf(result, sizeof(result),
                          "SDDMATEST PASS error=0 sector=%u bytes=%u first_word=0x%08x irq=%u attached=%d\n",
                          (unsigned int)sd.sector, (unsigned int)sd.bytes,
                          (unsigned int)sd.first_word, sd.used_irq,
                          sd.irq_attached ? 1 : 0);
      }
    else
      {
        length = snprintf(result, sizeof(result),
                          "SDDMATEST FAIL error=%d stage=%s dma_ret=%d irq=%u attached=%d compare=%d status=0x%08x adma=0x%08x addr=0x%08x present=0x%08x\n",
                          test_ret, raspi4b_sd_stage(), sd.dma_ret,
                          sd.used_irq, sd.irq_attached ? 1 : 0,
                          sd.compare, (unsigned int)sd.last_status,
                          (unsigned int)sd.adma_error,
                          (unsigned int)sd.adma_address,
                          (unsigned int)sd.present_state);
      }

    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format SD DMA self-test result", -EIO);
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

#ifdef CONFIG_RASPI4B_UART_IRQ_SELFTEST
  ret = raspi4b_uart_irq_selftest(&console.file);
  if (ret < 0)
    {
      raspi4b_console_error("UART IRQ payload diagnostic", ret);
      (void)file_close(&console.file);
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
    !defined(CONFIG_RASPI4B_SD_WRITE_SELFTEST) && \
    !defined(CONFIG_RASPI4B_SD_DMA_SELFTEST)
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
#ifdef CONFIG_RASPI4B_WIFI_RUNTIME_SELFTEST
  {
    struct raspi4b_wifi_runtime_result_s info = { 0 };
    char result[320];
    int test_ret = raspi4b_wifi_runtime_selftest(&info);
    int length = snprintf(result, sizeof(result),
      "WIFIRUNTIMETEST %s error=%d stage=%u rounds=%u uploaded=%u verified=%u irq=%u waits=%u closed=%u cleanup=%d conflicts=%u sd_reads=%u init=%u status=%08x response=%08x\n",
      test_ret == 0 ? "PASS" : "FAIL", test_ret, info.stage, info.rounds,
      info.uploaded, info.verified, info.irq_count, info.irq_waits,
      info.closed ? 1u : 0u, info.cleanup_error, info.conflicts, info.sd_reads,
      info.init_stage, info.host_status, info.host_response);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    if (test_ret < 0 && !info.closed)
      {
        (void)file_close(&console.file);
        return test_ret;
      }
  }
#elif defined(CONFIG_RASPI4B_SDIO_SELFTEST)
  {
    char result[512];
    struct raspi4b_sdio_test_result_s info = { 0 };
#ifdef CONFIG_RASPI4B_WIFI_SCAN_SELFTEST
    const char *name = "WIFISCANTEST";
    int test_ret = raspi4b_sdio_irq_selftest(&info);
#elif defined(CONFIG_RASPI4B_WIFI_CAPS_SELFTEST)
    const char *name = "WIFICAPSTEST";
    int test_ret = raspi4b_sdio_irq_selftest(&info);
#elif defined(CONFIG_RASPI4B_WIFI_CLM_SELFTEST)
    const char *name = "WIFICLMTEST";
    int test_ret = raspi4b_sdio_irq_selftest(&info);
#elif defined(CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST)
    const char *name = "WIFICTRLTEST";
    int test_ret = raspi4b_sdio_irq_selftest(&info);
#elif defined(CONFIG_RASPI4B_WIFI_FIRMWARE_SELFTEST)
    const char *name = "WIFIFWTEST";
    int test_ret = raspi4b_sdio_irq_selftest(&info);
#elif defined(CONFIG_RASPI4B_WIFI_BUS_SELFTEST)
    const char *name = "WIFIBUSTEST";
    int test_ret = raspi4b_sdio_irq_selftest(&info);
#elif defined(CONFIG_RASPI4B_SDIO_IRQ_SELFTEST)
    const char *name = "SDIOIRQTEST";
    int test_ret = raspi4b_sdio_irq_selftest(&info);
#elif defined(CONFIG_RASPI4B_SDIO_DATA_SELFTEST)
    const char *name = "SDIODATATEST";
    int test_ret = raspi4b_sdio_data_selftest(&info);
#elif defined(CONFIG_RASPI4B_SDIO_CMD53_SELFTEST)
    const char *name = "SDIOCMD53TEST";
    int test_ret = raspi4b_sdio_cmd53_selftest(&info);
#else
    const char *name = "SDIOTEST";
    int test_ret = raspi4b_sdio_selftest(&info);
#endif
    int length = snprintf(result, sizeof(result),
                          "%s %s error=%d stage=%u st=0x%08x rsp=0x%08x clk=%u/0x%08x:0x%08x->%u ver=0x%08x caps=0x%08x wl=%u/%u/%u ocr=0x%08x funcs=%u rca=%04x cccr=%02x%02x%02x%02x%02x%02x%02x%02x cis=%06x/%02x%02x%02x%02x%02x%02x%02x%02x fbr=%02x%02x%02x%02x cmd53=%u/%u/%02x stage=%u dstage=%u hs=0x%08x hr=0x%08x chipclk=%02x/%02x val=%08x/%02x f1before=%u\n",
                          name, test_ret == 0 ? "PASS" : "FAIL", test_ret,
                          info.stage, info.last_status, info.last_response,
                          info.clock_was_enabled ? 1u : 0u,
                          info.clock_ctl_before, info.clock_div_before,
                          info.clock_rate_after, info.version,
                          info.capabilities,
                          info.wl_before ? 1u : 0u,
                          info.wl_during ? 1u : 0u,
                          info.wl_restored ? 1u : 0u,
                          info.ocr, info.function_count, info.rca >> 16,
                          info.cccr[0], info.cccr[1], info.cccr[2],
                          info.cccr[3], info.cccr[4], info.cccr[5],
                          info.cccr[6], info.cccr[7], info.cis_pointer,
                          info.cis[0], info.cis[1], info.cis[2], info.cis[3],
                          info.cis[4], info.cis[5], info.cis[6], info.cis[7],
                          info.fbr[0], info.fbr[1], info.fbr[2], info.fbr[3],
                          info.cmd53_attempted ? 1u : 0u,
                          info.cmd53_verified ? 1u : 0u,
                          info.cmd53_flags, info.cmd53_stage,
                          info.cmd53_data_stage, info.cmd53_host_status,
                          info.cmd53_host_response,
                          info.chipclock_before, info.chipclock_after,
                          info.cmd53_value, info.cmd53_fixed_value,
                          info.function1_was_enabled ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format SDIO test result", -EIO);
      }
#ifdef CONFIG_RASPI4B_SDIO_DATA_SELFTEST
    length = snprintf(result, sizeof(result),
                      "SDIODATATEST DATA block=%u rejected=%u recovery=%u wide=%u restored=%u\n",
                      info.cmd53_block_verified ? 1u : 0u,
                      info.cmd53_write_rejected ? 1u : 0u,
                      info.cmd53_recovery_verified ? 1u : 0u,
                      info.cmd53_wide_verified ? 1u : 0u,
                      info.bus_width_restored ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format SDIO data test result", -EIO);
      }
#endif
#ifdef CONFIG_RASPI4B_SDIO_IRQ_SELFTEST
    length = snprintf(result, sizeof(result),
                      "SDIOIRQTEST IRQ count=%u waits=%u reads=%u detached=%u sd_reads=%u sd_after=%u\n",
                      info.irq_count, info.irq_waits, info.irq_reads,
                      info.irq_detached ? 1u : 0u, info.shared_sd_reads,
                      info.shared_sd_after ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

#ifdef CONFIG_RASPI4B_WIFI_BUS_SELFTEST
    length = snprintf(result, sizeof(result),
                      "WIFIBUSTEST RAM chip=%08x base=%08x size=%u ioctl=%08x reset=%08x stage=%u written=%u checks=%u restored=%u held_reset=%u core_restored=%u power=%u\n",
                      info.wifi_chip_id, info.wifi_ram_base, info.wifi_ram_size,
                      info.wifi_ioctl_before, info.wifi_reset_before,
                      info.wifi_stage, info.wifi_bytes_written, info.wifi_checks,
                      info.wifi_ram_restored ? 1u : 0u,
                      info.wifi_core_reset ? 1u : 0u,
                      info.wifi_core_restored ? 1u : 0u,
                      info.wifi_power_restored ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    length = snprintf(result, sizeof(result),
                      "WIFIBUSTEST DETAIL error=%d flags=%02x st=%08x rsp=%08x\n",
                      info.wifi_error, info.wifi_flags, info.wifi_status,
                      info.wifi_response);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
#endif

#ifdef CONFIG_RASPI4B_WIFI_FIRMWARE_SELFTEST
    length = snprintf(result, sizeof(result),
                      "WIFIFWTEST FW stage=%u size=%u nvram=%u uploaded=%u verified=%u addr=%08x token=%08x loaded=%u running=%u ht=%02x ready=%02x mailbox=%08x protocol=%u stopped=%u\n",
                      info.wifi_fw_stage, info.wifi_fw_size,
                      info.wifi_nvram_size, info.wifi_fw_uploaded,
                      info.wifi_fw_verified, info.wifi_nvram_address,
                      info.wifi_nvram_token, info.wifi_fw_loaded ? 1u : 0u,
                      info.wifi_fw_running ? 1u : 0u, info.wifi_ht_clock,
                      info.wifi_f2_ready, info.wifi_mailbox,
                      info.wifi_protocol_ready ? 1u : 0u,
                      info.wifi_fw_stopped ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
#endif

#ifdef CONFIG_RASPI4B_WIFI_CONTROL_SELFTEST
    length = snprintf(result, sizeof(result),
                      "WIFICTRLTEST CDC stage=%u tx=%u rx=%u events=%u stale=%u status=%08x ver=%u mac=%u addr=%02x:%02x:%02x:%02x:%02x:%02x len=%u raw=%08x payload=%u cmd=%u flags=%08x\n",
                      info.wifi_control_stage, info.wifi_control_tx,
                      info.wifi_control_rx, info.wifi_control_events,
                      info.wifi_control_stale, info.wifi_control_status,
                      info.wifi_version_valid ? 1u : 0u,
                      info.wifi_mac_valid ? 1u : 0u,
                      info.wifi_mac[0], info.wifi_mac[1], info.wifi_mac[2],
                      info.wifi_mac[3], info.wifi_mac[4], info.wifi_mac[5],
                      info.wifi_mac_reply_length, info.wifi_control_reply_size,
                      info.wifi_control_reply_payload,
                      info.wifi_control_reply_command,
                      info.wifi_control_reply_flags);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    if (info.wifi_version_valid)
      {
        length = snprintf(result, sizeof(result), "WIFICTRLTEST VERSION %s\n",
                          info.wifi_version);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }
      }
#endif

#ifdef CONFIG_RASPI4B_WIFI_CONTROL_IRQ_SELFTEST
    length = snprintf(result, sizeof(result),
                      "WIFICTRLIRQTEST stage=%u start_error=%d card_irq=%u polls=%u pending=%u acks=%u reads=%u clears=%u cccr=%02x status=%08x mask=%08x stopped=%u detached=%u\n",
                      info.wifi_control_irq_stage,
                      info.wifi_control_irq_start_error,
                      info.wifi_control_card_irq,
                      info.wifi_control_irq_polls,
                      info.wifi_control_irq_pending,
                      info.wifi_control_irq_acks,
                      info.wifi_control_reads,
                      info.wifi_control_clears,
                      info.wifi_control_cccr_pending,
                      info.wifi_control_status_bits,
                      info.wifi_control_mask_bits,
                      info.wifi_control_irq_stopped ? 1u : 0u,
                      info.wifi_control_irq_detached ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
#endif

#ifdef CONFIG_RASPI4B_WIFI_CLM_SELFTEST
    length = snprintf(result, sizeof(result),
                      "WIFICLMTEST CLM stage=%u size=%u acknowledged=%u chunks=%u status=%08x complete=%u version=%u\n",
                      info.wifi_clm_stage, info.wifi_clm_size,
                      info.wifi_clm_acknowledged, info.wifi_clm_chunks,
                      info.wifi_clm_status, info.wifi_clm_complete ? 1u : 0u,
                      info.wifi_clm_version_valid ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    if (info.wifi_clm_version_valid)
      {
        length = snprintf(result, sizeof(result), "WIFICLMTEST VERSION %s\n",
                          info.wifi_clm_version);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }
      }
#endif

#ifdef CONFIG_RASPI4B_WIFI_CAPS_SELFTEST
    length = snprintf(result, sizeof(result),
                      "WIFICAPSTEST CAPS stage=%u ioctl=%u channels=%u 2g=%u 5g=%u bands=%u country=%s/%u mask_verified=%u mask_restored=%u events=%u last=%u\n",
                      info.wifi_caps_stage, info.wifi_ioctl_version,
                      info.wifi_channel_count, info.wifi_channels_2g,
                      info.wifi_channels_5g, info.wifi_band_mask,
                      info.wifi_country, info.wifi_country_revision,
                      info.wifi_event_mask_verified ? 1u : 0u,
                      info.wifi_event_mask_restored ? 1u : 0u,
                      info.wifi_events_delivered, info.wifi_last_event);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
#endif

#ifdef CONFIG_RASPI4B_WIFI_SCAN_SELFTEST
    length = snprintf(result, sizeof(result),
                      "WIFISCANTEST SCAN stage=%u count=%u 2g=%u 5g=%u polls=%u event=%u late=%u status=%u reason=%u up=%u down=%u mask_restored=%u complete=%u\n",
                      info.wifi_scan_stage, info.wifi_scan_count,
                      info.wifi_scan_2g, info.wifi_scan_5g,
                      info.wifi_scan_polls, info.wifi_scan_event ? 1u : 0u,
                      info.wifi_scan_event_late ? 1u : 0u,
                      info.wifi_scan_status, info.wifi_scan_reason,
                      info.wifi_scan_up ? 1u : 0u,
                      info.wifi_scan_down ? 1u : 0u,
                      info.wifi_scan_mask_restored ? 1u : 0u,
                      info.wifi_scan_complete ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
#endif
    if (test_ret < 0)
      {
        /* Retain the reset guard after a failed IRQ diagnostic. */

        (void)file_close(&console.file);
        return test_ret;
      }
#endif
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
#if defined(CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST) && \
    !defined(CONFIG_RASPI4B_USB_HID_RUNTIME)
  {
    char result[384];
    struct raspi4b_pcie_bringup_result_s info = { 0 };
    int test_ret;
    int length;

    length = snprintf(result, sizeof(result), "PCIEBRINGUP BEGIN\n");
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    test_ret = raspi4b_pcie_bringup_selftest(&info);
#if defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST)
    usb_pcie_error = test_ret;
#endif
    length = snprintf(result, sizeof(result),
                      "PCIEBRINGUP %s error=%d stage=%u link=%u rev=0x%08x status=0x%08x misc=0x%08x sw=0x%08x hd=0x%08x\n",
                      test_ret == 0 ? "PASS" : "FAIL", test_ret,
                      info.stage, info.link_up ? 1u : 0u,
                      info.revision, info.status, info.misc_ctrl,
                      info.sw_init, info.hard_debug);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    length = snprintf(result, sizeof(result),
                      "PCIEBRINGUP TOPO reset=%u/%d rc=0x%08x/0x%08x dev=0x%08x/0x%08x bar=0x%08x->0x%08x mask=0x%08x size=0x%08x cmd=0x%04x\n",
                      info.firmware_reset_done ? 1u : 0u, info.reset_error,
                      info.rc_id, info.rc_class, info.dev_id, info.dev_class,
                      info.dev_bar0_before, info.dev_bar0_assigned,
                      info.dev_bar0_mask, info.dev_bar0_size,
                      info.dev_command);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    length = snprintf(result, sizeof(result),
                      "PCIEBRINGUP CAP error=%u count=%u msi=%u msix=%u pcie=%u line=%u pin=%u\n",
                      info.capability_error, info.capability_count,
                      info.capability_msi, info.capability_msix,
                      info.capability_pcie, info.capability_interrupt_line,
                      info.capability_interrupt_pin);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    length = snprintf(result, sizeof(result),
                      "PCIEBRINGUP INTX error=%u ready=%u\n",
                      info.intx_error, info.intx_ready);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    length = snprintf(result, sizeof(result),
                      "PCIEBRINGUP MSI error=%u recv=%u target=0x%08x/%08x data=0x%08x status=0x%08x\n",
                      info.msi_error, info.msi_receiver_enabled,
                      info.msi_target_hi, info.msi_target_lo,
                      info.msi_data, info.msi_status);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

#ifdef CONFIG_RASPI4B_PCIE_MSI_BOARD
    length = snprintf(result, sizeof(result),
                      "PCIEBRINGUP MSIBOARD error=%d ready=%u irq=%u vector=%u\n",
                      info.msi_board_error, info.msi_board_ready,
                      info.msi_board_irq, info.msi_board_vector);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
#endif

    length = snprintf(result, sizeof(result),
                      "PCIEBRINGUP WIN lo=0x%08x hi=0x%08x bl=0x%08x bh=0x%08x lh=0x%08x pte=0x%llx bus=0x%08x mem=0x%08x\n",
                      info.outbound_lo, info.outbound_hi,
                      info.outbound_base_limit, info.outbound_base_hi,
                      info.outbound_limit_hi,
                      (unsigned long long)info.window_pte,
                      info.bridge_bus, info.bridge_mem);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    if (test_ret == 0)
      {
        length = snprintf(result, sizeof(result), "PCIEXHCI BEGIN\n");
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }

        memset(&info, 0, sizeof(info));
        test_ret = raspi4b_pcie_xhci_selftest(&info);
#if defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST)
        usb_pcie_error = test_ret;
#endif
        length = snprintf(result, sizeof(result),
                          "PCIEXHCI %s error=%d caplen=0x%02x ver=0x%04x ports=%u hcc1=0x%08x db=0x%08x rt=0x%08x hcc2=0x%08x cmd=0x%08x sts=0x%08x\n",
                          test_ret == 0 ? "PASS" : "FAIL", test_ret,
                          info.xhci_cap0 & 0xffu,
                          (info.xhci_cap0 >> 16) & 0xffffu,
                          (info.xhci_hcsparams1 >> 24) & 0xffu,
                          info.xhci_hccparams1, info.xhci_dboff,
                          info.xhci_rtsoff, info.xhci_hccparams2,
                          info.xhci_usbcmd, info.xhci_usbsts);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }
      }
  }
#endif
#if defined(CONFIG_RASPI4B_XHCI_SELFTEST) && \
    !defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) && \
    !defined(CONFIG_RASPI4B_USB_HID_SELFTEST) && \
    !defined(CONFIG_RASPI4B_USB_HID_RUNTIME)
  {
    char result[768];
    struct raspi4b_xhci_result_s info = { 0 };
    int test_ret;
    int length;

    length = snprintf(result, sizeof(result), "XHCITEST BEGIN\n");
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    test_ret = raspi4b_xhci_selftest(&info);
    length = snprintf(result, sizeof(result),
                      "XHCITEST OWNER error=%d\n", info.owner_error);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    length = snprintf(result, sizeof(result),
                      "XHCITEST %s error=%d stage=%u caplen=0x%02x ver=0x%04x slots=%u intr=%u ports=%u sp=%u cmd=0x%08x sts=0x%08x slot=%u conn=0x%02x p1=0x%08x p2=0x%08x p3=0x%08x p4=0x%08x p5=0x%08x\n",
                      test_ret == 0 ? "PASS" : "FAIL", test_ret,
                      info.stage, info.caplength, info.version,
                      info.max_slots, info.max_interrupters,
                      info.max_ports, info.scratchpads, info.usbcmd,
                      info.usbsts, info.slot_id, info.connected_mask,
                      info.portsc[0], info.portsc[1], info.portsc[2],
                      info.portsc[3], info.portsc[4]);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    for (unsigned int port = 0; port < 5u; port++)
      {
        const struct raspi4b_xhci_identity_s *root = &info.root_identity[port];
        if (root->slot == 0)
          {
            continue;
          }
        length = snprintf(result, sizeof(result),
                          "XHCITEST ROOT port=%u slot=%u speed=%u ep0=%u vid=0x%04x pid=0x%04x\n",
                          port + 1u, root->slot, root->speed, root->max_packet,
                          root->vendor, root->product);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }
      }
    length = snprintf(result, sizeof(result),
                      "XHCITEST SLOTS identified=%u closed=%u\n",
                      info.root_devices + info.child_devices, info.slots_closed);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

#ifdef CONFIG_RASPI4B_XHCI_HUB_SELFTEST
    for (unsigned int port = 0; port < 4u; port++)
      {
        const struct raspi4b_xhci_identity_s *child = &info.child_identity[port];
        if (child->slot == 0) { continue; }
        length = snprintf(result, sizeof(result),
                          "XHCITEST CHILD hub=%u port=%u slot=%u route=0x%05x speed=%u ep0=%u tt=%u/%u vid=0x%04x pid=0x%04x\n",
                          child->parent_slot, child->parent_port, child->slot,
                          child->route, child->speed, child->max_packet,
                          child->tt_slot, child->tt_port,
                          child->vendor, child->product);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }
      }
    length = snprintf(result, sizeof(result),
                      "XHCITEST CHILDREN count=%u power_before=0x%x power_added=0x%x reset=0x%x disabled=0x%x cleanup=%u cleanup_error=%d\n",
                      info.child_devices, info.hub_power_before,
                      info.hub_power_added, info.hub_reset_attempted,
                      info.hub_ports_disabled, info.hub_cleanup_ok,
                      info.hub_cleanup_error);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
#endif

    length = snprintf(result, sizeof(result),
                      "XHCITEST DEV port=%u speed=%u ep0=%u desc=%u/%u usb=0x%04x vid=0x%04x pid=0x%04x maxp0=%u class=%u/%u/%u configs=%u\n",
                      info.connected_port, info.connected_speed,
                      info.ep0_max_packet, info.device_descriptor_length,
                      info.device_descriptor_type, info.usb_version,
                      info.vendor_id, info.product_id,
                      info.max_packet_size0, info.device_class,
                      info.device_subclass, info.device_protocol,
                      info.num_configurations);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    length = snprintf(result, sizeof(result),
                      "XHCITEST CFG total=%u value=%u ifaces=%u attr=0x%02x power=%u first_iface=%u/%u/%u\n",
                      info.config_total_length, info.config_value,
                      info.config_num_interfaces, info.config_attributes,
                      info.config_max_power, info.interface_class,
                      info.interface_subclass, info.interface_protocol);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    length = snprintf(result, sizeof(result),
                      "XHCITEST HUB ports=%u characteristics=0x%04x status=0x%04x change=0x%04x connected=0x%08x reads=%u noop=%u stopped=%u\n",
                      info.hub_ports, info.hub_characteristics,
                      info.hub_status, info.hub_change, info.hub_connected,
                      info.hub_status_reads, info.noop_commands, info.stopped);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }

    if (test_ret != 0)
      {
        length = snprintf(result, sizeof(result),
                          "XHCITEST DBG hc=0x%08x/0x%08x crcr=0x%08x/0x%08x erdp=0x%08x dcbaap=0x%08x cmd=%08x/%08x evt=%08x/%08x dcbaa=%08x/%08x in=%08x/%08x slot=%08x/%08x ep=%08x deq=%08x/%08x\n",
                          info.debug_usbcmd, info.debug_usbsts,
                          info.debug_crcr_lo, info.debug_crcr_hi,
                          info.debug_erdp_lo, info.debug_dcbaap_lo,
                          info.debug_cmd_control, info.debug_cmd_status,
                          info.debug_event_control, info.debug_event_status,
                          info.debug_dcbaa_slot_lo, info.debug_dcbaa_slot_hi,
                          info.debug_input0, info.debug_input1,
                          info.debug_slot0, info.debug_slot1,
                          info.debug_ep0_info2, info.debug_ep0_deq_lo,
                          info.debug_ep0_deq_hi);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }

        length = snprintf(result, sizeof(result),
                          "XHCITEST DBG2 ev=%u/%u next=%08x/%08x cmdparam=%08x/%08x inbus=%08x/%08x evbus=%08x/%08x cmdbus=%08x/%08x\n",
                          info.debug_event_index, info.debug_event_cycle,
                          info.debug_event_next_control,
                          info.debug_event_next_status,
                          info.debug_cmd_param_lo, info.debug_cmd_param_hi,
                          info.debug_input_bus_lo, info.debug_input_bus_hi,
                          info.debug_event_bus_lo, info.debug_event_bus_hi,
                          info.debug_command_bus_lo, info.debug_command_bus_hi);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }

        length = snprintf(result, sizeof(result),
                          "XHCITEST DBG3 probe_ret=%d probe_slot=%u last=%u/%u/%u comp=%u sts=%08x ctl=%08x\n",
                          info.debug_probe_ret, info.debug_probe_slot,
                          info.debug_last_event_type,
                          info.debug_last_event_slot,
                          info.debug_last_event_ep,
                          info.debug_last_event_comp,
                          info.debug_last_event_status,
                          info.debug_last_event_control);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }
      }
  }
#endif
#ifdef CONFIG_RASPI4B_USB_STORAGE_SELFTEST
  {
    char result[512];
    struct raspi4b_xhci_storage_result_s info = { 0 };
    const struct raspi4b_usb_storage_selector_s selector =
    {
      .root_port = CONFIG_RASPI4B_USB_STORAGE_ROOT_PORT,
      .hub_port = CONFIG_RASPI4B_USB_STORAGE_HUB_PORT,
      .vendor = CONFIG_RASPI4B_USB_STORAGE_VENDOR,
      .product = CONFIG_RASPI4B_USB_STORAGE_PRODUCT,
      .configuration_index = CONFIG_RASPI4B_USB_STORAGE_CONFIGURATION_INDEX,
      .interface_number = CONFIG_RASPI4B_USB_STORAGE_INTERFACE,
      .lun = CONFIG_RASPI4B_USB_STORAGE_LUN,
      .power_budget_ma = CONFIG_RASPI4B_USB_STORAGE_POWER_MA,
#ifdef CONFIG_RASPI4B_USB_STORAGE_VERIFY_CRC
      .verify_crc = true,
      .first_crc = CONFIG_RASPI4B_USB_STORAGE_FIRST_CRC,
      .last_crc = CONFIG_RASPI4B_USB_STORAGE_LAST_CRC,
#endif
    };
    int length = snprintf(result, sizeof(result),
      "USBSTORAGETEST BEGIN root=%u hub=%u vid=0x%04x pid=0x%04x config_index=%u interface=%u lun=%u grant_ma=%u verify_crc=%u\n",
      selector.root_port, selector.hub_port, selector.vendor, selector.product,
      selector.configuration_index, selector.interface_number, selector.lun,
      selector.power_budget_ma, selector.verify_crc ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      { raspi4b_shell_write(&console, result, (size_t)length); }
    int test_ret = usb_pcie_error;
    if (test_ret == 0)
      { test_ret = raspi4b_xhci_storage_selftest(&selector, &info); }
    else
      {
        info.operation_error = test_ret;
        length = snprintf(result, sizeof(result),
                          "USBSTORAGETEST SKIP pcie_error=%d\n", test_ret);
        if (length > 0 && (size_t)length < sizeof(result))
          { raspi4b_shell_write(&console, result, (size_t)length); }
      }
    length = snprintf(result, sizeof(result),
      "USBSTORAGETEST %s error=%d stage=%u operation=%d cleanup=%d owner=%d storage=%d/%u slots_closed=%u halt=%u watchdog_stopped=%u guard_released=%u root_power_restored=%u hub_port_restored=%u retained=%u\n",
      test_ret == 0 ? "PASS" : "FAIL", test_ret, info.stage,
      info.operation_error, info.cleanup_error, info.owner_error,
      info.storage.error, info.storage.stage, info.slots_closed,
      info.stopped ? 1u : 0u, info.watchdog_stopped ? 1u : 0u,
      info.guard_released ? 1u : 0u,
      info.root_power_restored ? 1u : 0u, info.hub_port_restored ? 1u : 0u,
      info.session_retained ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      { raspi4b_shell_write(&console, result, (size_t)length); }
    length = snprintf(result, sizeof(result),
      "USBSTORAGETEST TARGET root=0x%04x/0x%04x slot=%u route=0x%x speed=%u vid=0x%04x pid=0x%04x config=%u max_lun=%u\n",
      info.root.vendor, info.root.product, info.target.slot, info.target.route,
      info.target.speed, info.target.vendor, info.target.product,
      info.storage.configuration_value, info.storage.max_lun);
    if (length > 0 && (size_t)length < sizeof(result))
      { raspi4b_shell_write(&console, result, (size_t)length); }
    length = snprintf(result, sizeof(result),
      "USBSTORAGETEST MEDIA blocks=%llu block_size=%u reads=%u first_crc=0x%08x last_crc=0x%08x repeat_equal=%u expected_requested=%u expected_match=%u\n",
      (unsigned long long)info.storage.info.blocks,
      info.storage.info.block_size, info.storage.reads_completed,
      info.storage.first_crc, info.storage.last_crc,
      info.storage.repeat_equal ? 1u : 0u, selector.verify_crc ? 1u : 0u,
      info.storage.expected_crc_match ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      { raspi4b_shell_write(&console, result, (size_t)length); }
  }
#endif
#ifdef CONFIG_RASPI4B_USB_HID_SELFTEST
  {
    char result[512];
    struct raspi4b_xhci_hid_result_s info = { 0 };
    const struct raspi4b_xhci_hid_plan_s plan =
    {
      .selector =
      {
        .root_port = CONFIG_RASPI4B_USB_HID_ROOT_PORT,
        .hub_port = CONFIG_RASPI4B_USB_HID_HUB_PORT,
        .vendor = CONFIG_RASPI4B_USB_HID_VENDOR,
        .product = CONFIG_RASPI4B_USB_HID_PRODUCT,
        .configuration_index = CONFIG_RASPI4B_USB_HID_CONFIGURATION_INDEX,
        .interface_number = CONFIG_RASPI4B_USB_HID_INTERFACE,
        .protocol = CONFIG_RASPI4B_USB_HID_PROTOCOL,
        .power_budget_ma = CONFIG_RASPI4B_USB_HID_POWER_MA,
      },
      .expected_events = CONFIG_RASPI4B_USB_HID_EXPECT_EVENTS,
      .expected_crc = CONFIG_RASPI4B_USB_HID_EXPECT_CRC,
      .timeout_ms = CONFIG_RASPI4B_USB_HID_TIMEOUT_MS,
    };
    int length = snprintf(result, sizeof(result),
      "USBHIDTEST BEGIN root=%u hub=%u vid=0x%04x pid=0x%04x config_index=%u interface=%u protocol=%u grant_ma=%u expect_events=%u expect_crc=0x%08x timeout_ms=%u\n",
      plan.selector.root_port, plan.selector.hub_port, plan.selector.vendor,
      plan.selector.product, plan.selector.configuration_index,
      plan.selector.interface_number, plan.selector.protocol,
      plan.selector.power_budget_ma, plan.expected_events, plan.expected_crc,
      plan.timeout_ms);
    if (length > 0 && (size_t)length < sizeof(result))
      { raspi4b_shell_write(&console, result, (size_t)length); }
    int test_ret = usb_pcie_error;
    if (test_ret == 0) { test_ret = raspi4b_xhci_hid_selftest(&plan, &info); }
    else
      {
        info.host.operation_error = test_ret;
        length = snprintf(result, sizeof(result),
                          "USBHIDTEST SKIP pcie_error=%d\n", test_ret);
        if (length > 0 && (size_t)length < sizeof(result))
          { raspi4b_shell_write(&console, result, (size_t)length); }
      }
    length = snprintf(result, sizeof(result),
      "USBHIDTEST %s error=%d stage=%u operation=%d cleanup=%d owner=%d hid=%d/%u slots_closed=%u halt=%u watchdog_stopped=%u guard_released=%u root_power_restored=%u hub_port_restored=%u retained=%u\n",
      test_ret == 0 ? "PASS" : "FAIL", test_ret, info.host.stage,
      info.host.operation_error, info.host.cleanup_error, info.host.owner_error,
      info.hid.error, info.hid.stage, info.host.slots_closed,
      info.host.stopped ? 1u : 0u, info.host.watchdog_stopped ? 1u : 0u,
      info.host.guard_released ? 1u : 0u,
      info.host.root_power_restored ? 1u : 0u,
      info.host.hub_port_restored ? 1u : 0u, info.host.session_retained ? 1u : 0u);
    if (length > 0 && (size_t)length < sizeof(result))
      { raspi4b_shell_write(&console, result, (size_t)length); }
    length = snprintf(result, sizeof(result),
      "USBHIDTEST TARGET root=0x%04x/0x%04x slot=%u route=0x%x speed=%u vid=0x%04x pid=0x%04x config=%u\n",
      info.host.root.vendor, info.host.root.product, info.host.target.slot,
      info.host.target.route, info.host.target.speed, info.host.target.vendor,
      info.host.target.product, info.hid.configuration_value);
    if (length > 0 && (size_t)length < sizeof(result))
      { raspi4b_shell_write(&console, result, (size_t)length); }
    length = snprintf(result, sizeof(result),
      "USBHIDTEST INPUT reports=%u events=%u crc=0x%08x expect_events=%u expect_crc=0x%08x released=%u\n",
      info.reports, info.events, info.crc, plan.expected_events, plan.expected_crc,
      info.released);
    if (length > 0 && (size_t)length < sizeof(result))
      { raspi4b_shell_write(&console, result, (size_t)length); }
    for (unsigned int i = 0; i < info.events && i < RASPI4B_HID_TEST_MAX_EVENTS; i++)
      {
        const struct usb_hid_boot_event_s *event = &info.input[i];
        length = snprintf(result, sizeof(result),
          "USBHIDTEST EVENT n=%u type=%u usage=%u value=%u buttons=%u dx=%d dy=%d\n",
          i, event->type, event->usage, event->value, event->buttons,
          (int)event->dx, (int)event->dy);
        if (length > 0 && (size_t)length < sizeof(result))
          { raspi4b_shell_write(&console, result, (size_t)length); }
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
#ifdef CONFIG_RASPI4B_GENET_NET_SELFTEST
    {
      struct raspi4b_genet_net_result_s network = { 0 };
      int network_ret = test_ret;

      if (network_ret == 0)
        {
          network_ret = raspi4b_genet_net_selftest(
            fdt_get(), fdt_get_size(), &info, &network);
        }

      length = snprintf(result, sizeof(result),
                        "GENETNETTEST %s sent=%u matched=%u bytes=%u cycles=%u stopped=%u stage=%u error=%d\n",
                        network_ret == 0 ? "PASS" : "FAIL",
                        network.sent, network.matched, network.bytes,
                        network.cycles, network.stopped, network.stage,
                        network_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }

      length = snprintf(result, sizeof(result),
                        "GENETNETTEST STATS tx=%u rx=%u irq_rx=%u irq_tx=%u dropped=%u requeues=%u fault=%d\n",
                        network.tx_packets, network.rx_packets,
                        network.irq_rx, network.irq_tx, network.dropped,
                        network.requeues, network.fault);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }

      length = snprintf(result, sizeof(result),
                        "GENETNETTEST IP rx=%u drop=%u csum=%u UDP rx=%u drop=%u csum=%u\n",
                        network.ip_received, network.ip_dropped,
                        network.ip_checksums, network.udp_received,
                        network.udp_dropped, network.udp_checksums);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }

      length = snprintf(result, sizeof(result),
                        "GENETNETTEST MAC tx=%u good=%u fcs=%u fragments=%u irq=0x%08x speed=%u restored=%u\n",
                        network.hw_packets, network.hw_good, network.hw_fcs,
                        network.hw_fragments, network.hw_irq, network.speed,
                        network.restored_speed);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
    }
#endif
#ifdef CONFIG_RASPI4B_GENET_PHYSICAL_SELFTEST
    {
      struct raspi4b_genet_physical_result_s physical = { 0 };
      int physical_ret = test_ret;

      if (physical_ret == 0)
        {
          physical_ret = raspi4b_genet_physical_selftest(
            fdt_get(), fdt_get_size(), &info, &physical);
        }

      length = snprintf(result, sizeof(result),
                        "GENETPHYSICALTEST %s tx=%u rx=%u frames=%u speed=%u full=%u peer=%02x:%02x:%02x:%02x:%02x:%02x stage=%u error=%d\n",
                        physical_ret == 0 ? "PASS" : "FAIL",
                        physical.tx_length, physical.rx_length,
                        physical.rx_frames, physical.speed_mbps,
                        physical.full_duplex, physical.peer_mac[0],
                        physical.peer_mac[1], physical.peer_mac[2],
                        physical.peer_mac[3], physical.peer_mac[4],
                        physical.peer_mac[5], physical.stage, physical_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET physical result", -EIO);
        }
#ifdef CONFIG_RASPI4B_GENET_IRQ_SELFTEST
      length = snprintf(result, sizeof(result),
                        "GENETIRQTEST %s tx=%u matched=%u rx=%u tx_wraps=%u rx_wraps=%u irq_rx=%u irq_tx=%u irq_errors=%u stopped=%u error=%d\n",
                        physical_ret == 0 ? "PASS" : "FAIL",
                        physical.tx_frames, physical.matched,
                        physical.rx_frames, physical.tx_wraps,
                        physical.rx_wraps, physical.irq_rx,
                        physical.irq_tx, physical.irq_errors,
                        physical.dma_stopped, physical_ret);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
      else
        {
          raspi4b_console_error("format GENET IRQ result", -EIO);
        }
      length = snprintf(result, sizeof(result),
                        "GENETIRQTEST RING initial=%08x rx=%08x/%08x tx=%08x/%08x desc=%08x ptr=%08x/%08x\n",
                        physical.dma_debug[0], physical.dma_debug[1],
                        physical.dma_debug[2], physical.dma_debug[3],
                        physical.dma_debug[4], physical.dma_debug[5],
                        physical.dma_debug[6], physical.dma_debug[7]);
      if (length > 0 && (size_t)length < sizeof(result))
        {
          raspi4b_shell_write(&console, result, (size_t)length);
        }
#endif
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
#ifdef CONFIG_RASPI4B_PINCTRL_SELFTEST
  {
    struct raspi4b_pinctrl_snapshot_s snapshot;
    char result[96];
    unsigned int i;
    int test_ret = raspi4b_pinctrl_snapshot(&snapshot);
    int length;
    if (snapshot.window.base != 0)
      {
        length = snprintf(result, sizeof(result),
                          "PINCTRLWINDOW base=0x%llx dtb=0x%lx access=0x%lx "
                          "source=%s alias=%u\n",
                          (unsigned long long)snapshot.window.base,
                          (unsigned long)snapshot.window.declared_size,
                          (unsigned long)snapshot.window.access_size,
                          snapshot.window.bcm2711_pull_tail ? "bcm2711" : "dtb",
                          snapshot.window.gpiomem_alias ? 1u : 0u);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }
        else
          {
            test_ret = -EIO;
          }
      }
    for (i = 0; i < snapshot.count; i++)
      {
        length = snprintf(result, sizeof(result),
                          "PINCTRL pin=%u function=%u pull=%u latch=unknown\n",
                          RASPI4B_PIN_FIRST + i, snapshot.pins[i].function,
                          snapshot.pins[i].pull);
        if (length > 0 && (size_t)length < sizeof(result))
          {
            raspi4b_shell_write(&console, result, (size_t)length);
          }
      }
    length = snprintf(result, sizeof(result),
                      "PINCTRLTEST %s mode=hardware-readonly pins=%u error=%d\n",
                      test_ret == 0 ? "PASS" : "FAIL", snapshot.count, test_ret);
    if (length > 0 && (size_t)length < sizeof(result))
      {
        raspi4b_shell_write(&console, result, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format pinctrl self-test result", -EIO);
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
#ifdef CONFIG_RASPI4B_SMP_SELFTEST
  {
    struct raspi4b_smp_test_result_s result;
    char line[160];
    int test_ret = raspi4b_smp_selftest(&result);
    int length = snprintf(line, sizeof(line),
                          "SMPTEST %s cpus=0x%08x arrived=%u "
                          "counter=%u iterations=%u ipi_calls=%u "
                          "ipi_mask=0x%08x error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL", result.cpu_mask,
                          result.arrived, result.counter, result.iterations,
                          result.ipi_calls, result.ipi_mask, test_ret);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format SMP self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_PMU_SELFTEST
  {
    struct raspi4b_pmu_test_result_s result;
    char line[384];
    int test_ret = raspi4b_pmu_selftest(&result);
    int length = snprintf(line, sizeof(line),
                          "PMUTEST %s cpus=0x%08x started=0x%08x configured=%u "
                          "version=%u "
                          "counters=%u implementer=0x%02x min_cycles=%llu "
                          "max_cycles=%llu min_events=%llu max_events=%llu "
                          "min_group_events=%llu max_group_events=%llu "
                          "overflows=%u group_cpus=%u interrupt_overflows=%u "
                          "interrupt_dispatches=%u gic_injected=%u error=%d\n",
                          test_ret == 0 ? "PASS" : "FAIL", result.cpu_mask,
                          result.started_cpus,
                          result.configured_cpus, result.pmu_version,
                          result.counters, result.implementer,
                          (unsigned long long)result.minimum_cycles,
                          (unsigned long long)result.maximum_cycles,
                          (unsigned long long)result.minimum_events,
                          (unsigned long long)result.maximum_events,
                          (unsigned long long)result.minimum_group_events,
                          (unsigned long long)result.maximum_group_events,
                          result.overflows,
                          result.group_cpus,
                          result.interrupt_overflows,
                          result.interrupt_dispatches,
                          result.injected_interrupts,
                          test_ret);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format PMU self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_V3D_SELFTEST
  {
    struct raspi4b_v3d_probe_result_s result;
    char line[384];
    int test_ret = raspi4b_v3d_get_identity(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length;

    if (test_ret < 0)
      {
        memset(&result, 0, sizeof(result));
      }

    length = snprintf(line, sizeof(line),
                      "V3DTEST %s error=%d hub=0x%08llx core=0x%08llx "
                      "tech=%u rev=%u cores=%u hosts=%u mmu=%u tfu=%u "
                      "tsy=%u mso=%u l3c=%u power=%u/%u clock=%u/%u "
                      "hub_id=0x%08x/0x%08x/0x%08x/0x%08x "
                      "core_id=0x%08x/0x%08x/0x%08x\n",
                      status, test_ret,
                      (unsigned long long)result.identity.hub_base,
                      (unsigned long long)result.identity.core_base,
                      (unsigned int)result.identity.technology_version,
                      (unsigned int)result.identity.revision,
                      (unsigned int)result.identity.cores,
                      (unsigned int)result.identity.hosts,
                      (unsigned int)result.identity.has_mmu,
                      (unsigned int)result.identity.has_tfu,
                      (unsigned int)result.identity.has_tsy,
                      (unsigned int)result.identity.has_mso,
                      (unsigned int)result.identity.has_l3_cache,
                      (unsigned int)result.power_on_before,
                      (unsigned int)result.power_on_after,
                      (unsigned int)result.clock_enabled_before,
                      (unsigned int)result.clock_enabled_after,
                      result.identity.hub_ident0,
                      result.identity.hub_ident1,
                      result.identity.hub_ident2,
                      result.identity.hub_ident3,
                      result.identity.core_ident0,
                      result.identity.core_ident1,
                      result.identity.core_ident2);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format V3D self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_V3D_RESET_SELFTEST
  {
    struct raspi4b_v3d_reset_test_result_s result;
    char line[256];
    int test_ret = raspi4b_v3d_reset_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "V3DRESETTEST %s error=%d resets=%u restored=%u "
                          "recovery_error=%d bridge=0x%08x before_tech=%u "
                          "before_core=0x%08x after_tech=%u "
                          "after_core=0x%08x\n",
                          status, test_ret, result.resets,
                          (unsigned int)result.restored,
                          result.recovery_error, result.bridge_id,
                          (unsigned int)result.before.technology_version,
                          result.before.core_ident0,
                          (unsigned int)result.after.technology_version,
                          result.after.core_ident0);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format V3D reset self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_V3D_DEVICE_SELFTEST
  {
    struct raspi4b_v3d_device_test_result_s result;
    char line[256];
    int test_ret = raspi4b_v3d_device_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "V3DSESSIONTEST %s error=%d powered=%u clocked=%u tech=%u "
                          "cores=%u hosts=%u mmu=%u restored=%u "
                          "recovery_error=%d\n",
                          status, test_ret,
                          (unsigned int)result.powered_on,
                          (unsigned int)result.clocked_on,
                          (unsigned int)result.identity.technology_version,
                          (unsigned int)result.identity.cores,
                          (unsigned int)result.identity.hosts,
                          (unsigned int)result.identity.has_mmu,
                          (unsigned int)result.restored,
                          result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format V3D device self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_V3D_IRQ_SELFTEST
  {
    struct raspi4b_v3d_irq_test_result_s result;
    char line[256];
    int test_ret = raspi4b_v3d_irq_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "V3DIRQTEST %s error=%d dispatches=%llu "
                          "core=0x%08x hub=0x%08x restored=%u "
                          "recovery_error=%d\n",
                          status, test_ret,
                          (unsigned long long)result.dispatches,
                          result.core_seen, result.hub_seen,
                          (unsigned int)result.restored,
                          result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format V3D IRQ self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_V3D_MMU_SELFTEST
  {
    struct raspi4b_v3d_mmu_test_result_s result;
    char line[256];
    int test_ret = raspi4b_v3d_mmu_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "V3DMMUTEST %s error=%d va=%u pa=%u version=%u "
                          "pages=%u irq=%llu core=0x%08x hub=0x%08x "
                          "restored=%u recovery_error=%d\n",
                          status, test_ret,
                          (unsigned int)result.va_width,
                          (unsigned int)result.pa_width,
                          (unsigned int)result.version, result.mapped_pages,
                          (unsigned long long)result.irq_dispatches,
                          result.irq_core_seen, result.irq_hub_seen,
                          (unsigned int)result.restored,
                          result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format V3D MMU self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_V3D_QUEUE_SELFTEST
  {
    struct raspi4b_v3d_queue_test_result_s result;
    char line[256];
    int test_ret = raspi4b_v3d_queue_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "V3DQUEUETEST %s error=%d start=0x%08x "
                          "end=0x%08x submitted=%llu completed=%llu "
                          "completion=0x%08x irq=%llu timeouts=%llu "
                          "cache=%llu/%llu tfu=%u/%u csd=%u "
                          "restored=%u recovery_error=%d\n",
                          status, test_ret, result.start, result.end,
                          (unsigned long long)result.submitted,
                          (unsigned long long)result.completed,
                          result.completion_observed,
                          (unsigned long long)result.irq_dispatches,
                          (unsigned long long)result.timeouts,
                          (unsigned long long)result.cache_invalidations,
                          (unsigned long long)result.cache_cleans,
                          (unsigned int)result.tfu_verified,
                          result.tfu_words,
                          (unsigned int)result.csd_verified,
                          (unsigned int)result.restored,
                          result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format V3D queue self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_RPIVID_SELFTEST
  {
    struct raspi4b_rpivid_probe_result_s result;
    char line[256];
    int test_ret = raspi4b_rpivid_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "RPIVIDTEST %s error=%d version=0x%08x "
                          "ictrl=0x%08x active1=%u active2=%u "
                          "clock=%u/%u\n",
                          status, test_ret, result.identity.version,
                          result.identity.ictrl,
                          (unsigned int)result.identity.active1_status,
                          (unsigned int)result.identity.active2_status,
                          (unsigned int)result.clock_enabled_before,
                          (unsigned int)result.clock_enabled_after);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format RPiVid self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_RPIVID_DEVICE_SELFTEST
  {
    struct raspi4b_rpivid_device_test_result_s result;
    char line[256];
    int test_ret = raspi4b_rpivid_device_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "RPIVIDSESSIONTEST %s error=%d clocked=%u "
                          "cycled=%u "
                          "version=0x%08x ictrl=0x%08x restored=%u "
                          "recovery_error=%d\n",
                          status, test_ret,
                          (unsigned int)result.clocked_on,
                          (unsigned int)result.clock_cycled,
                          result.identity.version, result.identity.ictrl,
                          (unsigned int)result.restored,
                          result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format RPiVid device self-test result",
                              -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_RPIVID_IRQ_SELFTEST
  {
    struct raspi4b_rpivid_irq_test_result_s result;
    char line[256];
    int test_ret = raspi4b_rpivid_irq_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "RPIVIDIRQTEST %s error=%d restored=%u "
                          "recovery_error=%d\n",
                          status, test_ret, (unsigned int)result.restored,
                          result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format RPiVid IRQ self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_RPIVID_COMMAND_SELFTEST
  {
    struct raspi4b_rpivid_command_test_result_s result;
    char line[256];
    int test_ret = raspi4b_rpivid_command_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "RPIVIDCMDTEST %s error=%d commands=%u "
                          "bytes=%u padded=%u sealed=%u rejected=%u/%u/%u "
                          "plan=%u prob=%u packet=%u sps=%u pps=%u slice=%u job=%u "
                          "phase2=%u "
                          "buffers=%u "
                          "runner=%u "
                          "native=%u "
                          "reset=%u "
                          "recovery_error=%d\n",
                          status, test_ret, (unsigned int)result.commands,
                          (unsigned int)result.used_bytes,
                          (unsigned int)result.padded_bytes,
                          (unsigned int)result.sealed,
                          (unsigned int)result.rejected_start,
                          (unsigned int)result.rejected_phase2,
                          (unsigned int)result.rejected_version,
                          (unsigned int)result.plan_ok,
                          (unsigned int)result.prob_ok,
                          (unsigned int)result.bitstream_ok,
                          (unsigned int)result.sps_ok,
                          (unsigned int)result.pps_ok,
                          (unsigned int)result.slice_ok,
                          (unsigned int)result.job_ok,
                          (unsigned int)result.phase2_ok,
                          (unsigned int)result.buffers_ok,
                          (unsigned int)result.runner_ok,
                          (unsigned int)result.native_bound,
                          (unsigned int)result.reset, result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format RPiVid command self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_RPIVID_DECODE_SELFTEST
  {
    struct raspi4b_rpivid_decode_test_result_s result;
    char line[256];
    int test_ret = raspi4b_rpivid_decode_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "RPIVIDDECODETEST %s error=%d decoded=%u verified=%u "
                          "restored=%u watchdog=%u/%u luma=%u/%u "
                          "chroma=%u/%u commands=%u/%u irq=%llu/%llu "
                          "recovery_error=%d\n",
                          status, test_ret, (unsigned int)result.decoded,
                          (unsigned int)result.pixels_verified,
                          (unsigned int)result.restored,
                          (unsigned int)result.watchdog_armed,
                          (unsigned int)result.watchdog_left_armed,
                          (unsigned int)result.luma_checked, 4096u,
                          (unsigned int)result.chroma_checked, 2048u,
                          (unsigned int)result.commands, 60u,
                          (unsigned long long)result.active1_dispatches,
                          (unsigned long long)result.active2_dispatches,
                          result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format RPiVid decode self-test result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_RPIVID_DEPENDENT_DECODE_SELFTEST
  {
    struct raspi4b_rpivid_decode_test_result_s result;
    char line[256];
    int test_ret = raspi4b_rpivid_dependent_decode_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "RPIVIDDEPDECODETEST %s error=%d decoded=%u verified=%u "
                          "restored=%u watchdog=%u/%u luma=%u/%u "
                          "chroma=%u/%u commands=%u/%u irq=%llu/%llu "
                          "recovery_error=%d\n",
                          status, test_ret, (unsigned int)result.decoded,
                          (unsigned int)result.pixels_verified,
                          (unsigned int)result.restored,
                          (unsigned int)result.watchdog_armed,
                          (unsigned int)result.watchdog_left_armed,
                          (unsigned int)result.luma_checked, 16384u,
                          (unsigned int)result.chroma_checked, 8192u,
                          (unsigned int)result.commands, 136u,
                          (unsigned long long)result.active1_dispatches,
                          (unsigned long long)result.active2_dispatches,
                          result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format RPiVid dependent decode result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_RPIVID_TILE_DECODE_SELFTEST
  {
    struct raspi4b_rpivid_decode_test_result_s result;
    char line[256];
    int test_ret = raspi4b_rpivid_tile_decode_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(line, sizeof(line),
                          "RPIVIDTILEDECODETEST %s error=%d decoded=%u verified=%u "
                          "restored=%u watchdog=%u/%u luma=%u/%u "
                          "chroma=%u/%u commands=%u/%u irq=%llu/%llu "
                          "recovery_error=%d\n",
                          status, test_ret, (unsigned int)result.decoded,
                          (unsigned int)result.pixels_verified,
                          (unsigned int)result.restored,
                          (unsigned int)result.watchdog_armed,
                          (unsigned int)result.watchdog_left_armed,
                          (unsigned int)result.luma_checked, 16384u,
                          (unsigned int)result.chroma_checked, 8192u,
                          (unsigned int)result.commands, 240u,
                          (unsigned long long)result.active1_dispatches,
                          (unsigned long long)result.active2_dispatches,
                          result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format RPiVid tile decode result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_RPIVID_P_DECODE_SELFTEST
  {
    struct raspi4b_rpivid_p_decode_test_result_s result;
    char line[384];
    int test_ret = raspi4b_rpivid_p_decode_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(
      line, sizeof(line),
      "RPIVIDPDECODETEST %s error=%d idr=%u p=%u ref=%u restored=%u "
      "watchdog=%u/%u idr_luma=%u/4096 p_luma=%u/4096 ref_luma=%u/4096 "
      "idr_chroma=%u/2048 p_chroma=%u/2048 ref_chroma=%u/2048 "
      "commands=%u/%u phase2=%u dpb=%u irq=%llu/%llu recovery_error=%d\n",
      status, test_ret, (unsigned int)result.idr_decoded,
      (unsigned int)result.p_decoded,
      (unsigned int)result.reference_preserved,
      (unsigned int)result.restored, (unsigned int)result.watchdog_armed,
      (unsigned int)result.watchdog_left_armed,
      (unsigned int)result.idr_luma_checked,
      (unsigned int)result.p_luma_checked,
      (unsigned int)result.reference_luma_checked,
      (unsigned int)result.idr_chroma_checked,
      (unsigned int)result.p_chroma_checked,
      (unsigned int)result.reference_chroma_checked,
      (unsigned int)result.idr_commands,
      (unsigned int)result.p_commands,
      (unsigned int)result.phase2_writes,
      (unsigned int)result.dpb_generation,
      (unsigned long long)result.active1_dispatches,
      (unsigned long long)result.active2_dispatches,
      result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format RPiVid P decode result", -EIO);
      }
  }
#endif
#ifdef CONFIG_RASPI4B_RPIVID_B_DECODE_SELFTEST
  {
    struct raspi4b_rpivid_b_decode_test_result_s result;
    char line[384];
    int test_ret = raspi4b_rpivid_b_decode_selftest(&result);
    const char *status = test_ret == 0 ? "PASS" :
                         test_ret == -ENODEV ? "SKIP" : "FAIL";
    int length = snprintf(
      line, sizeof(line),
      "RPIVIDBDECODETEST %s error=%d idr=%u p=%u b=%u order=%u restored=%u "
      "watchdog=%u/%u luma=%u/%u/%u chroma=%u/%u/%u commands=%u/%u/%u "
      "phase2=%u dpb=%u irq=%llu/%llu recovery_error=%d\n",
      status, test_ret, (unsigned int)result.idr_decoded,
      (unsigned int)result.p_decoded, (unsigned int)result.b_decoded,
      (unsigned int)result.reordered, (unsigned int)result.restored,
      (unsigned int)result.watchdog_armed,
      (unsigned int)result.watchdog_left_armed,
      (unsigned int)result.idr_luma_checked,
      (unsigned int)result.p_luma_checked,
      (unsigned int)result.b_luma_checked,
      (unsigned int)result.idr_chroma_checked,
      (unsigned int)result.p_chroma_checked,
      (unsigned int)result.b_chroma_checked,
      (unsigned int)result.idr_commands,
      (unsigned int)result.p_commands,
      (unsigned int)result.b_commands,
      (unsigned int)result.phase2_writes,
      (unsigned int)result.dpb_generation,
      (unsigned long long)result.active1_dispatches,
      (unsigned long long)result.active2_dispatches,
      result.recovery_error);
    if (length > 0 && (size_t)length < sizeof(line))
      {
        raspi4b_shell_write(&console, line, (size_t)length);
      }
    else
      {
        raspi4b_console_error("format RPiVid B decode result", -EIO);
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
