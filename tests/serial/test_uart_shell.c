/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/serial/pl011_uart_dev.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/serial/tioctl.h"
#include "sinxos/libs/shell.h"
#include "sinxos/termios.h"
#include "raspi4b_uart_shell.h"

static char g_path[32];
static unsigned int g_opens;
static unsigned int g_closes;
static unsigned int g_restores;
static unsigned int g_configs;
static unsigned int g_reads;
static unsigned int g_writes;
static int g_ioctl_error;
static int g_read_error;
static int g_write_error;
static struct pl011_uart_dev_status_s g_status;
static struct termios g_termios;
static char g_output[1024];
static size_t g_output_length;

int file_open(struct file *file, const char *path, int flags, ...)
{
  assert(file != NULL && flags == O_RDWR);
  g_opens++;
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
  va_start(args, command);
  argument = va_arg(args, void *);
  va_end(args);
  if (command == TCGETS)
    {
      if (argument != NULL)
        {
          memcpy(argument, &g_termios, sizeof(g_termios));
        }
      return 0;
    }
  if (command == TCSETS)
    {
      g_configs++;
      return g_ioctl_error;
    }
  if (command == PL011_UARTIOC_STATUS)
    {
      g_status = (struct pl011_uart_dev_status_s)
        {
          115200u, 1000u, 0u, 1u, 0u, 1u, { 0 }
        };
      return 0;
    }
  if (command == PL011_UARTIOC_RESTORE)
    {
      g_restores++;
      return g_ioctl_error;
    }
  if (command == TIOCMSET)
    {
      int value = argument != NULL ? *(int *)argument : 0;
      (void)value;
      return 0;
    }
  if (command == TIOCMGET)
    {
      *(int *)argument = TIOCM_CTS;
      return 0;
    }
  if (command == TIOCMIWAIT)
    {
      assert(argument == (void *)(uintptr_t)TIOCM_CTS);
      return g_ioctl_error;
    }
  if (command == TIOCGICOUNT)
    {
      struct serial_icounter_struct *counters =
        (struct serial_icounter_struct *)argument;
      memset(counters, 0, sizeof(*counters));
      counters->cts = 3;
      counters->rx = 4;
      counters->tx = 5;
      counters->frame = 6;
      counters->overrun = 7;
      counters->parity = 8;
      counters->brk = 9;
      counters->buf_overrun = 10;
      return g_ioctl_error;
    }
  if (command == PL011_UARTIOC_RX_ERRORS)
    {
      *(uint32_t *)argument = PL011_RX_ERROR_FRAME |
                              PL011_RX_ERROR_PARITY |
                              PL011_RX_ERROR_BREAK |
                              PL011_RX_ERROR_OVERRUN;
      return g_ioctl_error;
    }
  return 0;
}

ssize_t file_read(struct file *file, void *buffer, size_t count)
{
  assert(file != NULL && file->opened);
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
  assert(file != NULL && file->opened);
  (void)buffer;
  g_writes++;
  if (g_write_error < 0)
    {
      return g_write_error;
    }
  return (ssize_t)count;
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
  char *argv[10];
  int argc = 0;
  char *cursor;
  struct sinxos_shell_io_s io = {0};

  strncpy(copy, line, sizeof(copy) - 1u);
  copy[sizeof(copy) - 1u] = '\0';
  cursor = copy;
  while (*cursor != '\0' && argc < 10)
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
  return g_raspi4b_uart_command.handler(&io, argc, argv);
}

int main(void)
{
  assert(strcmp(g_raspi4b_uart_command.name, "uart") == 0);
  assert(run("uart config 115200 8 0 1 0 1000") == -EBUSY);
  assert(run("uart open 1") == -EINVAL);
  assert(run("uart open 2") == 0 && g_opens == 1u &&
         strcmp(g_path, "/dev/ttyS2") == 0);
  assert(run("uart status") == 0 &&
         strstr(g_output, "port=2") != NULL);
  assert(run("uart config 115200 8 0 1 0 1000") == 0 &&
         g_configs == 1u && g_termios.c_speed == 0u);
  assert(run("uart write 010203") == 0 && g_writes == 1u);
  assert(run("uart write abc") == -EINVAL && g_writes == 1u);
  assert(run("uart read 3") == 0 && g_reads == 1u &&
         strstr(g_output, "data=5a5a5a") != NULL);
  assert(run("uart read 129") == -EINVAL && g_reads == 1u);
  assert(run("uart flush") == 0);
  assert(run("uart break 100") == 0);
  assert(run("uart rts 1") == 0);
  assert(run("uart modem") == 0 && strstr(g_output, "cts=1") != NULL);
  assert(run("uart wait cts") == 0);
  assert(run("uart wait dtr") == -ENOTSUP);
  assert(run("uart counters") == 0 &&
         strstr(g_output, "cts=3 rx=4 tx=5") != NULL &&
         strstr(g_output, "buf_overrun=10") != NULL);
  assert(run("uart errors") == 0 &&
         strstr(g_output, "frame=1 parity=1 break=1 overrun=1") != NULL &&
         strstr(g_output, "mask=0xf") != NULL);
  g_ioctl_error = -EIO;
  assert(run("uart wait cts") == -EIO);
  g_ioctl_error = 0;
  assert(run("uart close") == 0 && g_closes == 1u && g_restores == 1u);
  assert(run("uart close") == -ENODEV);

  assert(run("uart open 5") == 0 && strcmp(g_path, "/dev/ttyS5") == 0);
  g_ioctl_error = -EIO;
  assert(run("uart counters") == -EIO);
  assert(run("uart errors") == -EIO);
  g_ioctl_error = 0;
  assert(run("uart config 0 8 0 1 0 1000") == -EINVAL);
  assert(run("uart config 115200 9 0 1 0 1000") == -EINVAL);
  assert(run("uart config 115200 8 3 1 0 1000") == -EINVAL);
  assert(run("uart break 401") == -EINVAL);
  g_read_error = -EIO;
  assert(run("uart read 1") == -EIO);
  assert(run("uart status") == 0);
  assert(run("uart recover") == 0 && g_restores == 2u);
  g_read_error = 0;
  puts("Pi 4B UART shell tests passed.");
  return 0;
}
