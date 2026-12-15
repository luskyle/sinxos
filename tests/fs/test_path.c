/****************************************************************************
 * tests/fs/test_path.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdio.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/sys/stat.h"
#include "sinxos/unistd.h"

#include "libs/fs/inode/inode.h"

#define CHECK(c) do { if (!(c)) { \
  printf("Path test failed at %d: %s\n", __LINE__, #c); return 1; \
} } while (0)

static const struct
{
  const char *path;
  mode_t mode;
} g_nodes[] =
{
  {"/", S_IFDIR},
  {"/a", S_IFDIR},
  {"/a/dir", S_IFDIR},
  {"/a/file", S_IFREG},
  {"/a/final-link", S_IFLNK},
  {"/dev", S_IFDIR},
  {"/dev/console", S_IFCHR},
  {"/target", S_IFDIR},
  {"/target/dir", S_IFDIR},
  {"/link", S_IFLNK}
};

static int g_errno;
static int g_live;
static int g_allocations;
static int g_fail_after = -1;
static int g_final_lookups;
static int g_searches;
static bool g_inode_locked;
static bool g_lookup_under_lock;
static const char *g_cwd = "/a/dir";

int *__errno(void)
{
  return &g_errno;
}

void *kmm_malloc(size_t size)
{
  void *memory;

  g_allocations++;
  if (g_fail_after == 0)
    {
      set_errno(ENOMEM);
      return NULL;
    }

  if (g_fail_after > 0)
    {
      g_fail_after--;
    }

  memory = malloc(size);
  if (memory != NULL)
    {
      g_live++;
    }

  return memory;
}

void kmm_free(void *memory)
{
  if (memory != NULL)
    {
      g_live--;
      free(memory);
    }
}

char *getcwd(char *buffer, size_t size)
{
  if (strlen(g_cwd) >= size)
    {
      set_errno(ERANGE);
      return NULL;
    }

  strcpy(buffer, g_cwd);
  return buffer;
}

int lstat(const char *path, struct stat *buffer)
{
  size_t i;

  g_lookup_under_lock |= g_inode_locked;
  if (strcmp(path, "/a/final-link") == 0)
    {
      g_final_lookups++;
    }

  for (i = 0; i < sizeof(g_nodes) / sizeof(g_nodes[0]); i++)
    {
      if (strcmp(path, g_nodes[i].path) == 0)
        {
          memset(buffer, 0, sizeof(*buffer));
          buffer->st_mode = g_nodes[i].mode;
          return 0;
        }
    }

  set_errno(ENOENT);
  return -1;
}

ssize_t readlink(const char *path, char *buffer, size_t size)
{
  const char *target = "/target/dir";
  size_t len = strlen(target);

  if (strcmp(path, "/link") != 0 || len > size)
    {
      set_errno(EINVAL);
      return -1;
    }

  memcpy(buffer, target, len);
  return (ssize_t)len;
}

void inode_rlock(void)
{
  g_inode_locked = true;
}

void inode_runlock(void)
{
  g_inode_locked = false;
}

int inode_search(struct inode_search_s *desc)
{
  (void)desc;
  g_searches++;
  return -ENOENT;
}

static int normalize(const char *path, const char *expected, int status)
{
  struct inode_search_s desc;
  int ret;

  SETUP_SEARCH(&desc, path, true);
  set_errno(EBUSY);
  ret = inode_normalizepath(&desc);
  CHECK(ret == status);
  CHECK(get_errno() == EBUSY);
  if (status == 0 && expected != NULL)
    {
      CHECK(desc.buffer != NULL);
      CHECK(strcmp(desc.path, expected) == 0);
    }
  else
    {
      CHECK(desc.buffer == NULL);
      CHECK(desc.path == path);
    }

  CHECK(desc.nofollow);
  RELEASE_SEARCH(&desc);
  CHECK(g_live == 0);
  return 0;
}

int main(void)
{
  struct inode_search_s desc;
  char longpath[PATH_MAX + 1];
  int before;
  int i;

  CHECK(normalize("/a/../new", "/new", 0) == 0);
  CHECK(normalize("/a/dir/.", "/a/dir/", 0) == 0);
  CHECK(normalize("/a/dir/..", "/a/", 0) == 0);
  CHECK(normalize("/../../", "/", 0) == 0);
  CHECK(normalize("../file", "/a/file", 0) == 0);
  CHECK(normalize("./new", "/a/dir/new", 0) == 0);
  CHECK(normalize("/a//dir/../new//", "/a/new/", 0) == 0);
  CHECK(normalize("/a/./final-link", "/a/final-link", 0) == 0);
  CHECK(g_final_lookups == 0);
  CHECK(normalize("/dev/../a/file", "/a/file", 0) == 0);
  CHECK(normalize("/a/missing/../new", NULL, -ENOENT) == 0);
  CHECK(normalize("/a/file/../new", NULL, -ENOTDIR) == 0);
  CHECK(normalize("/dev/console/.", NULL, -ENOTDIR) == 0);
#ifdef CONFIG_PSEUDOFS_SOFTLINKS
  CHECK(normalize("/link/../new", "/target/new", 0) == 0);
#endif

  before = g_allocations;
  CHECK(normalize("/a/.hidden", NULL, 0) == 0);
  CHECK(g_allocations == before);
  CHECK(normalize("", NULL, -ENOENT) == 0);
  CHECK(normalize(NULL, NULL, -EINVAL) == 0);
  memset(longpath, 'a', PATH_MAX);
  longpath[PATH_MAX] = '\0';
  CHECK(normalize(longpath, NULL, -ENAMETOOLONG) == 0);

  longpath[0] = '/';
  longpath[PATH_MAX - 3] = '\0';
  g_cwd = longpath;
  CHECK(normalize("./new", NULL, -ENAMETOOLONG) == 0);
  g_cwd = "/a/dir";

  for (i = 0; i < 2; i++)
    {
      g_fail_after = i;
      CHECK(normalize("/a/../new", NULL, -ENOMEM) == 0);
    }

  g_fail_after = -1;
  SETUP_SEARCH(&desc, "/a/missing/../new", true);
  CHECK(inode_find(&desc) == -ENOENT);
  CHECK(!desc.path_valid);
  CHECK(g_searches == 0);
  RELEASE_SEARCH(&desc);
  SETUP_SEARCH(&desc, "/a/../new", true);
  CHECK(inode_find(&desc) == -ENOENT);
  CHECK(desc.path_valid);
  CHECK(g_searches == 1);
  CHECK(!g_lookup_under_lock);
  RELEASE_SEARCH(&desc);
  CHECK(g_live == 0);
  CHECK(inode_path_dot("/a/./") == 1);
  CHECK(inode_path_dot("/a/..//") == 2);
  CHECK(inode_path_dot("/a/.hidden") == 0);
  return 0;
}
