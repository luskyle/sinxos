#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "sinxos/fs/fs.h"
#include "sinxos/fcntl.h"
#include "sinxos/libs/timers/watchdog.h"
#include "sinxos/libs/shell.h"
#include "raspi4b_watchdog_shell.h"

static struct file g_file;
static unsigned int g_opens, g_closes, g_starts, g_stops, g_feeds, g_timeouts;
static int g_ioctl_error;
static uint32_t g_timeout;
static struct watchdog_status_s g_status;
static char g_output[512];
static size_t g_output_length;

int file_open(struct file *file, const char *path, int flags, ...)
{
  assert(file != NULL && strcmp(path, "/dev/watchdog0") == 0 && flags == O_RDWR);
  g_opens++;
  file->opened = true;
  return 0;
}
int file_close(struct file *file) { assert(file != NULL && file->opened); g_closes++; file->opened = false; return 0; }
int file_ioctl(struct file *file, int cmd, ...)
{
  va_list args;
  void *arg;
  assert(file != NULL && file->opened);
  va_start(args, cmd);
  arg = va_arg(args, void *);
  va_end(args);
  if (cmd == WDIOC_START) { g_starts++; return g_ioctl_error; }
  if (cmd == WDIOC_STOP) { g_stops++; return g_ioctl_error; }
  if (cmd == WDIOC_KEEPALIVE) { g_feeds++; return g_ioctl_error; }
  if (cmd == WDIOC_SETTIMEOUT)
    {
      g_timeout = (uint32_t)(uintptr_t)arg;
      g_timeouts++;
      return g_ioctl_error;
    }
  if (cmd == WDIOC_GETSTATUS)
    {
      *(struct watchdog_status_s *)arg = g_status;
      return 0;
    }
  return -EINVAL;
}
static void out(void *context, const char *data, size_t len)
{
  assert(context == g_output);
  memcpy(g_output + g_output_length, data, len);
  g_output_length += len;
  g_output[g_output_length] = '\0';
}
static int run(const char *line)
{
  char copy[128], *argv[8], *p;
  int argc = 0;
  struct sinxos_shell_io_s io = {0};
  strncpy(copy, line, sizeof(copy) - 1u);
  copy[sizeof(copy) - 1u] = '\0';
  p = copy;
  while (*p && argc < 8)
    {
      while (*p == ' ') p++;
      if (!*p) break;
      argv[argc++] = p;
      while (*p && *p != ' ') p++;
      if (*p) *p++ = '\0';
    }
  io.arg = g_output; io.write = out; g_output_length = 0; g_output[0] = '\0';
  return g_raspi4b_watchdog_command.handler(&io, argc, argv);
}
int main(void)
{
  memset(&g_file, 0, sizeof(g_file));
  assert(strcmp(g_raspi4b_watchdog_command.name, "wdt") == 0);
  assert(run("wdt start") == -EBUSY);
  assert(run("wdt open") == 0 && g_opens == 1u);
  assert(run("wdt timeout 999") == -EINVAL);
  assert(run("wdt timeout 15001") == -EINVAL);
  assert(run("wdt timeout 3000") == 0 && g_timeouts == 1u);
  assert(g_timeout == 3000u);
  assert(run("wdt start") == 0 && g_starts == 1u);
  assert(run("wdt feed 2") == 0 && g_feeds == 2u);
  assert(run("wdt feed 17") == -EINVAL && g_feeds == 2u);
  assert(run("wdt stop") == 0 && g_stops == 1u);
  assert(run("wdt close") == 0 && g_closes == 1u);
  assert(run("wdt close") == -ENODEV);
  assert(run("wdt open") == 0 && run("wdt timeout 3000") == 0 &&
         run("wdt start") == 0);
  g_ioctl_error = -EIO;
  assert(run("wdt feed 1") == -EIO);
  g_ioctl_error = 0;
  assert(run("wdt close") == 0 && g_stops == 2u);
  puts("Pi 4B watchdog shell tests passed.");
  return 0;
}
