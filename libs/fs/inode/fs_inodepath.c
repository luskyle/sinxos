/****************************************************************************
 * libs/fs/inode/fs_inodepath.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/libc.h"
#include "sinxos/limits.h"
#include "sinxos/string.h"

#include "inode.h"

static bool inode_path_has_dot(FAR const char *path)
{
  FAR const char *end;
  size_t len;

  while (*path != '\0')
    {
      while (*path == '/')
        {
          path++;
        }

      end = path;
      while (*end != '\0' && *end != '/')
        {
          end++;
        }

      len = end - path;
      if (path[0] == '.' &&
          (len == 1 || (len == 2 && path[1] == '.')))
        {
          return true;
        }

      path = end;
    }

  return false;
}

int inode_path_dot(FAR const char *path)
{
  FAR const char *end;
  FAR const char *start;
  size_t len;

  if (path == NULL)
    {
      return 0;
    }

  end = path + strlen(path);
  while (end > path && end[-1] == '/')
    {
      end--;
    }

  start = end;
  while (start > path && start[-1] != '/')
    {
      start--;
    }

  len = end - start;
  if (len != 0 && start[0] == '.' &&
      (len == 1 || (len == 2 && start[1] == '.')))
    {
      return (int)len;
    }

  return 0;
}

int inode_normalizepath(FAR struct inode_search_s *desc)
{
  FAR const char *path = desc->path;
  FAR char *normalized;
  FAR char *parent = NULL;
  size_t len;
  size_t end;
  size_t start;
  size_t used;
  bool trailing;
  int saved_errno;
  int ret = OK;

  if (path == NULL)
    {
      return -EINVAL;
    }

  len = strnlen(path, PATH_MAX);
  if (len == 0)
    {
      return -ENOENT;
    }

  if (len == PATH_MAX)
    {
      return -ENAMETOOLONG;
    }

  if (!inode_path_has_dot(path))
    {
      return OK;
    }

  saved_errno = get_errno();
  normalized = fs_heap_malloc(PATH_MAX);
  if (normalized == NULL)
    {
      ret = -ENOMEM;
      goto out;
    }

  end = len;
  while (end > 0 && path[end - 1] == '/')
    {
      end--;
    }

  start = end;
  while (start > 0 && path[start - 1] != '/')
    {
      start--;
    }

  trailing = end < len || inode_path_dot(path) != 0;
  if (inode_path_dot(path) != 0)
    {
      if (lib_realpath(path, normalized, false) == NULL)
        {
          ret = -get_errno();
          goto out;
        }
    }
  else
    {
      parent = fs_heap_malloc(start + 1);
      if (parent == NULL)
        {
          ret = -ENOMEM;
          goto out;
        }

      memcpy(parent, path, start);
      parent[start] = '\0';

      /* Resolve only the directory prefix: the final name may be new or
       * a symlink that the operation must not follow.
       */

      if (lib_realpath(start == 0 ? "." : parent, normalized, false) == NULL)
        {
          ret = -get_errno();
          goto out;
        }

      used = strlen(normalized);
      if (used > 1)
        {
          normalized[used++] = '/';
        }

      if (used + end - start + trailing >= PATH_MAX)
        {
          ret = -ENAMETOOLONG;
          goto out;
        }

      memcpy(normalized + used, path + start, end - start);
      normalized[used + end - start] = '\0';
    }

  used = strlen(normalized);
  if (trailing && used > 1)
    {
      if (used + 1 >= PATH_MAX)
        {
          ret = -ENAMETOOLONG;
          goto out;
        }

      normalized[used++] = '/';
      normalized[used] = '\0';
    }

  fs_heap_free(desc->buffer);
  desc->buffer = normalized;
  desc->path = normalized;
  normalized = NULL;

out:
  fs_heap_free(parent);
  fs_heap_free(normalized);
  set_errno(saved_errno);
  return ret;
}
