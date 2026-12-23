/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/spi/spi_transfer.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_spi_boot_status.h"
#include "raspi4b_spi_shell.h"

#define SPI_SHELL_MAX_FRAME 32u
#define SPI_SHELL_MIN_FREQUENCY 1000u
#define SPI_SHELL_MAX_FREQUENCY 125000000u

static struct file g_file;
static unsigned int g_bus;
static unsigned int g_cs;
static unsigned int g_mode;
static uint32_t g_frequency;
static int g_last_error;
static bool g_open;

static int parse_u32(const char *text, uint32_t *value)
{
  uint32_t result = 0u;

  if (text == NULL || *text == '\0' || value == NULL)
    {
      return -EINVAL;
    }
  for (const char *p = text; *p != '\0'; p++)
    {
      uint32_t digit;
      if (*p < '0' || *p > '9')
        {
          return -EINVAL;
        }
      digit = (uint32_t)(*p - '0');
      if (result > (UINT32_MAX - digit) / 10u)
        {
          return -ERANGE;
        }
      result = result * 10u + digit;
    }
  *value = result;
  return 0;
}

static int parse_hex(const char *text, uint8_t *output, size_t *length)
{
  size_t count = 0u;
  unsigned int value = 0u;

  if (text == NULL || output == NULL || length == NULL)
    {
      return -EINVAL;
    }
  while (*text != '\0')
    {
      unsigned int digit;
      char c = *text++;
      if (c >= '0' && c <= '9')
        {
          digit = (unsigned int)(c - '0');
        }
      else if (c >= 'a' && c <= 'f')
        {
          digit = (unsigned int)(c - 'a' + 10);
        }
      else if (c >= 'A' && c <= 'F')
        {
          digit = (unsigned int)(c - 'A' + 10);
        }
      else
        {
          return -EINVAL;
        }
      if ((count & 1u) == 0u)
        {
          value = digit;
        }
      else
        {
          if (count / 2u >= SPI_SHELL_MAX_FRAME)
            {
              return -E2BIG;
            }
          output[count / 2u] = (uint8_t)((value << 4u) | digit);
        }
      count++;
    }
  if (count == 0u || (count & 1u) != 0u)
    {
      return -EINVAL;
    }
  *length = count / 2u;
  return 0;
}

static bool supported_bus(uint32_t bus)
{
  return bus <= 6u && bus != 2u;
}

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[128];
  const char *label = action != NULL && strlen(action) <= 24u ? action :
                      "invalid";
  int length = snprintf(text, sizeof(text), "SPI %s error=%d\n", label, ret);

  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  struct raspi4b_spi_boot_status_s status;
  int ret = raspi4b_spi_boot_status(&status);
  char text[160];
  int length;

  if (ret == -ENODEV)
    {
      const char idle[] = "SPI boot=0 open=0 error=0\n";
      io->write(io->arg, idle, sizeof(idle) - 1u);
      return 0;
    }
  if (ret < 0)
    {
      return reply(io, "status", ret);
    }
  length = snprintf(text, sizeof(text),
                    "SPI boot=1 buses=0x%02x ready=%u fault=%u open=%u "
                    "bus=%u cs=%u mode=%u frequency=%lu last_error=%d "
                    "error=0\n",
                    status.buses, status.ready ? 1u : 0u,
                    status.fault ? 1u : 0u, g_open ? 1u : 0u, g_bus, g_cs,
                    g_mode, (unsigned long)g_frequency, g_last_error);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return -EOVERFLOW;
}

static int open_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint32_t bus;
  uint32_t cs;
  uint32_t mode;
  uint32_t frequency;
  char path[16];
  int length;
  int ret;

  if (argc != 6)
    {
      return reply(io, "usage", -EINVAL);
    }
  ret = parse_u32(argv[2], &bus);
  if (ret == 0)
    {
      ret = parse_u32(argv[3], &cs);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[4], &mode);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[5], &frequency);
    }
  if (ret < 0)
    {
      return reply(io, "open", ret);
    }
  if (g_open || !supported_bus(bus) || cs > 1u || mode > 3u ||
      frequency < SPI_SHELL_MIN_FREQUENCY ||
      frequency > SPI_SHELL_MAX_FREQUENCY)
    {
      return reply(io, "open", g_open ? -EBUSY : -EINVAL);
    }
  length = snprintf(path, sizeof(path), "/dev/spi%u", (unsigned int)bus);
  if (length <= 0 || (size_t)length >= sizeof(path))
    {
      return reply(io, "open", -EOVERFLOW);
    }
  memset(&g_file, 0, sizeof(g_file));
  ret = file_open(&g_file, path, O_RDWR);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "open", ret);
    }
  g_bus = bus;
  g_cs = cs;
  g_mode = mode;
  g_frequency = frequency;
  g_open = true;
  g_last_error = 0;
  return reply(io, "open", 0);
}

static int transfer(uint8_t *tx, uint8_t *rx, size_t length)
{
  struct spi_trans_s descriptor;
  struct spi_sequence_s sequence;
  int ret;

  memset(&descriptor, 0, sizeof(descriptor));
  descriptor.txbuffer = tx;
  descriptor.rxbuffer = rx;
  descriptor.nwords = length;
  descriptor.deselect = true;
  memset(&sequence, 0, sizeof(sequence));
  sequence.dev = SPIDEV_USER((g_bus << 1u) | g_cs);
  sequence.mode = (uint8_t)g_mode;
  sequence.nbits = 8u;
  sequence.ntrans = 1u;
  sequence.frequency = g_frequency;
  sequence.trans = &descriptor;
  ret = file_ioctl(&g_file, SPIIOC_TRANSFER,
                   (unsigned long)(uintptr_t)&sequence);
  if (ret > 0)
    {
      ret = -EIO;
    }
  return ret;
}

static int read_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint8_t buffer[SPI_SHELL_MAX_FRAME];
  uint32_t count;
  char text[128];
  size_t used;
  int ret;

  if (argc != 3 || !g_open)
    {
      return reply(io, "read", !g_open ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &count);
  if (ret < 0 || count == 0u || count > SPI_SHELL_MAX_FRAME)
    {
      return reply(io, "read", ret < 0 ? ret : -EINVAL);
    }
  memset(buffer, 0, sizeof(buffer));
  ret = transfer(NULL, buffer, count);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "read", ret);
    }
  used = (size_t)snprintf(text, sizeof(text), "SPI read len=%u data=",
                          (unsigned int)count);
  for (uint32_t i = 0u; i < count && used + 3u < sizeof(text); i++)
    {
      used += (size_t)snprintf(text + used, sizeof(text) - used, "%02x",
                               buffer[i]);
    }
  g_last_error = 0;
  if (used < sizeof(text))
    {
      text[used++] = '\n';
      text[used] = '\0';
      io->write(io->arg, text, used);
      return 0;
    }
  return -EOVERFLOW;
}

static int send_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[], bool receive)
{
  uint8_t tx[SPI_SHELL_MAX_FRAME];
  uint8_t rx[SPI_SHELL_MAX_FRAME];
  size_t length;
  int ret;

  if (argc != 3 || !g_open)
    {
      return reply(io, receive ? "exchange" : "write",
                   !g_open ? -EBUSY : -EINVAL);
    }
  ret = parse_hex(argv[2], tx, &length);
  if (ret == 0)
    {
      memset(rx, 0, sizeof(rx));
      ret = transfer(tx, receive ? rx : NULL, length);
    }
  if (ret == 0)
    {
      g_last_error = 0;
      if (!receive)
        {
          return reply(io, "write", 0);
        }
      char text[128];
      size_t used = (size_t)snprintf(text, sizeof(text),
                                     "SPI exchange len=%u data=",
                                     (unsigned int)length);
      for (size_t i = 0u; i < length && used + 3u < sizeof(text); i++)
        {
          used += (size_t)snprintf(text + used, sizeof(text) - used, "%02x",
                                   rx[i]);
        }
      if (used < sizeof(text))
        {
          text[used++] = '\n';
          text[used] = '\0';
          io->write(io->arg, text, used);
          return 0;
        }
      return -EOVERFLOW;
    }
  g_last_error = ret;
  return reply(io, receive ? "exchange" : "write", ret);
}

static int write_command(const struct sinxos_shell_io_s *io, int argc,
                         char *argv[])
{
  return send_command(io, argc, argv, false);
}

static int exchange_command(const struct sinxos_shell_io_s *io, int argc,
                            char *argv[])
{
  return send_command(io, argc, argv, true);
}

static int close_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_open)
    {
      return reply(io, "close", -EBUSY);
    }
  ret = file_close(&g_file);
  if (ret == 0)
    {
      g_open = false;
      g_last_error = 0;
    }
  else
    {
      g_last_error = ret;
    }
  return reply(io, "close", ret);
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
  if (strcmp(argv[1], "open") == 0)
    {
      return open_command(io, argc, argv);
    }
  if (strcmp(argv[1], "read") == 0)
    {
      return read_command(io, argc, argv);
    }
  if (strcmp(argv[1], "write") == 0)
    {
      return write_command(io, argc, argv);
    }
  if (strcmp(argv[1], "exchange") == 0)
    {
      return exchange_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return close_command(io);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_spi_command =
{
  "spi",
  "Control an explicit Raspberry Pi 4B normal SPI character device",
  "spi status|open bus cs mode frequency|read count|write HEX|"
  "exchange HEX|close",
  "open selects one already-registered normal /dev/spi0/3/4/5/6 node, "
  "native CS0/1, MODE0..3 and 1 kHz..125 MHz. Each read, write or exchange "
  "performs one bounded 1..32 byte, 8-bit SPIIOC_TRANSFER after final "
  "validation with the final descriptor deselected; no scan, reset, retry "
  "or boot access is performed.",
  command
};
