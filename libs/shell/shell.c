/****************************************************************************
 * libs/shell/shell.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/stdlib.h"

#include "shell_internal.h"

static int shell_readline(struct shell_context_s *context, char *line,
                          size_t capacity)
{
  size_t length = 0;
  int previous_cr = 0;
  int overflow = 0;

  for (;;)
    {
      char ch;
      int ret = context->io->read_char(context->io->arg, &ch);

      if (ret < 0)
        {
          return ret;
        }

      if (previous_cr && ch == '\n')
        {
          previous_cr = 0;
          continue;
        }

      previous_cr = ch == '\r';
      if (ch == '\r' || ch == '\n')
        {
          shell_puts(context, "\n");
          line[length] = '\0';
          return 0;
        }

      if (ch == '\b' || ch == 0x7f)
        {
          if (length > 0)
            {
              length--;
              shell_puts(context, "\b \b");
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
          shell_putc(context, ch);
        }
      else if (!overflow)
        {
          shell_putc(context, '\a');
          overflow = 1;
        }
    }
}

int sinxos_shell_run(const struct sinxos_shell_io_s *io)
{
  char line[SHELL_LINE_SIZE];
  struct shell_context_s context = { io, 1 };
  int ret;

  if (io == NULL || io->read_char == NULL || io->write == NULL ||
      io->prompt == NULL)
    {
      return -EINVAL;
    }

  if (getenv("HOME") == NULL && setenv("HOME", "/", 0) < 0)
    {
      shell_error(&context, "shell", "HOME", errno);
      return -1;
    }

  while (context.running)
    {
      shell_puts(&context, io->prompt);
      ret = shell_readline(&context, line, sizeof(line));
      if (ret < 0)
        {
          shell_puts(&context, "shell: input error\n");
          return ret;
        }

      shell_execute_line(line, &context);
    }

  return 0;
}
