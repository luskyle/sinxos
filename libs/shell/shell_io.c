/****************************************************************************
 * libs/shell/shell_io.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"

#include "shell_internal.h"

void shell_write(struct shell_context_s *context, const char *data,
                 size_t length)
{
  context->io->write(context->io->arg, data, length);
}

void shell_puts(struct shell_context_s *context, const char *text)
{
  size_t length = 0;

  while (text[length] != '\0')
    {
      length++;
    }

  shell_write(context, text, length);
}

void shell_putc(struct shell_context_s *context, char ch)
{
  shell_write(context, &ch, 1);
}

void shell_put_uint(struct shell_context_s *context,
                    unsigned long long value)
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
      shell_putc(context, digits[--count]);
    }
}

static const char *shell_error_text(int error)
{
  switch (error)
    {
      case EACCES:
        return "Permission denied";
      case EEXIST:
        return "File exists";
      case EINVAL:
        return "Invalid argument";
      case ENODEV:
        return "No such device";
      case EIO:
        return "I/O error";
      case EISDIR:
        return "Is a directory";
      case ENAMETOOLONG:
        return "File name too long";
      case ENOENT:
        return "No such file or directory";
      case ENOMEM:
        return "Out of memory";
      case ENOSPC:
        return "No space left";
      case ENOSYS:
        return "Not supported";
      case ENOTDIR:
        return "Not a directory";
      case ENOTEMPTY:
        return "Directory not empty";
      case EROFS:
        return "Read-only filesystem";
      default:
        return "Unknown error";
    }
}

void shell_error(struct shell_context_s *context, const char *command,
                 const char *path, int error)
{
  shell_puts(context, command);
  shell_puts(context, ": ");
  if (path != NULL)
    {
      shell_puts(context, path);
      shell_puts(context, ": ");
    }

  shell_puts(context, shell_error_text(error));
  shell_puts(context, " (");
  shell_put_uint(context, (unsigned long long)error);
  shell_puts(context, ")\n");
}
