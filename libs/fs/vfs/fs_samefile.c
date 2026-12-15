/****************************************************************************
 * libs/fs/vfs/fs_samefile.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"

int file_samefile(FAR const struct file *left,
                  FAR const struct file *right)
{
  FAR struct inode *inode;

  if (left == NULL || right == NULL ||
      left->f_inode == NULL || right->f_inode == NULL)
    {
      return -EBADF;
    }

  if (left == right)
    {
      return 1;
    }

  inode = left->f_inode;
  if (inode != right->f_inode)
    {
      return 0;
    }

#ifndef CONFIG_DISABLE_MOUNTPOINT
  if (INODE_IS_MOUNTPT(inode))
    {
      if (inode->u.i_mops == NULL || inode->u.i_mops->samefile == NULL)
        {
          return -ENOSYS;
        }

      return inode->u.i_mops->samefile(left, right);
    }
#endif

  return 1;
}

int fs_samefile(int leftfd, int rightfd)
{
  FAR struct file *left;
  FAR struct file *right;
  int ret;

  ret = fs_getfilep(leftfd, &left);
  if (ret < 0)
    {
      return ret;
    }

  ret = fs_getfilep(rightfd, &right);
  if (ret >= 0)
    {
      ret = file_samefile(left, right);
      fs_putfilep(right);
    }

  fs_putfilep(left);
  return ret;
}
