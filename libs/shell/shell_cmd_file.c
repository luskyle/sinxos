/****************************************************************************
 * libs/shell/shell_cmd_file.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"
#include "sinxos/sys/stat.h"
#include "sinxos/unistd.h"

#include "shell_internal.h"

static int shell_copy_file(const char *source, const char *destination,
                           int *error)
{
  char buffer[SHELL_IO_BUFFER_SIZE];
  struct stat source_info;
  struct stat destination_info;
  int source_fd = -1;
  int destination_fd = -1;
  int result = -1;
  int samefile;
  bool created;

  *error = 0;
  source_fd = open(source, O_RDONLY);
  if (source_fd < 0)
    {
      *error = errno;
      return -1;
    }

  if (fstat(source_fd, &source_info) < 0)
    {
      *error = errno;
      goto out;
    }

  if (S_ISDIR(source_info.st_mode))
    {
      *error = EISDIR;
      goto out;
    }

  destination_fd = open(destination, O_WRONLY | O_CREAT | O_EXCL, 0666);
  created = destination_fd >= 0;
  if (destination_fd < 0 && errno == EEXIST)
    {
      destination_fd = open(destination, O_WRONLY);
    }

  if (destination_fd < 0)
    {
      *error = errno;
      goto out;
    }

  if (fstat(destination_fd, &destination_info) < 0)
    {
      *error = errno;
      goto out;
    }

  if (S_ISDIR(destination_info.st_mode))
    {
      *error = EISDIR;
      goto out;
    }

  if (!created)
    {
      samefile = fs_samefile(source_fd, destination_fd);
      if (samefile != 0)
        {
          *error = samefile < 0 ? -samefile : EINVAL;
          goto out;
        }
    }

  if (S_ISREG(destination_info.st_mode) && ftruncate(destination_fd, 0) < 0)
    {
      *error = errno;
      goto out;
    }

  for (;;)
    {
      ssize_t nread = read(source_fd, buffer, sizeof(buffer));

      if (nread < 0)
        {
          if (errno == EINTR)
            {
              continue;
            }

          *error = errno;
          goto out;
        }

      if (nread == 0)
        {
          result = 0;
          break;
        }

      for (ssize_t offset = 0; offset < nread;)
        {
          ssize_t nwritten = write(destination_fd, buffer + offset,
                                   (size_t)(nread - offset));

          if (nwritten < 0 && errno == EINTR)
            {
              continue;
            }

          if (nwritten <= 0)
            {
              *error = nwritten < 0 ? errno : EIO;
              goto out;
            }

          offset += nwritten;
        }
    }

out:
  if (destination_fd >= 0 && close(destination_fd) < 0 && *error == 0)
    {
      *error = errno;
      result = -1;
    }

  if (source_fd >= 0 && close(source_fd) < 0 && *error == 0)
    {
      *error = errno;
      result = -1;
    }

  return *error == 0 ? result : -1;
}

int shell_cmd_cp(int argc, char *argv[], struct shell_context_s *context)
{
  int first = 1;
  int end_options = 0;
  int error;

  if (argc > 1 && strcmp(argv[1], "--") == 0)
    {
      first++;
      end_options = 1;
    }

  if (argc - first != 2 ||
      (!end_options &&
       (argv[first][0] == '-' || argv[first + 1][0] == '-')))
    {
      shell_puts(context, "Usage: cp [--] source destination\n");
      return -1;
    }

  if (shell_copy_file(argv[first], argv[first + 1], &error) < 0)
    {
      shell_error(context, "cp", argv[first], error);
      return -1;
    }

  return 0;
}

int shell_cmd_mv(int argc, char *argv[], struct shell_context_s *context)
{
  int first = 1;
  int end_options = 0;

  if (argc > 1 && strcmp(argv[1], "--") == 0)
    {
      first++;
      end_options = 1;
    }

  if (argc - first != 2 ||
      (!end_options &&
       (argv[first][0] == '-' || argv[first + 1][0] == '-')))
    {
      shell_puts(context, "Usage: mv [--] source destination\n");
      return -1;
    }

  if (rename(argv[first], argv[first + 1]) < 0)
    {
      shell_error(context, "mv", argv[first + 1], errno);
      return -1;
    }

  return 0;
}

int shell_cmd_rm(int argc, char *argv[], struct shell_context_s *context)
{
  int first = 1;
  int force = 0;
  int result = 0;

  while (first < argc && argv[first][0] == '-' &&
         strcmp(argv[first], "--") != 0)
    {
      if (strcmp(argv[first], "-f") != 0)
        {
          shell_puts(context, "Usage: rm [-f] [--] file...\n");
          return -1;
        }

      force = 1;
      first++;
    }

  if (first < argc && strcmp(argv[first], "--") == 0)
    {
      first++;
    }

  if (first >= argc)
    {
      shell_puts(context, "Usage: rm [-f] file...\n");
      return -1;
    }

  for (; first < argc; first++)
    {
      if (unlink(argv[first]) < 0)
        {
          if (force && errno == ENOENT)
            {
              continue;
            }

          shell_error(context, "rm", argv[first], errno);
          result = -1;
        }
    }

  return result;
}

int shell_cmd_rmdir(int argc, char *argv[], struct shell_context_s *context)
{
  int result = 0;
  int first = 1;
  int end_options = 0;

  if (first < argc && strcmp(argv[first], "--") == 0)
    {
      first++;
      end_options = 1;
    }

  if (first >= argc)
    {
      shell_puts(context, "Usage: rmdir [--] directory...\n");
      return -1;
    }

  for (; first < argc; first++)
    {
      if (!end_options && argv[first][0] == '-')
        {
          shell_puts(context, "Usage: rmdir [--] directory...\n");
          result = -1;
          continue;
        }

      if (rmdir(argv[first]) < 0)
        {
          shell_error(context, "rmdir", argv[first], errno);
          result = -1;
        }
    }

  return result;
}
