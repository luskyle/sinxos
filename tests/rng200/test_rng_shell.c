#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "sinxos/fs/fs.h"
#include "sinxos/fcntl.h"
#include "sinxos/libs/shell.h"
#include "raspi4b_rng200_shell.h"

static char g_path[32], g_output[512];
static size_t g_output_length;
static unsigned int g_opens, g_closes, g_reads;
static int g_read_error;
uint32_t crc32part(const uint8_t *p, size_t n, uint32_t c)
{
  (void)p; return c ^ ((uint32_t)n << 8) ^ 0x1234u;
}
int file_open(struct file *file, const char *path, int flags, ...)
{
  assert(file != NULL && flags == O_RDONLY);
  g_opens++; strncpy(g_path, path, sizeof(g_path) - 1u); file->opened = true;
  return 0;
}
int file_close(struct file *file)
{
  assert(file != NULL && file->opened); g_closes++; file->opened = false; return 0;
}
ssize_t file_read(struct file *file, void *buffer, size_t count)
{
  assert(file != NULL && file->opened); g_reads++;
  if (g_read_error < 0) return g_read_error;
  assert(count > 0u && count <= 256u); memset(buffer, 0x5a, count); return count;
}
static void out(void *context, const char *data, size_t n)
{
  assert(context == g_output); memcpy(g_output + g_output_length, data, n);
  g_output_length += n; g_output[g_output_length] = 0;
}
static int run(const char *line)
{
  char copy[128], *argv[8], *p; int argc = 0;
  struct sinxos_shell_io_s io = {0};
  strncpy(copy, line, sizeof(copy) - 1u); copy[sizeof(copy) - 1u] = 0; p = copy;
  while (*p && argc < 8)
    {
      while (*p == ' ')
        {
          p++;
        }
      if (!*p)
        {
          break;
        }
      argv[argc++] = p;
      while (*p && *p != ' ')
        {
          p++;
        }
      if (*p)
        {
          *p++ = 0;
        }
    }
  io.arg = g_output; io.write = out; g_output_length = 0; g_output[0] = 0;
  return g_raspi4b_rng_command.handler(&io, argc, argv);
}
int main(void)
{
  assert(strcmp(g_raspi4b_rng_command.name, "rng") == 0);
  assert(run("rng read 1") == -EBUSY);
  assert(run("rng open random") == 0 && strcmp(g_path, "/dev/random") == 0);
  assert(run("rng status") == 0 && strstr(g_output, "open=1") != NULL);
  assert(run("rng read 0") == -EINVAL);
  assert(run("rng read 4097") == -EINVAL);
  assert(run("rng read 4096") == 0 && g_reads == 16u);
  assert(run("rng close") == 0 && g_closes == 1u);
  assert(run("rng close") == -ENODEV);
  assert(run("rng open urandom") == 0 && strcmp(g_path, "/dev/urandom") == 0);
  g_read_error = -EIO;
  assert(run("rng read 1") == -EIO);
  assert(run("rng status") == 0 && strstr(g_output, "last_error=-5") != NULL);
  g_read_error = 0;
  assert(run("rng close") == 0);
  puts("Pi 4B RNG shell tests passed.");
  return 0;
}
