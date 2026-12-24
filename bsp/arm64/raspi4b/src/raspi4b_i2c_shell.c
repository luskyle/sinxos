/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/i2c/i2c_master.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_i2c_boot_status.h"
#include "raspi4b_i2c_shell.h"

#define I2C_SHELL_MAX_FRAME 32u

static struct file g_file;
static unsigned int g_bus;
static uint16_t g_address;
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
          if (count / 2u >= I2C_SHELL_MAX_FRAME)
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

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[128];
  const char *label = action != NULL && strlen(action) <= 24u ? action :
                      "invalid";
  int length = snprintf(text, sizeof(text), "I2C %s error=%d\n", label, ret);

  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  struct raspi4b_i2c_boot_status_s status;
  int ret = raspi4b_i2c_boot_status(&status);
  char text[128];
  int length;

  if (ret == -ENODEV)
    {
      const char idle[] = "I2C boot=0 open=0 error=0\n";
      io->write(io->arg, idle, sizeof(idle) - 1u);
      return 0;
    }
  if (ret < 0)
    {
      return reply(io, "status", ret);
    }
  length = snprintf(text, sizeof(text),
                    "I2C boot=1 buses=0x%02x ready=%u fault=%u open=%u "
                    "bus=%u address=0x%02x frequency=%lu last_error=%d "
                    "error=0\n",
                    status.buses, status.ready ? 1u : 0u,
                    status.fault ? 1u : 0u, g_open ? 1u : 0u,
                    g_bus, (unsigned int)g_address,
                    (unsigned long)g_frequency, g_last_error);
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
  uint32_t address;
  uint32_t frequency;
  char path[16];
  int length;
  int ret;

  if (argc != 5)
    {
      return reply(io, "usage", -EINVAL);
    }
  ret = parse_u32(argv[2], &bus);
  if (ret == 0)
    {
      ret = parse_u32(argv[3], &address);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[4], &frequency);
    }
  if (ret < 0)
    {
      return reply(io, "open", ret);
    }
  if (g_open || bus > 6u || address > 0x7fu ||
      frequency < 100000u || frequency > 400000u)
    {
      return reply(io, "open", g_open ? -EBUSY : -EINVAL);
    }
  length = snprintf(path, sizeof(path), "/dev/i2c%u", (unsigned int)bus);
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
  g_address = (uint16_t)address;
  g_frequency = frequency;
  g_open = true;
  g_last_error = 0;
  return reply(io, "open", 0);
}

static int transfer(uint8_t *buffer, size_t length, bool read)
{
  struct i2c_msg_s message;
  struct i2c_transfer_s transaction;
  int ret;

  memset(&message, 0, sizeof(message));
  message.frequency = g_frequency;
  message.addr = g_address;
  message.flags = read ? I2C_M_READ : 0u;
  message.buffer = buffer;
  message.length = (ssize_t)length;
  transaction.msgv = &message;
  transaction.msgc = 1u;
  ret = file_ioctl(&g_file, I2CIOC_TRANSFER,
                   (unsigned long)(uintptr_t)&transaction);
  if (ret > 0)
    {
      ret = -EIO;
    }
  return ret;
}

static int xfer_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint8_t tx[I2C_SHELL_MAX_FRAME];
  uint8_t rx[I2C_SHELL_MAX_FRAME];
  size_t tx_length;
  uint32_t rx_length;
  struct i2c_msg_s messages[2];
  struct i2c_transfer_s transaction;
  char text[128];
  size_t used;
  int ret;

  if (argc != 4 || !g_open)
    {
      return reply(io, "xfer", !g_open ? -EBUSY : -EINVAL);
    }
  ret = parse_hex(argv[2], tx, &tx_length);
  if (ret == 0)
    {
      ret = parse_u32(argv[3], &rx_length);
    }
  if (ret < 0 || rx_length == 0u || rx_length > I2C_SHELL_MAX_FRAME)
    {
      return reply(io, "xfer", ret < 0 ? ret : -EINVAL);
    }
  memset(rx, 0, sizeof(rx));
  memset(messages, 0, sizeof(messages));
  messages[0].frequency = g_frequency;
  messages[0].addr = g_address;
  messages[0].buffer = tx;
  messages[0].length = (ssize_t)tx_length;
  messages[0].flags = I2C_M_NOSTOP;
  messages[1].frequency = g_frequency;
  messages[1].addr = g_address;
  messages[1].buffer = rx;
  messages[1].length = (ssize_t)rx_length;
  messages[1].flags = I2C_M_READ;
  transaction.msgv = messages;
  transaction.msgc = 2u;
  ret = file_ioctl(&g_file, I2CIOC_TRANSFER,
                   (unsigned long)(uintptr_t)&transaction);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "xfer", ret);
    }
  used = (size_t)snprintf(text, sizeof(text), "I2C xfer len=%lu data=",
                          (unsigned long)rx_length);
  for (uint32_t i = 0u; i < rx_length && used + 3u < sizeof(text); i++)
    {
      used += (size_t)snprintf(text + used, sizeof(text) - used, "%02x",
                               rx[i]);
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

static int read_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint8_t buffer[I2C_SHELL_MAX_FRAME];
  uint32_t count;
  char text[128];
  size_t used;
  int ret;

  if (argc != 3 || !g_open)
    {
      return reply(io, "read", !g_open ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &count);
  if (ret < 0 || count == 0u || count > I2C_SHELL_MAX_FRAME)
    {
      return reply(io, "read", ret < 0 ? ret : -EINVAL);
    }
  memset(buffer, 0, sizeof(buffer));
  ret = transfer(buffer, count, true);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "read", ret);
    }
  used = (size_t)snprintf(text, sizeof(text), "I2C read len=%u data=",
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

static int write_command(const struct sinxos_shell_io_s *io, int argc,
                         char *argv[])
{
  uint8_t buffer[I2C_SHELL_MAX_FRAME];
  size_t length;
  int ret;

  if (argc != 3 || !g_open)
    {
      return reply(io, "write", !g_open ? -EBUSY : -EINVAL);
    }
  ret = parse_hex(argv[2], buffer, &length);
  if (ret == 0)
    {
      ret = transfer(buffer, length, false);
    }
  if (ret == 0)
    {
      g_last_error = 0;
    }
  else
    {
      g_last_error = ret;
    }
  return reply(io, "write", ret);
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
  if (strcmp(argv[1], "xfer") == 0)
    {
      return xfer_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return close_command(io);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_i2c_command =
{
  "i2c",
  "Control an explicit Raspberry Pi 4B I2C character device",
  "i2c status|open bus address frequency|read count|write HEX|xfer TXHEX RXCOUNT|close",
  "open selects one already-registered /dev/i2c0..6 node and a 7-bit address "
  "plus 100..400 kHz frequency. read and write each issue one bounded 1..32 "
  "byte I2CIOC_TRANSFER; xfer issues one 2-message write/repeated-start/read "
  "transaction. Every command validates all arguments before ioctl; no scan, "
  "reset, "
  "retry or boot access is performed.",
  command
};
