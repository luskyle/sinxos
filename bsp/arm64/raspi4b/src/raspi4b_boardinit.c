#include "sinxos-conf.h"

#include "sinxos/assert.h"
#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/sys/stat.h"

#include "raspi4b_console.h"
#ifdef CONFIG_RASPI4B_FRAMEBUFFER_SELFTEST
#  include "sinxos/arch/arch.h"
#  include "raspi4b_framebuffer_selftest.h"
#endif
#ifdef CONFIG_RASPI4B_FRAMEBUFFER_DEV
#  include "sinxos/arch/arch.h"
#  include "raspi4b_framebuffer_dev.h"
#endif
#ifdef CONFIG_RASPI4B_CAMERA_CAPTURE_BOOT
#  include "sinxos/arch/arch.h"
#  include "raspi4b_camera_capture_service.h"
static struct raspi4b_camera_capture_service_s g_camera_capture_service;
static const struct raspi4b_camera_capture_service_config_s
  g_camera_capture_config =
  {
    .parent_minimum_hz =
      RASPI4B_CAMERA_CAPTURE_SERVICE_PARENT_MIN_HZ,
    .parent_maximum_hz =
      RASPI4B_CAMERA_CAPTURE_SERVICE_PARENT_MAX_HZ,
    .csi_index = RASPI4B_CAMERA_CAPTURE_SERVICE_CSI_AUTO,
    .frame_count = RASPI4B_CAMERA_CAPTURE_SERVICE_DEFAULT_FRAMES,
    .path = "/dev/camera0"
  };
#endif

#ifdef CONFIG_RASPI4B_RPIVID_DEV
#  include "raspi4b_rpivid_dev.h"
#endif
#ifdef CONFIG_RASPI4B_RNG200
#  include "raspi4b_rng200.h"
#endif
#ifdef CONFIG_RASPI4B_RNG200_RANDOM_BOOT
#  include "sinxos/libs/fdt.h"
#  include "raspi4b_rng200_random.h"
static struct raspi4b_rng200_random_s g_rng200_random;
#endif
#ifdef CONFIG_RASPI4B_THERMAL
int raspi4b_thermal_register(void);
#endif
#ifdef CONFIG_RASPI4B_THERMAL_GUARD_BOOT
#  include "raspi4b_thermal_service.h"
#endif
#ifdef CONFIG_RASPI4B_THERMAL_FREQUENCY_BOOT
#  include "raspi4b_thermal_frequency.h"
#endif
#ifdef CONFIG_RASPI4B_FIRMWARE
#  include "raspi4b_clock.h"
#  include "raspi4b_firmware.h"
#endif
#ifdef CONFIG_RASPI4B_UART_MANAGER_BOOT
#  include "raspi4b_uart_manager_boot.h"
#endif
#ifdef CONFIG_RASPI4B_I2C_BOOT
#  include "raspi4b_i2c_boot.h"
#endif
#ifdef CONFIG_RASPI4B_SPI_BOOT
#  include "raspi4b_spi_boot.h"
#endif
#ifdef CONFIG_RASPI4B_I2S_PROBE
#  include "sinxos/arch/arch.h"
#  include "raspi4b_i2s_device.h"
static struct raspi4b_i2s_device_s g_i2s_probe;
#endif
#ifdef CONFIG_RASPI4B_I2S_AUDIO_BOOT
#  include "sinxos/arch/arch.h"
#  include "raspi4b_i2s_audio.h"
static struct raspi4b_i2s_audio_s g_i2s_audio;
#endif
#ifdef CONFIG_RASPI4B_I2S_TONE
#  include "sinxos/arch/arch.h"
#  include "raspi4b_i2s_tone.h"
static struct raspi4b_i2s_tone_result_s g_i2s_tone;
#endif
#ifdef CONFIG_RASPI4B_BT_FIRMWARE_TEST
#  include "sinxos/arch/arch.h"
#  include "raspi4b_bt_firmware_test.h"
static struct raspi4b_bt_firmware_test_result_s g_bt_firmware_test;

static void bluetooth_test_number(unsigned int value)
{
  char digits[10];
  unsigned int count = 0;
  do
    {
      digits[count++] = (char)('0' + value % 10u);
      value /= 10u;
    }
  while (value != 0);
  while (count != 0)
    {
      up_putc(digits[--count]);
    }
}
#endif
#ifdef CONFIG_RASPI4B_PM
#  include "raspi4b_pm.h"
#endif
#ifdef CONFIG_RASPI4B_V3D
#  include "raspi4b_v3d.h"
#endif
#if defined(CONFIG_RASPI4B_SD_FAT) || defined(CONFIG_RASPI4B_SD_DMA_SELFTEST)
#  include "raspi4b_sd.h"
#endif
#ifdef CONFIG_RASPI4B_SD_FAT

static int g_sd_fat_status = -ENODEV;

int raspi4b_sd_fat_status(void)
{
  return g_sd_fat_status;
}
#endif

void qemu_memory_initialize(void)
{
}

void qemu_board_initialize(void)
{
}

void board_late_initialize(void)
{
  int ret;

#ifdef CONFIG_RASPI4B_SD_FAT
  ret = raspi4b_sd_register();
  if (ret == 0)
    {
      ret = raspi4b_sd_register_data_partition();
    }

  if (ret == 0)
    {
      ret = nx_mount("/dev/mmcsd0p2", "/", "vfat", 0, NULL);
    }

  g_sd_fat_status = ret;
  if (ret < 0)
    {
      raspi4b_console_error("initialize SD FAT root", ret);
    }
#elif defined(CONFIG_FS_TMPFS)
  ret = nx_mount(NULL, "/", "tmpfs", 0, NULL);
  if (ret < 0)
    {
      raspi4b_console_error("mount /", ret);
      PANIC();
    }

  if (mkdir("/dev", 0777) < 0)
    {
      raspi4b_console_error("create /dev", -errno);
      PANIC();
    }
#endif

#ifdef CONFIG_RASPI4B_UART_IRQ_SELFTEST
  ret = raspi4b_pm_initialize();
  if (ret == 0)
    {
      ret = raspi4b_uart_irq_guard_start();
    }

  if (ret < 0)
    {
      raspi4b_console_error("arm UART IRQ watchdog", ret);
      PANIC();
    }
#endif

  ret = raspi4b_console_register();
  if (ret < 0)
    {
      raspi4b_console_error("register /dev/console", ret);
      PANIC();
    }

#ifdef CONFIG_RASPI4B_FRAMEBUFFER_SELFTEST
  {
    struct raspi4b_framebuffer_selftest_s framebuffer;
    const char *marker = "FRAMEBUFFERTEST DRAWN visual=unverified\n";

    ret = raspi4b_framebuffer_selftest(&framebuffer);
    if (ret < 0)
      {
        raspi4b_console_error("draw framebuffer diagnostic", ret);
      }
    else
      {
        while (*marker != '\0')
          {
            up_putc(*marker++);
          }
      }
  }
#endif

#ifdef CONFIG_RASPI4B_FRAMEBUFFER_DEV
  {
    const char *marker = "FRAMEBUFFERDEV REGISTERED /dev/fb0 visual=unverified\n";

    ret = raspi4b_framebuffer_dev_initialize();
    if (ret < 0)
      {
        raspi4b_console_error("register /dev/fb0", ret);
      }
    else
      {
        while (*marker != '\0')
          {
            up_putc(*marker++);
          }
      }
  }
#endif

#ifdef CONFIG_RASPI4B_RPIVID_DEV
  ret = raspi4b_rpivid_dev_initialize();
  if (ret < 0)
    {
      raspi4b_console_error("register /dev/rpivid0", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_FIRMWARE
  ret = raspi4b_firmware_initialize();
  if (ret < 0)
    {
      raspi4b_console_error("initialize firmware GPIO/LED/regulators", ret);
    }

  ret = raspi4b_clock_initialize();
  if (ret < 0)
    {
      raspi4b_console_error("initialize firmware/CPRMAN clocks", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_UART_MANAGER_BOOT
  ret = raspi4b_uart_manager_boot_start();
  if (ret < 0)
    {
      raspi4b_console_error("register Pi 4B UART devices", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_I2C_BOOT
  ret = raspi4b_i2c_boot_start();
  if (ret < 0)
    {
      raspi4b_console_error("register Pi 4B I2C devices", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_SPI_BOOT
  ret = raspi4b_spi_boot_start();
  if (ret < 0)
    {
      raspi4b_console_error("register Pi 4B SPI devices", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_I2S_PROBE
  ret = raspi4b_i2s_device_initialize_board(&g_i2s_probe, 1);
  if (ret == 0)
    {
      ret = raspi4b_i2s_device_close(&g_i2s_probe);
    }
  if (ret < 0)
    {
      raspi4b_console_error("I2S device probe/restore", ret);
      const char *failed =
        "I2SDEV PROBE FAIL state=unknown_or_retained recovery=reboot-required "
        "visual=unverified\n";
      while (*failed != '\0')
        {
          up_putc(*failed++);
        }
    }
  else
    {
      const char *passed =
        "I2SDEV PROBE PASS mode=restore-only visual=unverified\n";
      while (*passed != '\0')
        {
          up_putc(*passed++);
        }
    }
#endif

#ifdef CONFIG_RASPI4B_I2S_AUDIO_BOOT
  ret = raspi4b_i2s_audio_initialize(&g_i2s_audio, 1);
  if (ret < 0)
    {
      raspi4b_console_error("register /dev/i2s0", ret);
      const char *failed =
        "I2SDEV REGISTER FAIL state=unknown_or_retained "
        "recovery=reboot-required visual=unverified\n";
      while (*failed != '\0')
        {
          up_putc(*failed++);
        }
    }
  else
    {
      const char *registered =
        "I2SDEV REGISTERED /dev/i2s0 visual=unverified\n";
      while (*registered != '\0')
        {
          up_putc(*registered++);
        }
    }
#endif

#ifdef CONFIG_RASPI4B_I2S_TONE
  ret = raspi4b_i2s_tone_run(&g_i2s_tone);
  if (ret < 0)
    {
      raspi4b_console_error("run I2S TX tone diagnostic", ret);
      const char *failed =
        "I2STEST FAIL state=unknown_or_retained recovery=reboot-required "
        "visual=unverified\n";
      while (*failed != '\0')
        {
          up_putc(*failed++);
        }
    }
  else
    {
      const char *done =
        "I2STEST DONE frames=4800 writes=150 restored=1 visual=unverified\n";
      while (*done != '\0')
        {
          up_putc(*done++);
        }
    }
#endif

#ifdef CONFIG_RASPI4B_BT_FIRMWARE_TEST
  ret = raspi4b_bt_firmware_test_run(&g_bt_firmware_test);
  if (ret == 0 && g_bt_firmware_test.restored &&
      !g_bt_firmware_test.retained)
    {
      const char *prefix =
        g_bt_firmware_test.model == HCI_BCM_MODEL_4345C0 ?
        "BTTEST PASS model=BCM4345C0 commands=" :
        "BTTEST PASS model=BCM4345C5 commands=";
      while (*prefix != '\0')
        {
          up_putc(*prefix++);
        }
      bluetooth_test_number(g_bt_firmware_test.patch_commands);
      const char *suffix =
        " restored=1 visual=unverified\n";
      while (*suffix != '\0')
        {
          up_putc(*suffix++);
        }
    }
  else
    {
      raspi4b_console_error("run Bluetooth firmware diagnostic", ret);
      const char *failed = g_bt_firmware_test.retained ?
        "BTTEST FAIL state=unknown_or_retained recovery=reboot-required "
        "visual=unverified\n" :
        "BTTEST FAIL restored=1 visual=unverified\n";
      while (*failed != '\0')
        {
          up_putc(*failed++);
        }
    }
#endif

#if defined(CONFIG_RASPI4B_PM) && !defined(CONFIG_RASPI4B_UART_IRQ_SELFTEST)
  ret = raspi4b_pm_initialize();
  if (ret < 0)
    {
      raspi4b_console_error("initialize PM watchdog/power", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_CAMERA_CAPTURE_BOOT
  ret = raspi4b_camera_capture_service_start(
    &g_camera_capture_service, &g_camera_capture_config);
  if (ret < 0)
    {
      raspi4b_console_error("register /dev/camera0", ret);
      const char *failed =
        "CAMERA0 REGISTER FAIL state=unknown_or_retained "
        "recovery=reboot-required visual=unverified\n";
      while (*failed != '\0')
        {
          up_putc(*failed++);
        }
    }
  else
    {
      const char *registered =
        "CAMERA0 REGISTERED /dev/camera0 frames=2 stream=explicit "
        "visual=unverified\n";
      while (*registered != '\0')
        {
          up_putc(*registered++);
        }
    }
#endif

#if defined(CONFIG_RASPI4B_V3D) && \
    !defined(CONFIG_RASPI4B_V3D_DEVICE_SELFTEST) && \
    !defined(CONFIG_RASPI4B_V3D_IRQ_SELFTEST) && \
    !defined(CONFIG_RASPI4B_V3D_MMU_SELFTEST) && \
    !defined(CONFIG_RASPI4B_V3D_QUEUE_SELFTEST)
  ret = raspi4b_v3d_initialize();
  if (ret < 0)
    {
      raspi4b_console_error("probe V3D identity", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_SD_DMA_SELFTEST
  ret = raspi4b_sd_register();
  if (ret < 0)
    {
      raspi4b_console_error("initialize SD DMA test", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_RNG200
  ret = raspi4b_rng200_register();
  if (ret < 0)
    {
      raspi4b_console_error("register /dev/hwrng0", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_RNG200_RANDOM_BOOT
  ret = raspi4b_rng200_random_initialize(&g_rng200_random, fdt_get(),
                                         fdt_get_size());
  if (ret == 0)
    {
      ret = raspi4b_rng200_random_register(&g_rng200_random);
    }
  if (ret < 0)
    {
      int cleanup = g_rng200_random.identity != NULL ?
        raspi4b_rng200_random_recover_close(&g_rng200_random) : 0;
      raspi4b_console_error("seed/register /dev/random", ret);
      if (cleanup < 0)
        {
          raspi4b_console_error("recover RNG200 random initialization",
                                cleanup);
        }
    }
#endif

#ifdef CONFIG_RASPI4B_THERMAL
  ret = raspi4b_thermal_register();
  if (ret < 0)
    {
      raspi4b_console_error("register /dev/thermal0", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_THERMAL_GUARD_BOOT
  ret = raspi4b_thermal_service_start();
  if (ret < 0)
    {
      raspi4b_console_error("start thermal guard", ret);
    }
#endif

#ifdef CONFIG_RASPI4B_THERMAL_FREQUENCY_BOOT
  ret = raspi4b_thermal_frequency_boot_start();
  if (ret < 0)
    {
      raspi4b_console_error("start thermal frequency policy", ret);
    }
#endif
}
