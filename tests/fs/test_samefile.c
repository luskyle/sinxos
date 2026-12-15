/****************************************************************************
 * tests/fs/test_samefile.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"

#define CHECK(condition) do { if (!(condition)) return 1; } while (0)

static struct file g_files[2];
static int g_acquired;
#ifdef CONFIG_FS_REFCOUNT
static int g_released;
#endif

int fs_getfilep(int fd, FAR struct file **filep)
{
  if (fd < 0 || fd >= 2)
    {
      return -EBADF;
    }

  *filep = &g_files[fd];
  g_acquired++;
  return 0;
}

#ifdef CONFIG_FS_REFCOUNT
int fs_putfilep(FAR struct file *filep)
{
  (void)filep;
  g_released++;
  return 0;
}
#endif

#ifndef CONFIG_DISABLE_MOUNTPOINT
static int g_comparison;

static int compare_files(FAR const struct file *left,
                          FAR const struct file *right)
{
  (void)left;
  (void)right;
  return g_comparison;
}

static const struct mountpt_operations g_operations =
{
  .samefile = compare_files
};

static const struct mountpt_operations g_unsupported = {0};
#endif

int main(void)
{
  struct inode first = {0};
  struct inode second = {0};

  CHECK(file_samefile(NULL, &g_files[0]) == -EBADF);
  CHECK(file_samefile(&g_files[0], NULL) == -EBADF);
  CHECK(file_samefile(&g_files[0], &g_files[0]) == -EBADF);
  g_files[0].f_inode = &first;
  CHECK(file_samefile(&g_files[0], &g_files[1]) == -EBADF);
  g_files[1].f_inode = &second;
  CHECK(file_samefile(&g_files[0], &g_files[1]) == 0);
  g_files[1].f_inode = &first;
  CHECK(file_samefile(&g_files[0], &g_files[1]) == 1);
  CHECK(file_samefile(&g_files[0], &g_files[0]) == 1);

#ifndef CONFIG_DISABLE_MOUNTPOINT
  first.i_flags = FSNODEFLAG_TYPE_MOUNTPT;
  CHECK(file_samefile(&g_files[0], &g_files[1]) == -ENOSYS);
  first.u.i_mops = &g_unsupported;
  CHECK(file_samefile(&g_files[0], &g_files[1]) == -ENOSYS);
  first.u.i_mops = &g_operations;
  g_comparison = 0;
  CHECK(file_samefile(&g_files[0], &g_files[1]) == 0);
  g_comparison = 1;
  CHECK(file_samefile(&g_files[0], &g_files[1]) == 1);
  g_comparison = -EIO;
  CHECK(file_samefile(&g_files[0], &g_files[1]) == -EIO);
#endif

  CHECK(fs_samefile(-1, 0) == -EBADF);
  CHECK(g_acquired == 0);
  CHECK(fs_samefile(0, -1) == -EBADF);
  CHECK(g_acquired == 1);
#ifdef CONFIG_FS_REFCOUNT
  CHECK(g_released == 1);
#endif
  CHECK(fs_samefile(0, 0) == 1);
  CHECK(g_acquired == 3);
#ifdef CONFIG_FS_REFCOUNT
  CHECK(g_released == 3);
#endif
  g_files[1].f_inode = &second;
  CHECK(fs_samefile(0, 1) == 0);
  CHECK(g_acquired == 5);
#ifdef CONFIG_FS_REFCOUNT
  CHECK(g_released == 5);
#endif
#ifndef CONFIG_DISABLE_MOUNTPOINT
  g_files[1].f_inode = &first;
  CHECK(fs_samefile(0, 1) == -EIO);
  CHECK(g_acquired == 7);
#ifdef CONFIG_FS_REFCOUNT
  CHECK(g_released == 7);
#endif
#endif
  return 0;
}
