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
  struct shell_line_editor_s editor;
  int escape_state = 0;
  int escape_parameter = -1;

  shell_line_editor_init(&editor, line, capacity);

  for (;;)
    {
      char ch;
      int ret = context->io->read_char(context->io->arg, &ch);

      if (ret < 0)
        {
          return ret;
        }

      if (context->skip_lf && ch == '\n')
        {
          context->skip_lf = 0;
          continue;
        }

      context->skip_lf = 0;
      if (ch == '\r' || ch == '\n')
        {
          context->skip_lf = ch == '\r';
          shell_puts(context, "\n");
          if (editor.overflow)
            {
              shell_puts(context, "shell: input line too long\n");
            }
          else
            {
              shell_history_add(history, line);
            }

          history->browsing = 0;
          history->offset = 0;
          return editor.overflow ? 1 : 0;
        }

      if (escape_state == 1)
        {
          if (ch == '[')
            {
              escape_state = 2;
              escape_parameter = -1;
              continue;
            }
          else if (ch == 'O')
            {
              escape_state = 3;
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
          else if (code >= '0' && code <= '9')
            {
              if (escape_parameter < 0)
                {
                  escape_parameter = 0;
                }

              if (escape_parameter < 1000)
                {
                  escape_parameter = escape_parameter * 10 + code - '0';
                }
            }
          else if (code >= 0x40 && code <= 0x7e)
            {
              escape_state = 0;
              if (ch == 'A')
                {
                  shell_history_up(context, history, &editor);
                }
              else if (ch == 'B')
                {
                  shell_history_down(context, history, &editor);
                }
              else if (ch == 'C')
                {
                  shell_line_editor_right(context, &editor);
                }
              else if (ch == 'D')
                {
                  shell_line_editor_left(context, &editor);
                }
              else if (ch == 'H' ||
                       (ch == '~' &&
                        (escape_parameter == 1 || escape_parameter == 7)))
                {
                  shell_line_editor_home(context, &editor);
                }
              else if (ch == 'F' ||
                       (ch == '~' &&
                        (escape_parameter == 4 || escape_parameter == 8)))
                {
                  shell_line_editor_end(context, &editor);
                }
              else if (ch == '~' && escape_parameter == 3)
                {
                  shell_line_editor_delete(context, &editor);
                }
            }

          continue;
        }
      else if (escape_state == 3)
        {
          escape_state = 0;
          if (ch == 'H')
            {
              shell_line_editor_home(context, &editor);
            }
          else if (ch == 'F')
            {
              shell_line_editor_end(context, &editor);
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
          shell_line_editor_backspace(context, &editor);
          continue;
        }

      if (ch == 0x01)
        {
          shell_line_editor_home(context, &editor);
          continue;
        }

      if (ch == 0x05)
        {
          shell_line_editor_end(context, &editor);
          continue;
        }

      if ((unsigned char)ch < ' ')
        {
          continue;
        }

      {
        int was_overflow = editor.overflow;

        if (!shell_line_editor_insert(context, &editor, ch) &&
            !was_overflow)
          {
            shell_putc(context, '\a');
          }
      }
    }
}

int sinxos_shell_run(const struct sinxos_shell_io_s *io)
{
  char line[SHELL_LINE_SIZE];
  struct shell_context_s context = { io, 1, 0 };
  struct shell_history_s history = { 0 };
  int ret;

  if (io == NULL || io->read_char == NULL || io->write == NULL ||
      io->prompt == NULL || shell_validate_commands(io) != 0)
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

      if (ret == 0)
        {
          shell_execute_line(line, &context);
        }
    }

  shell_history_destroy(&history);
  return 0;
}
