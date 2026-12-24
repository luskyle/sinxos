/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_watchdog_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/timers/watchdog.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_watchdog_shell.h"

#define WDT_SHELL_MAX_FEEDS 16u
/* Matches BCM2835_PM_WDT_MAX_SECONDS in the PM watchdog. */
#define WDT_SHELL_MAX_TIMEOUT_MS 15000u

static struct file g_file;
static struct watchdog_status_s g_status;
static int g_last_error;
static uint32_t g_timeout;
static bool g_opened;
static bool g_active;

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
  int length = snprintf(text, sizeof(text), "WDT %s error=%d\n",
                        label, ret);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  char text[192];
  int length;

  if (g_opened)
    {
      int ret = file_ioctl(&g_file, WDIOC_GETSTATUS,
                           (unsigned long)(uintptr_t)&g_status);
      if (ret < 0)
        {
          g_last_error = ret;
          return reply(io, "status", ret);
        }
      g_active = (g_status.flags & WDFLAGS_ACTIVE) != 0u;
    }
  length = snprintf(text, sizeof(text),
                    "WDT open=%u active=%u timeout=%lu timeleft=%lu "
                    "last_error=%d error=0\n",
                    g_opened ? 1u : 0u, g_active ? 1u : 0u,
                    (unsigned long)g_status.timeout,
                    (unsigned long)g_status.timeleft, g_last_error);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return -EOVERFLOW;
}

static int open_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (g_opened)
    {
      return reply(io, "open", -EBUSY);
    }
  memset(&g_file, 0, sizeof(g_file));
  ret = file_open(&g_file, "/dev/watchdog0", O_RDWR);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "open", ret);
    }
  g_opened = true;
  g_active = false;
  g_last_error = 0;
  g_timeout = 0;
  memset(&g_status, 0, sizeof(g_status));
  return reply(io, "open", 0);
}

static int timeout_command(const struct sinxos_shell_io_s *io, int argc,
                           char *argv[])
{
  uint32_t timeout;
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "timeout", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &timeout);
  if (ret < 0 || timeout < 1000u || timeout > WDT_SHELL_MAX_TIMEOUT_MS)
    {
      return reply(io, "timeout", ret < 0 ? ret : -EINVAL);
    }
  ret = file_ioctl(&g_file, WDIOC_SETTIMEOUT,
                   (unsigned long)timeout);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "timeout", ret);
    }
  g_timeout = timeout;
  g_last_error = 0;
  return reply(io, "timeout", 0);
}

static int start_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_opened)
    {
      return reply(io, "start", -EBUSY);
    }
  ret = file_ioctl(&g_file, WDIOC_START, 0);
  if (ret == 0)
    {
      g_active = true;
      g_last_error = 0;
    }
  else
    {
      g_last_error = ret;
    }
  return reply(io, "start", ret);
}

static int feed_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint32_t count;
  int ret = 0;

  if (argc != 3 || !g_opened || !g_active)
    {
      return reply(io, "feed", !g_opened || !g_active ? -EBUSY : -EINVAL);
    }
  if (parse_u32(argv[2], &count) < 0 || count == 0u ||
      count > WDT_SHELL_MAX_FEEDS)
    {
      return reply(io, "feed", -EINVAL);
    }
  for (uint32_t i = 0u; i < count; i++)
    {
      ret = file_ioctl(&g_file, WDIOC_KEEPALIVE, 0);
      if (ret < 0)
        {
          g_last_error = ret;
          break;
        }
    }
  return reply(io, "feed", ret);
}

static int stop_command(const struct sinxos_shell_io_s *io)
{
  int ret;

  if (!g_opened || !g_active)
    {
      return reply(io, "stop", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = file_ioctl(&g_file, WDIOC_STOP, 0);
  if (ret == 0)
    {
      g_active = false;
      g_last_error = 0;
    }
  else
    {
      g_last_error = ret;
    }
  return reply(io, "stop", ret);
}

static int close_session(void)
{
  int first = 0;
  int ret;

  if (g_active)
    {
      ret = file_ioctl(&g_file, WDIOC_STOP, 0);
      if (ret < 0)
        {
          first = ret;
        }
      else
        {
          g_active = false;
        }
    }
  if (g_opened)
    {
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
  g_last_error = first;
  return first;
}

static int close_command(const struct sinxos_shell_io_s *io)
{
  if (!g_opened)
    {
      return reply(io, "close", -ENODEV);
    }
  return reply(io, "close", close_session());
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
  if (argc == 2 && strcmp(argv[1], "open") == 0)
    {
      return open_command(io);
    }
  if (strcmp(argv[1], "timeout") == 0)
    {
      return timeout_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "start") == 0)
    {
      return start_command(io);
    }
  if (strcmp(argv[1], "feed") == 0)
    {
      return feed_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "stop") == 0)
    {
      return stop_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return close_command(io);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_watchdog_command =
{
  "wdt",
  "Control a bounded Raspberry Pi 4B /dev/watchdog0 session",
  "wdt status|open|timeout ms|start|feed count|stop|close",
  "open selects the already-registered watchdog device. timeout accepts "
  "1000..15000 ms; start arms it for the current shell session; feed performs "
  "1..16 bounded keepalives; stop and close always attempt to disarm it. No "
  "watchdog action occurs at boot and no feed loop leaves the shell.",
  command
};
