#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/crc32.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_rng200_shell.h"

#define RNG_SHELL_MAX_BYTES 4096u

static struct file g_file;
static int g_last_error;
static bool g_opened;
static unsigned int g_bytes;
static uint32_t g_crc32;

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

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[128];
  const char *label = action != NULL && strlen(action) <= 24u ? action :
                      "invalid";
  int length = snprintf(text, sizeof(text), "RNG %s error=%d\n",
                        label, ret);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  char text[160];
  int length = snprintf(text, sizeof(text),
                        "RNG open=%u bytes=%u crc=%08lx last_error=%d "
                        "error=0\n",
                        g_opened ? 1u : 0u, g_bytes,
                        (unsigned long)g_crc32, g_last_error);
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
  int ret;
  if (argc != 3 || (strcmp(argv[2], "random") != 0 &&
                    strcmp(argv[2], "urandom") != 0))
    {
      return reply(io, "open", -EINVAL);
    }
  if (g_opened)
    {
      return reply(io, "open", -EBUSY);
    }
  memset(&g_file, 0, sizeof(g_file));
  ret = file_open(&g_file, strcmp(argv[2], "random") == 0 ?
                  "/dev/random" : "/dev/urandom", O_RDONLY);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "open", ret);
    }
  g_opened = true;
  g_last_error = 0;
  g_bytes = 0u;
  g_crc32 = 0u;
  return reply(io, "open", 0);
}

static int read_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint8_t buffer[256];
  uint32_t count;
  uint32_t total = 0u;
  uint32_t crc = 0u;
  int ret;
  int length;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "read", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &count);
  if (ret < 0 || count == 0u || count > RNG_SHELL_MAX_BYTES)
    {
      return reply(io, "read", ret < 0 ? ret : -EINVAL);
    }
  while (total < count)
    {
      uint32_t chunk = count - total;
      if (chunk > sizeof(buffer))
        {
          chunk = sizeof(buffer);
        }
      ret = file_read(&g_file, buffer, chunk);
      if (ret < 0 || ret != (int)chunk)
        {
          g_last_error = ret < 0 ? ret : -EIO;
          return reply(io, "read", g_last_error);
        }
      crc = crc32part(buffer, chunk, crc);
      total += chunk;
    }
  g_bytes = total;
  g_crc32 = crc;
  g_last_error = 0;
  char text[160];
  length = snprintf(text, sizeof(text),
                    "RNG read bytes=%lu crc=%08lx error=0\n",
                    (unsigned long)total, (unsigned long)crc);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return -EOVERFLOW;
}

static int close_command(const struct sinxos_shell_io_s *io)
{
  int ret;
  if (!g_opened)
    {
      return reply(io, "close", -ENODEV);
    }
  ret = file_close(&g_file);
  if (ret == 0)
    {
      g_opened = false;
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
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return close_command(io);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_rng_command =
{
  "rng",
  "Read from an explicit Raspberry Pi 4B seeded random device",
  "rng status|open random|urandom|read bytes|close",
  "open selects an already-registered /dev/random or /dev/urandom node. "
  "read drains 1..4096 bytes and reports only length and CRC32; bytes are "
  "never printed. No entropy source, boot access, reseeding or raw register "
  "access is performed.",
  command
};
