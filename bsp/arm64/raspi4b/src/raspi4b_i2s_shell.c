/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "drivers/i2s/bcm2835_i2s_dev.h"
#include "raspi4b_i2s_audio.h"
#include "raspi4b_i2s_shell.h"

#define I2S_SHELL_MAX_BYTES 256u

static struct raspi4b_i2s_audio_s g_audio;
static struct file g_file;
static struct bcm2835_i2s_dev_status_s g_status;
static int g_last_error;
static unsigned int g_source;
static uint32_t g_rate;
static uint32_t g_timeout;
static unsigned int g_bits;
static unsigned int g_direction;
static bool g_opened;
static bool g_configured;
static bool g_fault;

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
          if (count / 2u >= I2S_SHELL_MAX_BYTES)
            {
              return -E2BIG;
            }
          output[count / 2u] = (uint8_t)((value << 4u) | digit);
        }
      count++;
    }
  if (count == 0u || (count & 1u) != 0u ||
      ((count / 2u) & 3u) != 0u)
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
  int length = snprintf(text, sizeof(text), "I2S %s error=%d\n",
                        label, ret);

  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int read_status(void)
{
  int ret = file_ioctl(&g_file, BCM2835_I2SIOC_STATUS,
                       (unsigned long)(uintptr_t)&g_status);
  if (ret < 0)
    {
      g_last_error = ret;
      return ret;
    }
  g_configured = g_status.configured != 0u;
  g_fault = g_status.fault != 0u;
  g_rate = g_status.sample_rate_hz;
  g_timeout = g_status.timeout_us;
  g_bits = g_status.data_bits;
  g_direction = g_status.direction;
  return 0;
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  char text[224];
  int length;

  if (g_opened)
    {
      int ret = read_status();
      if (ret < 0)
        {
          return reply(io, "status", ret);
        }
    }
  length = snprintf(text, sizeof(text),
                    "I2S open=%u source=%u configured=%u rate=%lu "
                    "bits=%u direction=%u timeout=%lu fault=%u "
                    "last_error=%d error=0\n",
                    g_opened ? 1u : 0u, g_source,
                    g_configured ? 1u : 0u, (unsigned long)g_rate,
                    g_bits, g_direction, (unsigned long)g_timeout,
                    g_fault ? 1u : 0u, g_last_error);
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
  uint32_t source;
  int ret;

  if (argc != 3)
    {
      return reply(io, "usage", -EINVAL);
    }
  ret = parse_u32(argv[2], &source);
  if (ret < 0)
    {
      return reply(io, "open", ret);
    }
  if (g_opened || (source != 1u && source != 6u))
    {
      return reply(io, "open", g_opened ? -EBUSY : -EINVAL);
    }
  memset(&g_audio, 0, sizeof(g_audio));
  ret = raspi4b_i2s_audio_initialize(&g_audio, source);
  if (ret < 0)
    {
      g_last_error = ret;
      g_fault = g_audio.ready;
      return reply(io, "open", ret);
    }
  memset(&g_file, 0, sizeof(g_file));
  ret = file_open(&g_file, "/dev/i2s0", O_RDWR);
  if (ret < 0)
    {
      int cleanup = raspi4b_i2s_audio_close(&g_audio);
      g_last_error = cleanup < 0 ? cleanup : ret;
      g_fault = g_audio.ready;
      return reply(io, "open", ret);
    }
  g_opened = true;
  g_configured = false;
  g_fault = false;
  g_last_error = 0;
  g_source = source;
  g_rate = 0u;
  g_bits = 0u;
  g_direction = 0u;
  g_timeout = 0u;
  memset(&g_status, 0, sizeof(g_status));
  return reply(io, "open", 0);
}

static int format_command(const struct sinxos_shell_io_s *io, int argc,
                          char *argv[])
{
  struct bcm2835_i2s_dev_format_s format;
  uint32_t rate;
  uint32_t bits;
  uint32_t direction;
  uint32_t timeout;
  int ret;

  if (argc != 6 || !g_opened)
    {
      return reply(io, "format", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &rate);
  if (ret == 0)
    {
      ret = parse_u32(argv[3], &bits);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[4], &direction);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[5], &timeout);
    }
  if (ret < 0)
    {
      return reply(io, "format", ret);
    }
  if (rate < 8000u || rate > 384000u ||
      (bits != 16u && bits != 24u && bits != 32u) ||
      (direction != BCM2835_I2S_TX && direction != BCM2835_I2S_RX) ||
      timeout < 1u || timeout > 1000000u)
    {
      return reply(io, "format", -EINVAL);
    }
  memset(&format, 0, sizeof(format));
  format.sample_rate_hz = rate;
  format.timeout_us = timeout;
  format.data_bits = (uint8_t)bits;
  format.direction = (uint8_t)direction;
  ret = file_ioctl(&g_file, BCM2835_I2SIOC_SET_FORMAT,
                   (unsigned long)(uintptr_t)&format);
  if (ret < 0)
    {
      g_last_error = ret;
      g_fault = true;
      return reply(io, "format", ret);
    }
  g_rate = rate;
  g_bits = bits;
  g_direction = direction;
  g_timeout = timeout;
  g_configured = true;
  g_fault = false;
  g_last_error = 0;
  return reply(io, "format", 0);
}

static int restore_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_opened)
    {
      return reply(io, "restore", -EBUSY);
    }
  ret = file_ioctl(&g_file, BCM2835_I2SIOC_RESTORE, 0);
  if (ret == 0)
    {
      g_configured = false;
      g_fault = false;
      g_last_error = 0;
      g_rate = 0u;
      g_bits = 0u;
      g_direction = 0u;
      g_timeout = 0u;
    }
  else
    {
      g_last_error = ret;
      g_fault = true;
    }
  return reply(io, "restore", ret);
}

static int write_command(const struct sinxos_shell_io_s *io, int argc,
                         char *argv[])
{
  uint8_t buffer[I2S_SHELL_MAX_BYTES];
  size_t length;
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "write", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_hex(argv[2], buffer, &length);
  if (ret < 0)
    {
      return reply(io, "write", ret);
    }
  ret = file_write(&g_file, (const char *)buffer, length);
  if (ret < 0 || ret != (int)length)
    {
      g_last_error = ret < 0 ? ret : -EIO;
      g_fault = true;
      return reply(io, "write", ret < 0 ? ret : -EIO);
    }
  g_last_error = 0;
  return reply(io, "write", 0);
}

static int read_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint8_t buffer[I2S_SHELL_MAX_BYTES];
  uint32_t count;
  char text[640];
  size_t used;
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "read", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &count);
  if (ret < 0 || count == 0u || count > I2S_SHELL_MAX_BYTES ||
      (count & 3u) != 0u)
    {
      return reply(io, "read", ret < 0 ? ret : -EINVAL);
    }
  ret = file_read(&g_file, (char *)buffer, count);
  if (ret < 0 || ret != (int)count)
    {
      g_last_error = ret < 0 ? ret : -EIO;
      g_fault = true;
      return reply(io, "read", ret < 0 ? ret : -EIO);
    }
  used = (size_t)snprintf(text, sizeof(text), "I2S read bytes=%u data=",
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

static int close_session(bool recover)
{
  int first = 0;
  int ret;

  if (g_opened)
    {
      ret = file_ioctl(&g_file, BCM2835_I2SIOC_RESTORE, 0);
      if (ret < 0)
        {
          first = ret;
        }
      ret = file_close(&g_file);
      if (ret < 0)
        {
          first = first < 0 ? first : ret;
        }
      else
        {
          g_opened = false;
        }
    }
  if (g_audio.ready)
    {
      ret = recover ? raspi4b_i2s_audio_recover_close(&g_audio) :
                      raspi4b_i2s_audio_close(&g_audio);
      if (ret < 0)
        {
          first = first < 0 ? first : ret;
        }
    }
  if (first == 0)
    {
      g_fault = false;
      g_last_error = 0;
      g_configured = false;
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
  if (!g_opened && !g_audio.ready)
    {
      return reply(io, "close", -ENODEV);
    }
  return reply(io, "close", close_session(false));
}

static int recover_command(const struct sinxos_shell_io_s *io)
{
  if (!g_opened && !g_audio.ready)
    {
      return reply(io, "recover", 0);
    }
  return reply(io, "recover", close_session(true));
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
  if (strcmp(argv[1], "format") == 0)
    {
      return format_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "restore") == 0)
    {
      return restore_command(io);
    }
  if (strcmp(argv[1], "write") == 0)
    {
      return write_command(io, argc, argv);
    }
  if (strcmp(argv[1], "read") == 0)
    {
      return read_command(io, argc, argv);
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

const struct sinxos_shell_command_s g_raspi4b_i2s_command =
{
  "i2s",
  "Control an explicit Raspberry Pi 4B I2S FIFO stream",
  "i2s status|open source|format rate bits direction timeout|restore|"
  "write HEX|read bytes|close|recover",
  "open selects source 1 or 6 and /dev/i2s0 without configuring PCM. format "
  "requires rate 8000..384000 Hz, 16/24/32 data bits, direction 0 TX or "
  "2 RX and timeout 1..1000000 us. write accepts 4..256 bytes and read "
  "accepts 4..256 bytes in 4-byte FIFO-word multiples. restore is explicit "
  "after a fault; data is never replayed and boot performs no stream access.",
  command
};
