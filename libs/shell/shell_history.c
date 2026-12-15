/****************************************************************************
 * libs/shell/shell_history.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/stdlib.h"

#include "shell_internal.h"

static void shell_copy_line(char *destination, size_t capacity,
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

static int shell_lines_equal(const char *left, const char *right)
{
  while (*left != '\0' && *left == *right)
    {
      left++;
      right++;
    }

  return *left == *right;
}

static const char *shell_history_get(const struct shell_history_s *history,
                                     size_t offset)
{
  size_t index = (history->next + SHELL_HISTORY_SIZE - 1 - offset) %
                 SHELL_HISTORY_SIZE;

  return history->entries[index];
}

int shell_history_init(struct shell_history_s *history)
{
  history->entries = calloc(SHELL_HISTORY_SIZE, sizeof(*history->entries));
  if (history->entries == NULL)
    {
      return -ENOMEM;
    }

  history->count = 0;
  history->next = 0;
  history->offset = 0;
  history->browsing = 0;
  return 0;
}

void shell_history_destroy(struct shell_history_s *history)
{
  free(history->entries);
  history->entries = NULL;
}

void shell_history_add(struct shell_history_s *history, const char *line)
{
  size_t previous;

  if (line[0] == '\0')
    {
      return;
    }

  if (history->count > 0)
    {
      previous = (history->next + SHELL_HISTORY_SIZE - 1) %
                 SHELL_HISTORY_SIZE;
      if (shell_lines_equal(history->entries[previous], line))
        {
          return;
        }
    }

  shell_copy_line(history->entries[history->next], SHELL_LINE_SIZE, line);
  history->next = (history->next + 1) % SHELL_HISTORY_SIZE;
  if (history->count < SHELL_HISTORY_SIZE)
    {
      history->count++;
    }
}

void shell_history_up(struct shell_context_s *context,
                      struct shell_history_s *history,
                      struct shell_line_editor_s *editor)
{
  if (history->count == 0)
    {
      return;
    }

  if (!history->browsing)
    {
      shell_copy_line(history->draft, sizeof(history->draft),
                      editor->buffer);
      history->draft_overflow = editor->overflow;
      history->offset = 0;
      history->browsing = 1;
    }
  else if (history->offset + 1 < history->count)
    {
      history->offset++;
    }

  shell_line_editor_replace(context, editor,
                            shell_history_get(history, history->offset));
}

void shell_history_down(struct shell_context_s *context,
                        struct shell_history_s *history,
                        struct shell_line_editor_s *editor)
{
  if (!history->browsing)
    {
      return;
    }

  if (history->offset == 0)
    {
      history->browsing = 0;
      shell_line_editor_replace(context, editor, history->draft);
      editor->overflow = history->draft_overflow;
    }
  else
    {
      history->offset--;
      shell_line_editor_replace(context, editor,
                                shell_history_get(history, history->offset));
    }
}
