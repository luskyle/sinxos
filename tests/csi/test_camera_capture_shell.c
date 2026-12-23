/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2835_camera_capture_dev.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/crc32.h"
#include "sinxos/libs/shell.h"
#include "raspi4b_camera_capture_service.h"
#include "raspi4b_camera_capture_shell.h"

static char g_path[32];
static unsigned int g_opens;
static unsigned int g_closes;
static unsigned int g_starts;
static unsigned int g_service_closes;
static unsigned int g_recovers;
static unsigned int g_service_recovers;
static unsigned int g_reads;
static unsigned int g_ioctls;
static int g_open_result;
static int g_read_result;
static int g_ioctl_result;
static struct bcm2835_camera_capture_dev_status_s g_status;
static const uint8_t g_frame[] = {0, 1, 2, 0, 4, 5};
static unsigned int g_offset;
static char g_output[512];
static size_t g_output_length;

uint32_t crc32part(const uint8_t *src, size_t len, uint32_t value)
{
  for (size_t i = 0u; i < len; i++)
    {
      value ^= src[i];
      for (unsigned int bit = 0u; bit < 8u; bit++)
        {
          value = (value & 1u) != 0u ?
                  (value >> 1u) ^ 0xedb88320u : value >> 1u;
        }
    }
  return value;
}

int file_open(struct file *file, const char *path, int flags, ...)
{
  assert(file != NULL && flags == O_RDONLY);
  g_opens++;
  if (g_open_result < 0)
    {
      return g_open_result;
    }
  strncpy(g_path, path, sizeof(g_path) - 1u);
  file->opened = true;
  return 0;
}

int file_close(struct file *file)
{
  assert(file != NULL && file->opened);
  g_closes++;
  file->opened = false;
  return 0;
}

ssize_t file_read(struct file *file, void *buffer, size_t length)
{
  size_t remaining;
  size_t count;

  assert(file != NULL && file->opened);
  g_reads++;
  if (g_read_result < 0)
    {
      return g_read_result;
    }
  if (g_offset == sizeof(g_frame))
    {
      return 0;
    }
  remaining = sizeof(g_frame) - g_offset;
  count = length < remaining ? length : remaining;
  memcpy(buffer, g_frame + g_offset, count);
  g_offset += (unsigned int)count;
  return (ssize_t)count;
}

int file_ioctl(struct file *file, int command, ...)
{
  va_list args;
  struct bcm2835_camera_capture_dev_status_s *status;

  assert(file != NULL && file->opened);
  g_ioctls++;
  if (g_ioctl_result < 0)
    {
      return g_ioctl_result;
    }
  if (command == BCM2835_CAMERA_CAPTURE_IOCTL_STATUS)
    {
      va_start(args, command);
      status = va_arg(args,
                      struct bcm2835_camera_capture_dev_status_s *);
      va_end(args);
      *status = g_status;
      return 0;
    }
  if (command == BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER)
    {
      g_recovers++;
      return 0;
    }
  return -EINVAL;
}

int raspi4b_camera_capture_service_start(
  struct raspi4b_camera_capture_service_s *service,
  const struct raspi4b_camera_capture_service_config_s *config)
{
  static unsigned int calls;

  assert(service != NULL && config != NULL);
  assert(config->parent_minimum_hz ==
           RASPI4B_CAMERA_CAPTURE_SERVICE_PARENT_MIN_HZ &&
         config->parent_maximum_hz ==
           RASPI4B_CAMERA_CAPTURE_SERVICE_PARENT_MAX_HZ &&
         config->csi_index == RASPI4B_CAMERA_CAPTURE_SERVICE_CSI_AUTO &&
         config->frame_count == RASPI4B_CAMERA_CAPTURE_SERVICE_DEFAULT_FRAMES &&
         strcmp(config->path, "/dev/camera0") == 0);
  g_starts++;
  memset(service, 0, sizeof(*service));
  service->identity = service;
  service->ready = true;
  if (calls++ == 0u)
    {
      service->last_error = -EIO;
      service->fault = true;
      return -EIO;
    }
  return 0;
}

int raspi4b_camera_capture_service_close(
  struct raspi4b_camera_capture_service_s *service)
{
  assert(service != NULL && service->identity == service);
  g_service_closes++;
  memset(service, 0, sizeof(*service));
  return 0;
}

int raspi4b_camera_capture_service_recover_close(
  struct raspi4b_camera_capture_service_s *service)
{
  assert(service != NULL && service->identity == service);
  g_service_recovers++;
  memset(service, 0, sizeof(*service));
  return 0;
}

static void output(void *context, const char *data, size_t length)
{
  assert(context == g_output);
  assert(g_output_length + length < sizeof(g_output));
  memcpy(g_output + g_output_length, data, length);
  g_output_length += length;
  g_output[g_output_length] = '\0';
}

static int run(const char *line)
{
  char copy[128];
  char *argv[8];
  int argc = 0;
  char *cursor;
  struct sinxos_shell_io_s io = {0};

  strncpy(copy, line, sizeof(copy) - 1u);
  copy[sizeof(copy) - 1u] = '\0';
  cursor = copy;
  while (*cursor != '\0' && argc < 8)
    {
      while (*cursor == ' ')
        {
          cursor++;
        }
      if (*cursor == '\0')
        {
          break;
        }
      argv[argc++] = cursor;
      while (*cursor != '\0' && *cursor != ' ')
        {
          cursor++;
        }
      if (*cursor == ' ')
        {
          *cursor++ = '\0';
        }
    }
  io.arg = g_output;
  io.write = output;
  g_output_length = 0u;
  g_output[0] = '\0';
  return g_raspi4b_camera_command.handler(&io, argc, argv);
}

int main(void)
{
  struct bcm2835_camera_capture_dev_status_s status;

  memset(&status, 0, sizeof(status));
  status.state = BCM2835_CAMERA_CAPTURE_DEV_IDLE;
  status.size_bytes = sizeof(g_frame);
  status.opens = 1u;
  g_status = status;
  assert(strcmp(g_raspi4b_camera_command.name, "camera") == 0);
  assert(run("camera capture") == -EBUSY);
  assert(run("camera status") == 0 &&
         strstr(g_output, "open=0") != NULL);
  assert(run("camera open") == -EIO && g_starts == 1u &&
         run("camera status") == 0 &&
         strstr(g_output, "fault=1") != NULL);
  assert(run("camera recover") == 0 && g_service_recovers == 1u);
  assert(run("camera open") == 0 && g_opens == 1u &&
         strcmp(g_path, "/dev/camera0") == 0);
  assert(run("camera status") == 0 &&
         strstr(g_output, "state=0 size=6 offset=0 opens=1") != NULL);
  assert(run("camera capture") == 0 && g_reads == 2u &&
         strstr(g_output,
                "bytes=6 size=6 crc=836fd0b0 nonzero=4 error=0") != NULL);
  assert(run("camera capture") == 0 && g_reads == 3u &&
         strstr(g_output, "bytes=0 size=6") != NULL);
  assert(run("camera close") == 0 && g_closes == 1u &&
         g_service_closes == 1u);
  assert(run("camera close") == -ENODEV);
  assert(run("camera open") == 0);
  assert(run("camera unknown") == -EINVAL);
  assert(run("camera close") == 0);
  assert(run("camera open") == 0);
  puts("Pi 4B camera capture shell tests passed.");
  return 0;
}
