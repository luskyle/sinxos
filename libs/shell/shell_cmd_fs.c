/****************************************************************************
 * libs/shell/shell_cmd_fs.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/dirent.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/string.h"
#include "sinxos/stdlib.h"
#include "sinxos/sys/stat.h"
#include "sinxos/unistd.h"

#include "shell_internal.h"

int shell_cmd_pwd(int argc, char *argv[], struct shell_context_s *context)
{
  char path[SHELL_PATH_SIZE];

  (void)argv;

  if (argc != 1)
    {
      shell_puts(context, "Usage: pwd\n");
      return -1;
    }

  if (getcwd(path, sizeof(path)) == NULL)
    {
      shell_error(context, "pwd", NULL, errno);
      return -1;
    }

  shell_puts(context, path);
  shell_puts(context, "\n");
  return 0;
}

int shell_cmd_cd(int argc, char *argv[], struct shell_context_s *context)
{
  const char *path;
  char cwd[SHELL_PATH_SIZE];

  if (argc > 2)
    {
      shell_puts(context, "Usage: cd [directory]\n");
      return -1;
    }

  path = argc == 2 ? argv[1] : getenv("HOME");
  if (path == NULL || path[0] == '\0')
    {
      shell_puts(context, "cd: HOME is not set\n");
      return -1;
    }

  if (chdir(path) < 0)
    {
      shell_error(context, "cd", path, errno);
      return -1;
    }

  if (getcwd(cwd, sizeof(cwd)) == NULL)
    {
      shell_error(context, "cd", NULL, errno);
      return -1;
    }

  if (setenv("PWD", cwd, 1) < 0)
    {
      shell_error(context, "cd", NULL, errno);
      return -1;
    }

  return 0;
}

int shell_cmd_ls(int argc, char *argv[], struct shell_context_s *context)
{
  char cwd[SHELL_PATH_SIZE];
  const char *path;
  DIR *directory;
  struct dirent *entry;
  int error = 0;

  if (argc > 2)
    {
      shell_puts(context, "Usage: ls [directory]\n");
      return -1;
    }

  if (argc == 1)
    {
      if (getcwd(cwd, sizeof(cwd)) == NULL)
        {
          shell_error(context, "ls", NULL, errno);
          return -1;
        }

      path = cwd;
    }
  else
    {
      path = argv[1];
    }

  directory = opendir(path);
  if (directory == NULL)
    {
      shell_error(context, "ls", path, errno);
      return -1;
    }

  for (;;)
    {
      errno = 0;
      entry = readdir(directory);
      if (entry == NULL)
        {
          error = errno;
          break;
        }

      if (entry->d_name[0] != '.')
        {
          shell_puts(context, entry->d_name);
          shell_puts(context, "\n");
        }
    }

  if (closedir(directory) < 0 && error == 0)
    {
      error = errno;
    }

  if (error != 0)
    {
      shell_error(context, "ls", path, error);
      return -1;
    }

  return 0;
}

static int shell_cat_file(struct shell_context_s *context, const char *path)
{
  char buffer[SHELL_IO_BUFFER_SIZE];
  ssize_t nread;
  int fd;
  int error = 0;

  fd = open(path, O_RDONLY);
  if (fd < 0)
    {
      shell_error(context, "cat", path, errno);
      return -1;
    }

  while ((nread = read(fd, buffer, sizeof(buffer))) > 0)
    {
      shell_write(context, buffer, (size_t)nread);
    }

  if (nread < 0)
    {
      error = errno;
    }

  if (close(fd) < 0 && error == 0)
    {
      error = errno;
    }

  if (error != 0)
    {
      shell_error(context, "cat", path, error);
      return -1;
    }

  return 0;
}

int shell_cmd_cat(int argc, char *argv[], struct shell_context_s *context)
{
  int ret = 0;
  int i;

  if (argc < 2)
    {
      shell_puts(context, "Usage: cat file...\n");
      return -1;
    }

  for (i = 1; i < argc; i++)
    {
      if (shell_cat_file(context, argv[i]) < 0)
        {
          ret = -1;
        }
    }

  return ret;
}

int shell_cmd_mkdir(int argc, char *argv[], struct shell_context_s *context)
{
  int ret = 0;
  int i;

  if (argc < 2)
    {
      shell_puts(context, "Usage: mkdir directory...\n");
      return -1;
    }

  for (i = 1; i < argc; i++)
    {
      if (mkdir(argv[i], 0777) < 0)
        {
          shell_error(context, "mkdir", argv[i], errno);
          ret = -1;
        }
    }

  return ret;
}

int shell_cmd_touch(int argc, char *argv[], struct shell_context_s *context)
{
  int ret = 0;
  int i;

  if (argc < 2)
    {
      shell_puts(context, "Usage: touch file...\n");
      return -1;
    }

  for (i = 1; i < argc; i++)
    {
      int fd = open(argv[i], O_WRONLY | O_CREAT, 0666);

      if (fd < 0)
        {
          shell_error(context, "touch", argv[i], errno);
          ret = -1;
          continue;
        }

      if (close(fd) < 0)
        {
          shell_error(context, "touch", argv[i], errno);
          ret = -1;
        }
    }

  return ret;
}

#ifdef CONFIG_FS_FAT
static int shell_write_all(int fd, const char *data, size_t length)
{
  while (length > 0)
    {
      ssize_t written = write(fd, data, length);
      if (written < 0 && errno == EINTR)
        {
          continue;
        }

      if (written <= 0)
        {
          return written < 0 ? errno : EIO;
        }

      data += written;
      length -= written;
    }

  return 0;
}

int shell_cmd_writefile(int argc, char *argv[], struct shell_context_s *context)
{
  int fd;
  int error = 0;
  int first = 1;
  int flags = O_WRONLY | O_CREAT | O_TRUNC;
  int i;

  if (argc > 1 && strcmp(argv[1], "--append") == 0)
    {
      first++;
      flags = O_WRONLY | O_CREAT | O_APPEND;
    }

  if (argc < first + 2)
    {
      shell_puts(context, "Usage: writefile [--append] file text...\n");
      return -1;
    }

  fd = open(argv[first], flags, 0666);
  if (fd < 0)
    {
      shell_error(context, "writefile", argv[first], errno);
      return -1;
    }

  for (i = first + 1; i < argc && error == 0; i++)
    {
      if (i > first + 1)
        {
          error = shell_write_all(fd, " ", 1);
        }

      if (error == 0)
        {
          error = shell_write_all(fd, argv[i], strlen(argv[i]));
        }
    }

  if (error == 0)
    {
      error = shell_write_all(fd, "\n", 1);
    }

  if (error == 0 && fsync(fd) < 0)
    {
      error = errno;
    }

  if (close(fd) < 0 && error == 0)
    {
      error = errno;
    }

  if (error != 0)
    {
      shell_error(context, "writefile", argv[first], error);
      return -1;
    }

  return 0;
}
#endif
