/****************************************************************************
 * libs/shell/shell_cmd_system.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/malloc.h"
#include "sinxos/sys/utsname.h"
#include "sinxos/time.h"
#include "sinxos/unistd.h"

#include "shell_internal.h"

int shell_cmd_help(int argc, char *argv[], struct shell_context_s *context)
{
  if (argc == 1)
    {
      shell_print_commands(context);
      return 0;
    }

  if (argc == 2)
    {
      return shell_print_command_help(context, argv[1]);
    }

  shell_puts(context, "Usage: help [COMMAND]\n");
  return -1;
}

int shell_cmd_version(int argc, char *argv[],
                      struct shell_context_s *context)
{
  (void)argc;
  (void)argv;

  shell_puts(context, "SinxOS shell\n");
  return 0;
}

int shell_cmd_echo(int argc, char *argv[], struct shell_context_s *context)
{
  int i;

  for (i = 1; i < argc; i++)
    {
      if (i > 1)
        {
          shell_putc(context, ' ');
        }

      shell_puts(context, argv[i]);
    }

  shell_puts(context, "\n");
  return 0;
}

int shell_cmd_uname(int argc, char *argv[], struct shell_context_s *context)
{
  struct utsname name;

  if (argc != 1)
    {
      shell_puts(context, "Usage: uname\n");
      return -1;
    }

  if (uname(&name) < 0)
    {
      shell_error(context, "uname", NULL, errno);
      return -1;
    }

  shell_puts(context, "System:  ");
  shell_puts(context, name.sysname);
  shell_puts(context, "\nRelease: ");
  shell_puts(context, name.release);
  shell_puts(context, "\nMachine: ");
  shell_puts(context, name.machine);
  shell_puts(context, "\n");
  return 0;
}

int shell_cmd_uptime(int argc, char *argv[], struct shell_context_s *context)
{
  struct timespec uptime;
  unsigned long long milliseconds;

  if (argc != 1)
    {
      shell_puts(context, "Usage: uptime\n");
      return -1;
    }

  if (clock_gettime(CLOCK_MONOTONIC, &uptime) < 0)
    {
      shell_error(context, "uptime", NULL, errno);
      return -1;
    }

  milliseconds = (unsigned long long)uptime.tv_sec * 1000 +
                 (unsigned long long)uptime.tv_nsec / 1000000;
  shell_puts(context, "Uptime: ");
  shell_put_uint(context, milliseconds);
  shell_puts(context, " ms\n");
  return 0;
}

int shell_cmd_meminfo(int argc, char *argv[],
                      struct shell_context_s *context)
{
  struct mallinfo info;

  if (argc != 1)
    {
      shell_puts(context, "Usage: meminfo\n");
      return -1;
    }

  info = mallinfo();
  shell_puts(context, "Heap total: ");
  shell_put_uint(context, (unsigned int)info.arena);
  shell_puts(context, " bytes\nHeap used:  ");
  shell_put_uint(context, (unsigned int)info.uordblks);
  shell_puts(context, " bytes\nHeap free:  ");
  shell_put_uint(context, (unsigned int)info.fordblks);
  shell_puts(context, " bytes\nLargest free block: ");
  shell_put_uint(context, (unsigned int)info.mxordblk);
  shell_puts(context, " bytes\n");
  return 0;
}

int shell_cmd_reboot(int argc, char *argv[], struct shell_context_s *context)
{
  int ret;

  (void)argv;
  if (argc != 1)
    {
      shell_puts(context, "Usage: reboot\n");
      return -1;
    }

  if (context->io->reboot == NULL)
    {
      shell_error(context, "reboot", NULL, ENOSYS);
      return -1;
    }

  shell_puts(context, "Attempting reboot; unsaved data will be lost.\n");
  ret = context->io->reboot(context->io->arg);
  shell_error(context, "reboot", NULL, ret < 0 ? -ret : EIO);
  return -1;
}

int shell_cmd_clear(int argc, char *argv[], struct shell_context_s *context)
{
  (void)argc;
  (void)argv;

  shell_puts(context, "\033[2J\033[H");
  return 0;
}

int shell_cmd_exit(int argc, char *argv[], struct shell_context_s *context)
{
  (void)argc;
  (void)argv;

  context->running = 0;
  return 0;
}
