/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/i2s/bcm2835_i2s_dev.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/shell.h"
#include "raspi4b_i2s_audio.h"
#include "raspi4b_i2s_shell.h"

static char g_path[32];
static unsigned int g_opens;
static unsigned int g_closes;
static unsigned int g_starts;
static unsigned int g_service_closes;
static unsigned int g_service_recovers;
static unsigned int g_set_formats;
static unsigned int g_restores;
static unsigned int g_ioctls;
static unsigned int g_reads;
static unsigned int g_writes;
static int g_open_error;
static int g_ioctl_error;
static int g_ioctl_restore_error;
static int g_read_error;
static int g_write_error;
static struct bcm2835_i2s_dev_format_s g_format;
static struct bcm2835_i2s_dev_status_s g_status;
static char g_output[2048];
static size_t g_output_length;

int file_open(struct file *file, const char *path, int flags, ...)
{
  assert(file != NULL && flags == O_RDWR);
  g_opens++;
  if (g_open_error < 0)
    {
      return g_open_error;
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

int file_ioctl(struct file *file, int command, ...)
{
  va_list args;
  void *argument;

  assert(file != NULL && file->opened);
  g_ioctls++;
  va_start(args, command);
  argument = va_arg(args, void *);
  va_end(args);
  if (command == BCM2835_I2SIOC_SET_FORMAT)
    {
      g_format = *(struct bcm2835_i2s_dev_format_s *)argument;
      g_set_formats++;
      if (g_ioctl_error < 0)
        {
          return g_ioctl_error;
        }
      g_status.sample_rate_hz = g_format.sample_rate_hz;
      g_status.timeout_us = g_format.timeout_us;
      g_status.data_bits = g_format.data_bits;
      g_status.direction = g_format.direction;
      g_status.configured = 1u;
      return 0;
    }
  if (command == BCM2835_I2SIOC_STATUS)
    {
      *(struct bcm2835_i2s_dev_status_s *)argument = g_status;
      return 0;
    }
  if (command == BCM2835_I2SIOC_RESTORE)
    {
      if (g_ioctl_restore_error < 0)
        {
          return g_ioctl_restore_error;
        }
      g_restores++;
      return 0;
    }
  return -EINVAL;
}

ssize_t file_read(struct file *file, void *buffer, size_t count)
{
  assert(file != NULL && file->opened && g_status.direction == I2S_TEST_RX);
  g_reads++;
  if (g_read_error < 0)
    {
      return g_read_error;
    }
  memset(buffer, 0x5a, count);
  return (ssize_t)count;
}

ssize_t file_write(struct file *file, const void *buffer, size_t count)
{
  assert(file != NULL && file->opened && g_status.direction == I2S_TEST_TX);
  (void)buffer;
  g_writes++;
  if (g_write_error < 0)
    {
      return g_write_error;
    }
  return (ssize_t)count;
}

int raspi4b_i2s_audio_initialize(struct raspi4b_i2s_audio_s *audio,
                                 unsigned int source)
{
  assert(audio != NULL && (source == 1u || source == 6u));
  g_starts++;
  audio->ready = 1;
  if (g_open_error == -EIO)
    {
      return -EIO;
    }
  return 0;
}

int raspi4b_i2s_audio_close(struct raspi4b_i2s_audio_s *audio)
{
  assert(audio != NULL && audio->ready);
  g_service_closes++;
  memset(audio, 0, sizeof(*audio));
  return 0;
}

int raspi4b_i2s_audio_recover_close(struct raspi4b_i2s_audio_s *audio)
{
  assert(audio != NULL && audio->ready);
  g_service_recovers++;
  memset(audio, 0, sizeof(*audio));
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
  char copy[160];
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
  return g_raspi4b_i2s_command.handler(&io, argc, argv);
}

int main(void)
{
  memset(&g_status, 0, sizeof(g_status));
  assert(strcmp(g_raspi4b_i2s_command.name, "i2s") == 0);
  assert(run("i2s format 48000 16 0 1000") == -EBUSY);
  assert(run("i2s open 7") == -EINVAL);
  assert(run("i2s open 1") == 0 && g_starts == 1u &&
         strcmp(g_path, "/dev/i2s0") == 0);
  assert(run("i2s status") == 0 && strstr(g_output, "configured=0") != NULL);
  assert(run("i2s format 0 16 1 1000") == -EINVAL);
  assert(run("i2s format 7999 16 0 1000") == -EINVAL);
  assert(run("i2s format 384001 16 0 1000") == -EINVAL);
  assert(run("i2s format 48000 0 1 1000") == -EINVAL);
  assert(run("i2s format 48000 8 0 1000") == -EINVAL);
  assert(run("i2s format 48000 16 3 1000") == -EINVAL);
  assert(run("i2s format 48000 16 0 0") == -EINVAL);
  assert(run("i2s format 48000 16 0 1001000") == -EINVAL);
  assert(g_set_formats == 0u);
  assert(run("i2s format 48000 16 1 1000") == 0 &&
         g_set_formats == 1u);
  assert(run("i2s write 01020304") == 0 && g_writes == 1u);
  assert(run("i2s write 010203") == -EINVAL && g_writes == 1u);
  assert(run("i2s format 44100 24 2 500") == 0 &&
         g_set_formats == 2u);
  assert(run("i2s read 4") == 0 && g_reads == 1u &&
         strstr(g_output, "data=5a5a5a5a") != NULL);
  assert(run("i2s read 2") == -EINVAL && g_reads == 1u);
  assert(run("i2s status") == 0 &&
         strstr(g_output, "direction=2") != NULL);
  assert(run("i2s restore") == 0 && g_restores == 1u);
  assert(run("i2s close") == 0 && g_closes == 1u &&
         g_restores == 2u &&
         g_service_closes == 1u);
  assert(run("i2s close") == -ENODEV);

  assert(run("i2s open 6") == 0 && g_starts == 2u);
  g_write_error = -EIO;
  assert(run("i2s format 48000 16 1 1000") == 0);
  assert(run("i2s write 01020304") == -EIO && g_writes == 2u);
  g_status.fault = 1u;
  g_write_error = 0;
  assert(run("i2s status") == 0 && strstr(g_output, "fault=1") != NULL);
  assert(run("i2s recover") == 0 && g_service_recovers == 1u);
  puts("Pi 4B I2S shell tests passed.");
  return 0;
}
