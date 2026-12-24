/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/fs/fs.h"
#include "sinxos/libs/i2c/i2c_master.h"
#include "sinxos/libs/shell.h"
#include "raspi4b_i2c_boot_status.h"
#include "raspi4b_i2c_shell.h"

static char g_path[32];
static unsigned int g_opens;
static unsigned int g_closes;
static unsigned int g_ioctls;
static int g_ioctl_result;
static struct i2c_msg_s g_message;
static struct i2c_msg_s g_messages[2];
static unsigned int g_message_count;
static uint8_t g_last_data[32];
static char g_output[512];
static size_t g_output_length;

int file_open(struct file *file, const char *path, int flags, ...)
{
  assert(file != NULL && flags == 3);
  g_opens++;
  strncpy(g_path, path, sizeof(g_path) - 1u);
  file->opened = true;
  return 0;
}

int file_close(struct file *file)
{
  assert(file != NULL);
  g_closes++;
  file->opened = false;
  return 0;
}

int file_ioctl(struct file *file, int command, unsigned long argument)
{
  struct i2c_transfer_s *transfer;
  assert(file != NULL && file->opened && command == I2CIOC_TRANSFER);
  g_ioctls++;
  transfer = (struct i2c_transfer_s *)(uintptr_t)argument;
  assert(transfer != NULL && transfer->msgc >= 1u &&
         transfer->msgc <= 2u && transfer->msgv != NULL);
  g_message_count = transfer->msgc;
  for (unsigned int i = 0; i < transfer->msgc; i++)
    {
      g_messages[i] = transfer->msgv[i];
    }
  g_message = *transfer->msgv;
  if (transfer->msgc == 2u && (transfer->msgv[1].flags & I2C_M_READ) != 0)
    {
      memset(g_last_data, 0, sizeof(g_last_data));
      for (unsigned int i = 0; i < (size_t)transfer->msgv[1].length; i++)
        {
          g_last_data[i] = (uint8_t)(0x80u + i);
        }
      memcpy(transfer->msgv[1].buffer, g_last_data,
             (size_t)transfer->msgv[1].length);
    }
  else if (g_message.length > 0)
    {
      memcpy(g_last_data, g_message.buffer, (size_t)g_message.length);
    }
  return g_ioctl_result;
}

int raspi4b_i2c_boot_status(struct raspi4b_i2c_boot_status_s *status)
{
  *status = (struct raspi4b_i2c_boot_status_s)
  {
    0x41u, 0, true, false
  };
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
  return g_raspi4b_i2c_command.handler(&io, argc, argv);
}

int main(void)
{
  assert(strcmp(g_raspi4b_i2c_command.name, "i2c") == 0);
  assert(run("i2c read 1") == -EBUSY);
  assert(run("i2c open 3 50 100000") == 0 && g_opens == 1u &&
         strcmp(g_path, "/dev/i2c3") == 0);
  assert(run("i2c status") == 0 &&
         strstr(g_output, "bus=3 address=0x32 frequency=100000") != NULL);
  assert(run("i2c read 0") == -EINVAL && g_ioctls == 0u);
  assert(run("i2c read 33") == -EINVAL && g_ioctls == 0u);
  g_ioctl_result = 0;
  assert(run("i2c read 2") == 0 && g_ioctls == 1u &&
         g_message.addr == 0x32u && g_message.frequency == 100000u &&
         (g_message.flags & I2C_M_READ) != 0u &&
         g_message.length == 2u);
  assert(run("i2c write 010203") == 0 && g_ioctls == 2u &&
         g_message.length == 3u && g_last_data[0] == 1u &&
         g_last_data[2] == 3u);
  assert(run("i2c write abc") == -EINVAL && g_ioctls == 2u);
  assert(run("i2c xfer 0102 2") == 0 && g_ioctls == 3u &&
         g_message_count == 2u &&
         (g_messages[0].flags & I2C_M_NOSTOP) != 0u &&
         g_messages[0].length == 2u &&
         (g_messages[1].flags & I2C_M_READ) != 0u &&
         g_messages[1].length == 2u &&
         g_last_data[0] == 0x80u && g_last_data[1] == 0x81u);
  assert(run("i2c xfer 01 0") == -EINVAL && g_ioctls == 3u);
  assert(run("i2c xfer 01 33") == -EINVAL && g_ioctls == 3u);
  assert(run("i2c xfer 0 1") == -EINVAL && g_ioctls == 3u);
  g_ioctl_result = -EIO;
  assert(run("i2c xfer 0102 1") == -EIO && g_ioctls == 4u);
  g_ioctl_result = 0;
  assert(run("i2c open 3 50 100000") == -EBUSY);
  assert(run("i2c close") == 0 && g_closes == 1u);
  assert(run("i2c close") == -EBUSY);
  assert(run("i2c open 7 50 100000") == -EINVAL);
  assert(run("i2c open 3 128 100000") == -EINVAL);
  assert(run("i2c open 3 50 1000") == -EINVAL);
  assert(run("i2c open 3 50 400001") == -EINVAL);

  g_ioctl_result = -EIO;
  assert(run("i2c open 3 50 100000") == 0);
  assert(run("i2c read 1") == -EIO && g_ioctls == 5u);
  assert(run("i2c status") == 0 &&
         strstr(g_output, "last_error=-5") != NULL);
  assert(run("i2c close") == 0);
  puts("Pi 4B I2C shell tests passed.");
  return 0;
}
