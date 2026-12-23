/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_capture_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/crc32.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "drivers/media/bcm2835_camera_capture_dev.h"
#include "raspi4b_camera_capture_service.h"
#include "raspi4b_camera_capture_shell.h"

static struct raspi4b_camera_capture_service_s g_camera;
static struct file g_file;
static struct bcm2835_camera_capture_dev_status_s g_status;
static uint32_t g_crc32;
static uint32_t g_nonzero_bytes;
static int g_last_error;
static bool g_opened;
static bool g_fault;

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[128];
  const char *label = action != NULL && strlen(action) <= 24u ? action :
                      "invalid";
  int length = snprintf(text, sizeof(text), "CAMERA %s error=%d\n",
                        label, ret);

  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int read_status(void)
{
  int ret = file_ioctl(&g_file, BCM2835_CAMERA_CAPTURE_IOCTL_STATUS,
                       (unsigned long)(uintptr_t)&g_status);
  if (ret < 0)
    {
      g_last_error = ret;
    }
  else
    {
      g_last_error = g_status.last_error;
      g_fault = g_status.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT;
    }
  return ret;
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  char text[192];
  int length;

  if (!g_opened)
    {
      length = snprintf(text, sizeof(text),
                        "CAMERA open=0 fault=%u last_error=%d error=0\n",
                        g_fault ? 1u : 0u, g_last_error);
    }
  else
    {
      int ret = read_status();
      if (ret < 0)
        {
          return reply(io, "status", ret);
        }
      length = snprintf(text, sizeof(text),
                        "CAMERA open=1 state=%lu size=%lu offset=%lu "
                        "opens=%lu crc=%08lx nonzero=%lu fault=%u "
                        "last_error=%d error=0\n",
                        (unsigned long)g_status.state,
                        (unsigned long)g_status.size_bytes,
                        (unsigned long)g_status.offset,
                        (unsigned long)g_status.opens,
                        (unsigned long)g_crc32,
                        (unsigned long)g_nonzero_bytes,
                        g_fault ? 1u : 0u, g_last_error);
    }
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return -EOVERFLOW;
}

static int open_command(const struct sinxos_shell_io_s *io)
{
  struct raspi4b_camera_capture_service_config_s config;
  int ret;

  if (g_opened)
    {
      return reply(io, "open", -EBUSY);
    }
  memset(&config, 0, sizeof(config));
  config.parent_minimum_hz =
    RASPI4B_CAMERA_CAPTURE_SERVICE_PARENT_MIN_HZ;
  config.parent_maximum_hz =
    RASPI4B_CAMERA_CAPTURE_SERVICE_PARENT_MAX_HZ;
  config.csi_index = RASPI4B_CAMERA_CAPTURE_SERVICE_CSI_AUTO;
  config.frame_count = RASPI4B_CAMERA_CAPTURE_SERVICE_DEFAULT_FRAMES;
  config.path = "/dev/camera0";
  memset(&g_camera, 0, sizeof(g_camera));
  ret = raspi4b_camera_capture_service_start(&g_camera, &config);
  if (ret < 0)
    {
      g_last_error = ret;
      g_fault = g_camera.identity != NULL;
      return reply(io, "open", ret);
    }
  memset(&g_file, 0, sizeof(g_file));
  ret = file_open(&g_file, "/dev/camera0", O_RDONLY);
  if (ret < 0)
    {
      int cleanup = raspi4b_camera_capture_service_close(&g_camera);
      g_last_error = cleanup < 0 ? cleanup : ret;
      g_fault = g_camera.identity != NULL;
      return reply(io, "open", ret);
    }
  g_opened = true;
  g_fault = false;
  g_last_error = 0;
  g_crc32 = 0;
  g_nonzero_bytes = 0;
  memset(&g_status, 0, sizeof(g_status));
  return reply(io, "open", 0);
}

static int close_session(bool recover)
{
  int first = 0;
  int ret;

  if (g_opened)
    {
      ret = file_close(&g_file);
      if (ret < 0)
        {
          first = ret;
        }
      else
        {
          g_opened = false;
        }
    }
  if (g_camera.identity != NULL)
    {
      ret = recover ?
            raspi4b_camera_capture_service_recover_close(&g_camera) :
            raspi4b_camera_capture_service_close(&g_camera);
      if (ret < 0)
        {
          first = first < 0 ? first : ret;
        }
    }
  if (first == 0)
    {
      g_fault = false;
      g_last_error = 0;
    }
  else
    {
      g_fault = true;
      g_last_error = first;
    }
  return first;
}

static int close_command(const struct sinxos_shell_io_s *io)
{
  if (!g_opened && g_camera.identity == NULL)
    {
      return reply(io, "close", -ENODEV);
    }
  return reply(io, "close", close_session(false));
}

static int recover_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_opened && g_camera.identity == NULL)
    {
      return reply(io, "recover", 0);
    }
  if (g_opened)
    {
      ret = file_ioctl(&g_file, BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER, 0);
      if (ret < 0)
        {
          g_last_error = ret;
          g_fault = true;
          return reply(io, "recover", ret);
        }
    }
  ret = close_session(true);
  return reply(io, "recover", ret);
}

static int capture_command(const struct sinxos_shell_io_s *io)
{
  uint8_t buffer[256];
  uint32_t crc = 0u;
  uint32_t total = 0u;
  uint32_t nonzero = 0u;
  char text[160];
  int length;
  int ret;

  if (!g_opened)
    {
      return reply(io, "capture", -EBUSY);
    }
  for (;;)
    {
      ret = file_read(&g_file, (char *)buffer, sizeof(buffer));
      if (ret < 0)
        {
          g_fault = true;
          g_last_error = ret;
          return reply(io, "capture", ret);
        }
      if (ret == 0)
        {
          break;
        }
      crc = crc32part(buffer, (size_t)ret, crc);
      for (int i = 0; i < ret; i++)
        {
          if (buffer[i] != 0u)
            {
              nonzero++;
            }
        }
      total += (uint32_t)ret;
    }
  if ((ret = read_status()) < 0)
    {
      return reply(io, "capture", ret);
    }
  g_crc32 = crc;
  g_nonzero_bytes = nonzero;
  g_fault = false;
  g_last_error = 0;
  length = snprintf(text, sizeof(text),
                    "CAMERA capture bytes=%lu size=%lu crc=%08lx "
                    "nonzero=%lu error=0\n",
                    (unsigned long)total,
                    (unsigned long)g_status.size_bytes,
                    (unsigned long)crc, (unsigned long)nonzero);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return -EOVERFLOW;
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argv == NULL || argc < 2)
    {
      return -EINVAL;
    }
  if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
      return status_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "open") == 0)
    {
      return open_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "capture") == 0)
    {
      return capture_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return close_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "recover") == 0)
    {
      return recover_command(io);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_camera_command =
{
  "camera",
  "Control an explicit Raspberry Pi 4B camera capture session",
  "camera status|open|capture|close|recover",
  "open initializes the current camera overlay, supplies, I2C sensor and "
  "Unicam workspace without starting a frame. capture drains exactly one "
  "complete frame in 256-byte increments and reports length, CRC32 and "
  "nonzero-byte count; the first read starts streaming. close stops capture "
  "before releasing camera hardware. No scan, automatic retry or boot access "
  "is performed.",
  command
};
