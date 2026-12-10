/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_shell.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/malloc.h"
#include "sinxos/string.h"
#include "sinxos/time.h"
#include "sinxos/sys/utsname.h"

#define PL011_DATA       0
#define PL011_FLAG       6
#define PL011_FLAG_RXFE  (1u << 4)
#define PL011_FLAG_TXFF  (1u << 5)
#define SHELL_LINE_SIZE  128
#define SHELL_MAX_ARGS   12

struct shell_context_s
{
  int running;
};

struct shell_command_s
{
  const char *name;
  const char *description;
  int (*handler)(int argc, char *argv[], struct shell_context_s *context);
};

static volatile unsigned int *const g_uart =
  (volatile unsigned int *)CONFIG_UART1_BASE;

static void raspi4b_shell_putc(char ch)
{
  while ((g_uart[PL011_FLAG] & PL011_FLAG_TXFF) != 0)
    {
    }

  g_uart[PL011_DATA] = (unsigned int)(unsigned char)ch;
}

static void raspi4b_shell_puts(const char *text)
{
  while (*text != '\0')
    {
      if (*text == '\n')
        {
          raspi4b_shell_putc('\r');
        }

      raspi4b_shell_putc(*text++);
    }
}

static char raspi4b_shell_getc(void)
{
  while ((g_uart[PL011_FLAG] & PL011_FLAG_RXFE) != 0)
    {
    }

  return (char)(g_uart[PL011_DATA] & 0xffu);
}

static void raspi4b_shell_put_uint(unsigned long long value)
{
  char digits[24];
  unsigned int count = 0;

  do
    {
      digits[count++] = (char)('0' + value % 10);
      value /= 10;
    }
  while (value != 0 && count < sizeof(digits));

  while (count > 0)
    {
      raspi4b_shell_putc(digits[--count]);
    }
}

static int raspi4b_shell_cmd_help(int argc, char *argv[],
                                  struct shell_context_s *context);
static int raspi4b_shell_cmd_version(int argc, char *argv[],
                                     struct shell_context_s *context);
static int raspi4b_shell_cmd_echo(int argc, char *argv[],
                                  struct shell_context_s *context);
static int raspi4b_shell_cmd_uname(int argc, char *argv[],
                                   struct shell_context_s *context);
static int raspi4b_shell_cmd_uptime(int argc, char *argv[],
                                    struct shell_context_s *context);
static int raspi4b_shell_cmd_meminfo(int argc, char *argv[],
                                     struct shell_context_s *context);
static int raspi4b_shell_cmd_clear(int argc, char *argv[],
                                   struct shell_context_s *context);
static int raspi4b_shell_cmd_exit(int argc, char *argv[],
                                  struct shell_context_s *context);

static const struct shell_command_s g_shell_commands[] =
{
  { "help",    "List available commands",       raspi4b_shell_cmd_help },
  { "version", "Show SinxOS version",           raspi4b_shell_cmd_version },
  { "echo",    "Print arguments",               raspi4b_shell_cmd_echo },
  { "uname",   "Show system and board details",  raspi4b_shell_cmd_uname },
  { "uptime",  "Show time since system start",   raspi4b_shell_cmd_uptime },
  { "meminfo", "Show heap usage",               raspi4b_shell_cmd_meminfo },
  { "clear",   "Clear the terminal",            raspi4b_shell_cmd_clear },
  { "exit",    "Stop the shell",                raspi4b_shell_cmd_exit },
};

static int raspi4b_shell_cmd_help(int argc, char *argv[],
                                  struct shell_context_s *context)
{
  unsigned int i;

  (void)argc;
  (void)argv;
  (void)context;

  raspi4b_shell_puts("Available commands:\n");
  for (i = 0; i < sizeof(g_shell_commands) / sizeof(g_shell_commands[0]); i++)
    {
      raspi4b_shell_puts("  ");
      raspi4b_shell_puts(g_shell_commands[i].name);
      raspi4b_shell_puts(" - ");
      raspi4b_shell_puts(g_shell_commands[i].description);
      raspi4b_shell_puts("\n");
    }

  return 0;
}

static int raspi4b_shell_cmd_version(int argc, char *argv[],
                                     struct shell_context_s *context)
{
  (void)argc;
  (void)argv;
  (void)context;

  raspi4b_shell_puts("SinxOS Raspberry Pi 4B shell\n");
  return 0;
}

static int raspi4b_shell_cmd_echo(int argc, char *argv[],
                                  struct shell_context_s *context)
{
  int i;

  (void)context;

  for (i = 1; i < argc; i++)
    {
      if (i > 1)
        {
          raspi4b_shell_putc(' ');
        }

      raspi4b_shell_puts(argv[i]);
    }

  raspi4b_shell_puts("\n");
  return 0;
}

static int raspi4b_shell_cmd_uname(int argc, char *argv[],
                                   struct shell_context_s *context)
{
  struct utsname name;

  (void)context;

  if (argc != 1)
    {
      raspi4b_shell_puts("Usage: uname\n");
      return -1;
    }

  if (uname(&name) < 0)
    {
      raspi4b_shell_puts("uname: system information unavailable\n");
      return -1;
    }

  raspi4b_shell_puts("System:  ");
  raspi4b_shell_puts(name.sysname);
  raspi4b_shell_puts("\nRelease: ");
  raspi4b_shell_puts(name.release);
  raspi4b_shell_puts("\nMachine: ");
  raspi4b_shell_puts(name.machine);
  raspi4b_shell_puts("\n");
  return 0;
}

static int raspi4b_shell_cmd_uptime(int argc, char *argv[],
                                    struct shell_context_s *context)
{
  struct timespec uptime;
  unsigned long long milliseconds;

  (void)context;

  if (argc != 1)
    {
      raspi4b_shell_puts("Usage: uptime\n");
      return -1;
    }

  if (clock_gettime(CLOCK_MONOTONIC, &uptime) < 0)
    {
      raspi4b_shell_puts("uptime: monotonic clock unavailable\n");
      return -1;
    }

  milliseconds = (unsigned long long)uptime.tv_sec * 1000 +
                 (unsigned long long)uptime.tv_nsec / 1000000;
  raspi4b_shell_puts("Uptime: ");
  raspi4b_shell_put_uint(milliseconds);
  raspi4b_shell_puts(" ms\n");
  return 0;
}

static int raspi4b_shell_cmd_meminfo(int argc, char *argv[],
                                     struct shell_context_s *context)
{
  struct mallinfo info;

  (void)context;

  if (argc != 1)
    {
      raspi4b_shell_puts("Usage: meminfo\n");
      return -1;
    }

  info = mallinfo();
  raspi4b_shell_puts("Heap total: ");
  raspi4b_shell_put_uint((unsigned int)info.arena);
  raspi4b_shell_puts(" bytes\nHeap used:  ");
  raspi4b_shell_put_uint((unsigned int)info.uordblks);
  raspi4b_shell_puts(" bytes\nHeap free:  ");
  raspi4b_shell_put_uint((unsigned int)info.fordblks);
  raspi4b_shell_puts(" bytes\nLargest free block: ");
  raspi4b_shell_put_uint((unsigned int)info.mxordblk);
  raspi4b_shell_puts(" bytes\n");
  return 0;
}

static int raspi4b_shell_cmd_clear(int argc, char *argv[],
                                   struct shell_context_s *context)
{
  (void)argc;
  (void)argv;
  (void)context;

  raspi4b_shell_puts("\033[2J\033[H");
  return 0;
}

static int raspi4b_shell_cmd_exit(int argc, char *argv[],
                                  struct shell_context_s *context)
{
  (void)argc;
  (void)argv;

  context->running = 0;
  raspi4b_shell_puts("Shell stopped.\n");
  return 0;
}

static int raspi4b_shell_is_space(char ch)
{
  return ch == ' ' || ch == '\t';
}

static int raspi4b_shell_parse(char *line, char *argv[], unsigned int maxargs)
{
  char *source = line;
  char *destination = line;
  unsigned int argc = 0;

  while (*source != '\0')
    {
      char quote = '\0';

      while (raspi4b_shell_is_space(*source))
        {
          source++;
        }

      if (*source == '\0')
        {
          break;
        }

      if (argc >= maxargs)
        {
          return -2;
        }

      argv[argc++] = destination;
      while (*source != '\0')
        {
          char ch = *source;

          if (quote != '\0')
            {
              if (ch == quote)
                {
                  quote = '\0';
                  source++;
                }
              else if (ch == '\\' && quote == '"' && source[1] != '\0')
                {
                  source++;
                  *destination++ = *source++;
                }
              else
                {
                  *destination++ = *source++;
                }

              continue;
            }

          if (raspi4b_shell_is_space(ch))
            {
              break;
            }

          if (ch == '"' || ch == '\'')
            {
              quote = ch;
              source++;
            }
          else if (ch == '\\' && source[1] != '\0')
            {
              source++;
              *destination++ = *source++;
            }
          else
            {
              *destination++ = *source++;
            }
        }

      if (quote != '\0')
        {
          return -1;
        }

      while (raspi4b_shell_is_space(*source))
        {
          source++;
        }

      *destination++ = '\0';
    }

  return (int)argc;
}

static void raspi4b_shell_execute(char *line,
                                  struct shell_context_s *context)
{
  char *argv[SHELL_MAX_ARGS];
  unsigned int i;
  int argc;

  argc = raspi4b_shell_parse(line, argv, SHELL_MAX_ARGS);
  if (argc == -1)
    {
      raspi4b_shell_puts("Syntax error: unmatched quote\n");
      return;
    }

  if (argc == -2)
    {
      raspi4b_shell_puts("Too many arguments\n");
      return;
    }

  if (argc == 0)
    {
      return;
    }

  for (i = 0; i < sizeof(g_shell_commands) / sizeof(g_shell_commands[0]); i++)
    {
      if (strcmp(argv[0], g_shell_commands[i].name) == 0)
        {
          g_shell_commands[i].handler(argc, argv, context);
          return;
        }
    }

  raspi4b_shell_puts("Unknown command: ");
  raspi4b_shell_puts(argv[0]);
  raspi4b_shell_puts(". Type 'help'.\n");
}

static void raspi4b_shell_readline(char *line, unsigned int capacity)
{
  unsigned int length = 0;
  int previous_cr = 0;
  int overflow = 0;

  for (;;)
    {
      char ch = raspi4b_shell_getc();

      if (previous_cr && ch == '\n')
        {
          previous_cr = 0;
          continue;
        }

      previous_cr = ch == '\r';
      if (ch == '\r' || ch == '\n')
        {
          raspi4b_shell_puts("\n");
          line[length] = '\0';
          return;
        }

      if (ch == '\b' || ch == 0x7f)
        {
          if (length > 0)
            {
              length--;
              raspi4b_shell_puts("\b \b");
            }

          overflow = 0;
          continue;
        }

      if ((unsigned char)ch < ' ')
        {
          continue;
        }

      if (length < capacity - 1)
        {
          line[length++] = ch;
          raspi4b_shell_putc(ch);
        }
      else if (!overflow)
        {
          raspi4b_shell_putc('\a');
          overflow = 1;
        }
    }
}

int sinxos_shell_main(int argc, char *argv[])
{
  char line[SHELL_LINE_SIZE];
  struct shell_context_s context = { 1 };

  (void)argc;
  (void)argv;

  raspi4b_shell_puts("SinxOS Raspberry Pi 4B shell ready\n");
  while (context.running)
    {
      raspi4b_shell_puts("sinxos-rpi4b> ");
      raspi4b_shell_readline(line, sizeof(line));
      raspi4b_shell_execute(line, &context);
    }

  return 0;
}
