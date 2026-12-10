/****************************************************************************
 * bsp/arm64/qemu/raspi4b/src/raspi4b_cli.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#define PL011_DATA 0
#define PL011_FLAG 6
#define PL011_FLAG_RXFE (1u << 4)
#define PL011_FLAG_TXFF (1u << 5)
#define CLI_LINE_SIZE 80

static volatile unsigned int *const g_uart =
  (volatile unsigned int *)CONFIG_UART1_BASE;

static void raspi4b_cli_putc(char ch)
{
  while ((g_uart[PL011_FLAG] & PL011_FLAG_TXFF) != 0)
    {
    }

  g_uart[PL011_DATA] = (unsigned int)(unsigned char)ch;
}

static void raspi4b_cli_puts(const char *text)
{
  while (*text != '\0')
    {
      if (*text == '\n')
        {
          raspi4b_cli_putc('\r');
        }

      raspi4b_cli_putc(*text++);
    }
}

static char raspi4b_cli_getc(void)
{
  while ((g_uart[PL011_FLAG] & PL011_FLAG_RXFE) != 0)
    {
    }

  return (char)(g_uart[PL011_DATA] & 0xffu);
}

static int raspi4b_cli_equals(const char *left, const char *right)
{
  while (*left != '\0' && *left == *right)
    {
      left++;
      right++;
    }

  return *left == '\0' && *right == '\0';
}

static int raspi4b_cli_starts_with(const char *text, const char *prefix)
{
  while (*prefix != '\0' && *text == *prefix)
    {
      text++;
      prefix++;
    }

  return *prefix == '\0';
}

static void raspi4b_cli_execute(const char *line)
{
  if (raspi4b_cli_equals(line, "help"))
    {
      raspi4b_cli_puts("Commands: help, version, echo <text>, exit\n");
    }
  else if (raspi4b_cli_equals(line, "version"))
    {
      raspi4b_cli_puts("SinxOS Raspberry Pi 4B bring-up CLI\n");
    }
  else if (raspi4b_cli_starts_with(line, "echo "))
    {
      raspi4b_cli_puts(line + 5);
      raspi4b_cli_puts("\n");
    }
  else if (raspi4b_cli_equals(line, "exit"))
    {
      raspi4b_cli_puts("CLI stopped.\n");
    }
  else if (line[0] != '\0')
    {
      raspi4b_cli_puts("Unknown command. Type 'help'.\n");
    }
}

int sinxos_cli_main(int argc, char *argv[])
{
  char line[CLI_LINE_SIZE];
  unsigned int length = 0;
  int previous_cr = 0;

  (void)argc;
  (void)argv;

  raspi4b_cli_puts("SinxOS Raspberry Pi 4B CLI ready\n");

  for (;;)
    {
      raspi4b_cli_puts("sinxos-rpi4b> ");

      for (;;)
        {
          char ch = raspi4b_cli_getc();

          if (previous_cr && ch == '\n')
            {
              previous_cr = 0;
              continue;
            }

          previous_cr = ch == '\r';
          if (ch == '\r' || ch == '\n')
            {
              raspi4b_cli_puts("\n");
              line[length] = '\0';
              break;
            }

          if (ch == '\b' || ch == 0x7f)
            {
              if (length > 0)
                {
                  length--;
                  raspi4b_cli_puts("\b \b");
                }

              continue;
            }

          if (length < sizeof(line) - 1)
            {
              line[length++] = ch;
              raspi4b_cli_putc(ch);
            }
        }

      if (raspi4b_cli_equals(line, "exit"))
        {
          raspi4b_cli_execute(line);
          return 0;
        }

      raspi4b_cli_execute(line);
      length = 0;
    }
}
