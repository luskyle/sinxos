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
                          size_t capacity, struct shell_history_s *history)
{
  size_t length = 0;
  int escape_state = 0;
  int previous_cr = 0;
  int overflow = 0;

  line[0] = '\0';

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
          shell_history_add(history, line);
          history->browsing = 0;
          history->offset = 0;
          return 0;
        }

      if (escape_state == 1)
        {
          if (ch == '[')
            {
              escape_state = 2;
              continue;
            }

          escape_state = 0;
        }
      else if (escape_state == 2)
        {
          unsigned char code = (unsigned char)ch;

          if (code == 0x1b)
            {
              escape_state = 1;
            }
          else if (code >= 0x40 && code <= 0x7e)
            {
              escape_state = 0;
              if (ch == 'A')
                {
                  shell_history_up(context, history, line, &length,
                                   capacity);
                }
              else if (ch == 'B')
                {
                  shell_history_down(context, history, line, &length,
                                     capacity);
                }
            }

          continue;
        }

      if ((unsigned char)ch == 0x1b)
        {
          escape_state = 1;
          continue;
        }

      if (ch == '\b' || ch == 0x7f)
        {
          if (length > 0)
            {
              length--;
              line[length] = '\0';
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
          line[length] = '\0';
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
  struct shell_history_s history = { 0 };
  int ret;

  if (io == NULL || io->read_char == NULL || io->write == NULL ||
      io->prompt == NULL)
    {
      return -EINVAL;
    }

  ret = shell_history_init(&history);
  if (ret < 0)
    {
      shell_error(&context, "shell", "history", ENOMEM);
      return ret;
    }

  if (getenv("HOME") == NULL && setenv("HOME", "/", 0) < 0)
    {
      shell_error(&context, "shell", "HOME", errno);
      shell_history_destroy(&history);
      return -1;
    }

  while (context.running)
    {
      shell_puts(&context, io->prompt);
      ret = shell_readline(&context, line, sizeof(line), &history);
      if (ret < 0)
        {
          shell_puts(&context, "shell: input error\n");
          shell_history_destroy(&history);
          return ret;
        }

      shell_execute_line(line, &context);
    }

  shell_history_destroy(&history);
  return 0;
}
