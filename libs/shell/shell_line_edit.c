/****************************************************************************
 * libs/shell/shell_line_edit.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "shell_internal.h"

static void shell_line_copy(char *destination, size_t capacity,
                            const char *source)
{
  size_t i = 0;

  while (i + 1 < capacity && source[i] != '\0')
    {
      destination[i] = source[i];
      i++;
    }

  destination[i] = '\0';
}

void shell_line_editor_init(struct shell_line_editor_s *editor, char *buffer,
                            size_t capacity)
{
  editor->buffer = buffer;
  editor->capacity = capacity;
  editor->length = 0;
  editor->cursor = 0;
  editor->overflow = 0;
  buffer[0] = '\0';
}

void shell_line_editor_replace(struct shell_context_s *context,
                               struct shell_line_editor_s *editor,
                               const char *replacement)
{
  size_t old_length = editor->length;
  size_t i;

  shell_line_copy(editor->buffer, editor->capacity, replacement);
  editor->length = 0;
  while (editor->buffer[editor->length] != '\0')
    {
      editor->length++;
    }

  shell_putc(context, '\r');
  shell_puts(context, context->io->prompt);
  shell_write(context, editor->buffer, editor->length);

  for (i = editor->length; i < old_length; i++)
    {
      shell_putc(context, ' ');
    }

  for (i = editor->length; i < old_length; i++)
    {
      shell_putc(context, '\b');
    }

  editor->cursor = editor->length;
  editor->overflow = 0;
}

void shell_line_editor_left(struct shell_context_s *context,
                            struct shell_line_editor_s *editor)
{
  if (editor->cursor > 0)
    {
      shell_putc(context, '\b');
      editor->cursor--;
    }
}

void shell_line_editor_right(struct shell_context_s *context,
                             struct shell_line_editor_s *editor)
{
  if (editor->cursor < editor->length)
    {
      shell_putc(context, editor->buffer[editor->cursor]);
      editor->cursor++;
    }
}

void shell_line_editor_home(struct shell_context_s *context,
                            struct shell_line_editor_s *editor)
{
  while (editor->cursor > 0)
    {
      shell_putc(context, '\b');
      editor->cursor--;
    }
}

void shell_line_editor_end(struct shell_context_s *context,
                           struct shell_line_editor_s *editor)
{
  shell_write(context, editor->buffer + editor->cursor,
              editor->length - editor->cursor);
  editor->cursor = editor->length;
}

int shell_line_editor_insert(struct shell_context_s *context,
                             struct shell_line_editor_s *editor, char ch)
{
  size_t i;

  if (editor->length >= editor->capacity - 1)
    {
      editor->overflow = 1;
      return 0;
    }

  for (i = editor->length + 1; i > editor->cursor; i--)
    {
      editor->buffer[i] = editor->buffer[i - 1];
    }

  editor->buffer[editor->cursor] = ch;
  editor->length++;
  editor->cursor++;

  shell_putc(context, ch);
  shell_write(context, editor->buffer + editor->cursor,
              editor->length - editor->cursor);
  for (i = editor->cursor; i < editor->length; i++)
    {
      shell_putc(context, '\b');
    }

  return 1;
}

void shell_line_editor_backspace(struct shell_context_s *context,
                                 struct shell_line_editor_s *editor)
{
  size_t i;

  if (editor->cursor == 0)
    {
      return;
    }

  editor->cursor--;
  for (i = editor->cursor; i < editor->length; i++)
    {
      editor->buffer[i] = editor->buffer[i + 1];
    }

  editor->length--;
  editor->overflow = 0;
  shell_putc(context, '\b');
  shell_write(context, editor->buffer + editor->cursor,
              editor->length - editor->cursor);
  shell_putc(context, ' ');
  for (i = editor->cursor; i <= editor->length; i++)
    {
      shell_putc(context, '\b');
    }
}

void shell_line_editor_delete(struct shell_context_s *context,
                              struct shell_line_editor_s *editor)
{
  size_t i;

  if (editor->cursor == editor->length)
    {
      return;
    }

  for (i = editor->cursor; i < editor->length; i++)
    {
      editor->buffer[i] = editor->buffer[i + 1];
    }

  editor->length--;
  editor->overflow = 0;
  shell_write(context, editor->buffer + editor->cursor,
              editor->length - editor->cursor);
  shell_putc(context, ' ');
  for (i = editor->cursor; i <= editor->length; i++)
    {
      shell_putc(context, '\b');
    }
}
