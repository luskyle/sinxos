/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/fs/fs.h"
#include "sinxos/libs/spi/spi_transfer.h"
#include "sinxos/libs/shell.h"
#include "raspi4b_spi_boot_status.h"
#include "raspi4b_spi_shell.h"

static char g_path[32];
static unsigned int g_opens;
static unsigned int g_closes;
static unsigned int g_ioctls;
static int g_ioctl_result;
static struct spi_sequence_s g_sequence;
static struct spi_trans_s g_transfer;
static uint8_t g_tx[32];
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
  const struct spi_sequence_s *sequence;

  assert(file != NULL && file->opened && command == SPIIOC_TRANSFER);
  g_ioctls++;
  sequence = (const struct spi_sequence_s *)(uintptr_t)argument;
  assert(sequence != NULL && sequence->ntrans == 1u &&
         sequence->nbits == 8u && sequence->trans != NULL);
  g_sequence = *sequence;
  g_transfer = *sequence->trans;
  g_sequence.trans = &g_transfer;
  assert(g_sequence.ntrans == 1u && g_sequence.nbits == 8u &&
         g_transfer.deselect);
  if (g_ioctl_result != 0)
    {
      return g_ioctl_result;
    }
  if (g_transfer.txbuffer != NULL)
    {
      memcpy(g_tx, g_transfer.txbuffer, g_transfer.nwords);
    }
  if (g_transfer.rxbuffer != NULL)
    {
      memset(g_transfer.rxbuffer, 0xa5, g_transfer.nwords);
    }
  return 0;
}

int raspi4b_spi_boot_status(struct raspi4b_spi_boot_status_s *status)
{
  *status = (struct raspi4b_spi_boot_status_s)
  {
    0x59u, 0, true, false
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
  return g_raspi4b_spi_command.handler(&io, argc, argv);
}

int main(void)
{
  assert(strcmp(g_raspi4b_spi_command.name, "spi") == 0);
  assert(run("spi read 1") == -EBUSY);
  assert(run("spi open 3 1 2 1000000") == 0 && g_opens == 1u &&
         strcmp(g_path, "/dev/spi3") == 0);
  assert(run("spi status") == 0 &&
         strstr(g_output, "bus=3 cs=1 mode=2 frequency=1000000") != NULL);
  assert(run("spi read 0") == -EINVAL && g_ioctls == 0u);
  assert(run("spi read 33") == -EINVAL && g_ioctls == 0u);
  assert(run("spi read 2") == 0 && g_ioctls == 1u &&
         g_sequence.dev == SPIDEV_USER(7u) && g_sequence.mode == 2u &&
         g_sequence.frequency == 1000000u && g_transfer.nwords == 2u &&
         g_transfer.txbuffer == NULL && g_transfer.rxbuffer != NULL);
  assert(run("spi write 010203") == 0 && g_ioctls == 2u &&
         g_transfer.nwords == 3u && g_tx[0] == 1u && g_tx[2] == 3u &&
         g_transfer.rxbuffer == NULL);
  assert(run("spi exchange a1b2") == 0 && g_ioctls == 3u &&
         g_transfer.nwords == 2u && g_tx[0] == 0xa1u &&
         strstr(g_output, "data=a5a5") != NULL);
  assert(run("spi write abc") == -EINVAL && g_ioctls == 3u);
  assert(run("spi open 3 1 2 1000000") == -EBUSY);
  assert(run("spi close") == 0 && g_closes == 1u);
  assert(run("spi close") == -EBUSY);
  assert(run("spi open 2 0 0 1000000") == -EINVAL);
  assert(run("spi open 7 0 0 1000000") == -EINVAL);
  assert(run("spi open 3 2 0 1000000") == -EINVAL);
  assert(run("spi open 3 0 4 1000000") == -EINVAL);
  assert(run("spi open 3 0 0 999") == -EINVAL);
  assert(run("spi open 3 0 0 125000001") == -EINVAL);

  g_ioctl_result = -EIO;
  assert(run("spi open 3 0 0 1000000") == 0);
  assert(run("spi read 1") == -EIO && g_ioctls == 4u);
  assert(run("spi status") == 0 &&
         strstr(g_output, "last_error=-5") != NULL);
  assert(run("spi close") == 0);
  puts("Pi 4B SPI shell tests passed.");
  return 0;
}
