/****************************************************************************
 * libs/shell/shell_cmd_path.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/string.h"

#include "shell_internal.h"

static void shell_print_basename(struct shell_context_s *context,
                                 const char *path, const char *suffix)
{
  size_t length = strlen(path);
  size_t start;
  size_t basename_length;

  while (length > 1 && path[length - 1] == '/')
    {
      length--;
    }

  if (length == 1 && path[0] == '/')
    {
      start = 0;
      basename_length = 1;
    }
  else
    {
      start = length;
      while (start > 0 && path[start - 1] != '/')
        {
          start--;
        }

      basename_length = length - start;
    }

  if (suffix != NULL)
    {
      size_t suffix_length = strlen(suffix);

      if (suffix_length < basename_length &&
          memcmp(path + start + basename_length - suffix_length,
                 suffix, suffix_length) == 0)
        {
          basename_length -= suffix_length;
        }
    }

  shell_write(context, path + start, basename_length);
  shell_puts(context, "\n");
}

int shell_cmd_basename(int argc, char *argv[],
                       struct shell_context_s *context)
{
  if (argc < 2 || argc > 3)
    {
      shell_puts(context, "Usage: basename path [suffix]\n");
      return -1;
    }

  shell_print_basename(context, argv[1], argc == 3 ? argv[2] : NULL);
  return 0;
}

int shell_cmd_dirname(int argc, char *argv[],
                      struct shell_context_s *context)
{
  const char *path;
  size_t length;
  size_t slash;

  if (argc != 2)
    {
      shell_puts(context, "Usage: dirname path\n");
      return -1;
    }

  path = argv[1];
  length = strlen(path);
  while (length > 1 && path[length - 1] == '/')
    {
      length--;
    }

  if (length == 0)
    {
      shell_puts(context, ".\n");
      return 0;
    }

  if (length == 1 && path[0] == '/')
    {
      shell_puts(context, "/\n");
      return 0;
    }

  slash = length;
  while (slash > 0 && path[slash - 1] != '/')
    {
      slash--;
    }

  if (slash == 0)
    {
      shell_puts(context, ".\n");
    }
  else if (slash == 1)
    {
      shell_puts(context, "/\n");
    }
  else
    {
      while (slash > 1 && path[slash - 2] == '/')
        {
          slash--;
        }

      shell_write(context, path, slash - 1);
      shell_puts(context, "\n");
    }

  return 0;
}
