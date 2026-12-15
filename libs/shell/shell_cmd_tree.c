/****************************************************************************
 * libs/shell/shell_cmd_tree.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/dirent.h"
#include "sinxos/errno.h"
#include "sinxos/stdint.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/sys/stat.h"

#include "shell_internal.h"

struct tree_frame_s
{
  struct tree_frame_s *parent;
  DIR *directory;
  struct dirent next;
  char *path;
  char *prefix;
  int has_next;
  char storage[];
};

static int tree_advance(struct tree_frame_s *frame)
{
  struct dirent *entry;

  for (;;)
    {
      errno = 0;
      entry = readdir(frame->directory);
      if (entry == NULL)
        {
          frame->has_next = 0;
          return errno == 0 ? 0 : -errno;
        }

      if (entry->d_name[0] != '.')
        {
          frame->next = *entry;
          frame->has_next = 1;
          return 0;
        }
    }
}

static struct tree_frame_s *
tree_open(struct shell_context_s *context, struct tree_frame_s *parent,
          const char *path)
{
  struct tree_frame_s *frame;
  size_t path_length = strlen(path);
  size_t prefix_length = parent == NULL ? 0 : strlen(parent->prefix);
  size_t extra = parent == NULL ? 0 : 4;

  if (path_length > SIZE_MAX - sizeof(*frame) - 2 - extra ||
      prefix_length > SIZE_MAX - sizeof(*frame) - 2 - extra - path_length)
    {
      shell_error(context, "tree", path, ENAMETOOLONG);
      return NULL;
    }

  frame = malloc(sizeof(*frame) + path_length + prefix_length + extra + 2);
  if (frame == NULL)
    {
      shell_error(context, "tree", path, ENOMEM);
      return NULL;
    }

  frame->parent = parent;
  frame->path = frame->storage;
  frame->prefix = frame->storage + path_length + 1;
  memcpy(frame->path, path, path_length + 1);
  if (parent == NULL)
    {
      frame->prefix[0] = '\0';
    }
  else
    {
      memcpy(frame->prefix, parent->prefix, prefix_length);
      memcpy(frame->prefix + prefix_length,
             parent->has_next ? "|   " : "    ", 5);
    }

  frame->directory = opendir(frame->path);
  if (frame->directory == NULL)
    {
      int error = errno;

      shell_error(context, "tree", frame->path, error);
      free(frame);
      return NULL;
    }

  frame->has_next = 0;
  return frame;
}

static char *tree_child_path(const char *parent, const char *name)
{
  size_t parent_length = strlen(parent);
  size_t name_length = strlen(name);
  int separator = parent_length > 0 && parent[parent_length - 1] != '/';
  char *path;

  if (parent_length > SIZE_MAX - name_length - (size_t)separator - 1)
    {
      errno = ENAMETOOLONG;
      return NULL;
    }

  path = malloc(parent_length + name_length + (size_t)separator + 1);
  if (path == NULL)
    {
      errno = ENOMEM;
      return NULL;
    }

  memcpy(path, parent, parent_length);
  if (separator)
    {
      path[parent_length++] = '/';
    }

  memcpy(path + parent_length, name, name_length + 1);
  return path;
}

int shell_cmd_tree(int argc, char *argv[], struct shell_context_s *context)
{
  const char *root;
  char *resolved;
  struct tree_frame_s *frame;
  unsigned long long directories = 0;
  unsigned long long files = 0;
  int result = 0;
  int ret;

  if (argc > 2)
    {
      shell_puts(context, "Usage: tree [DIRECTORY]\n");
      return -1;
    }

  root = argc == 2 ? argv[1] : ".";
  resolved = realpath(root, NULL);
  if (resolved == NULL)
    {
      shell_error(context, "tree", root, errno);
      return -1;
    }

  frame = tree_open(context, NULL, resolved);
  free(resolved);
  if (frame == NULL)
    {
      return -1;
    }

  shell_puts(context, root);
  shell_putc(context, '\n');
  ret = tree_advance(frame);
  if (ret < 0)
    {
      shell_error(context, "tree", frame->path, -ret);
      result = -1;
    }

  while (frame != NULL)
    {
      struct tree_frame_s *parent;
      struct tree_frame_s *child;
      struct dirent entry;
      struct stat info;
      char *path;

      if (!frame->has_next)
        {
          parent = frame->parent;
          if (closedir(frame->directory) < 0)
            {
              shell_error(context, "tree", frame->path, errno);
              result = -1;
            }

          free(frame);
          frame = parent;
          continue;
        }

      entry = frame->next;
      ret = tree_advance(frame);
      if (ret < 0)
        {
          shell_error(context, "tree", frame->path, -ret);
          result = -1;
        }

      shell_puts(context, frame->prefix);
      shell_puts(context, frame->has_next ? "|-- " : "`-- ");
      shell_puts(context, entry.d_name);
      shell_putc(context, '\n');

      path = tree_child_path(frame->path, entry.d_name);
      if (path == NULL)
        {
          shell_error(context, "tree", frame->path, errno);
          result = -1;
          continue;
        }

      if (lstat(path, &info) < 0)
        {
          shell_error(context, "tree", path, errno);
          free(path);
          result = -1;
          continue;
        }

      if (!S_ISDIR(info.st_mode))
        {
          files++;
          free(path);
          continue;
        }

      directories++;
      child = tree_open(context, frame, path);
      free(path);
      if (child == NULL)
        {
          result = -1;
          continue;
        }

      frame = child;
      ret = tree_advance(frame);
      if (ret < 0)
        {
          shell_error(context, "tree", frame->path, -ret);
          result = -1;
        }
    }

  shell_putc(context, '\n');
  shell_put_uint(context, directories);
  shell_puts(context, directories == 1 ? " directory, " : " directories, ");
  shell_put_uint(context, files);
  shell_puts(context, files == 1 ? " file" : " files");
  shell_puts(context, result == 0 ? "\n" : " (incomplete)\n");
  return result;
}
