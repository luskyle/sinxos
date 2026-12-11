/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_sd_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/crc32.h"
#include "sinxos/sys/mount.h"

#include "raspi4b_sd.h"

int raspi4b_sd_selftest(struct raspi4b_sd_test_result_s *result)
{
  struct inode *inode;
  struct geometry geometry;
  unsigned char buffer[1024];
  ssize_t nread;
  int ret;
  int close_ret;

  if (result == NULL)
    {
      return -EINVAL;
    }

  ret = raspi4b_sd_register();
  if (ret < 0)
    {
      return ret;
    }

  ret = open_blockdriver("/dev/mmcsd0", 0, &inode);
  if (ret != -EACCES)
    {
      if (ret == 0)
        {
          close_blockdriver(inode);
        }

      return -EIO;
    }

  ret = open_blockdriver("/dev/mmcsd0", MS_RDONLY, &inode);
  if (ret < 0)
    {
      return ret;
    }

  ret = inode->u.i_bops->geometry(inode, &geometry);
  if (ret < 0 || !geometry.geo_available || geometry.geo_writeenabled ||
      geometry.geo_sectorsize != 512 || geometry.geo_nsectors < 2)
    {
      ret = ret < 0 ? ret : -EIO;
      goto out;
    }

  result->sectors = geometry.geo_nsectors;
  nread = inode->u.i_bops->read(inode, buffer, 0, 1);
  if (nread != 1)
    {
      ret = nread < 0 ? (int)nread : -EIO;
      goto out;
    }

  result->first_crc = crc32part(buffer, 512, 0xffffffffu) ^
                      0xffffffffu;
  nread = inode->u.i_bops->read(inode, buffer, 0, 2);
  if (nread != 2 ||
      (crc32part(buffer, 512, 0xffffffffu) ^ 0xffffffffu) != result->first_crc)
    {
      ret = nread < 0 ? (int)nread : -EIO;
      goto out;
    }

  result->second_crc = crc32part(buffer + 512, 512, 0xffffffffu) ^
                       0xffffffffu;
  nread = inode->u.i_bops->read(inode, buffer, geometry.geo_nsectors - 1, 1);
  if (nread != 1)
    {
      ret = nread < 0 ? (int)nread : -EIO;
      goto out;
    }

  result->last_crc = crc32part(buffer, 512, 0xffffffffu) ^
                     0xffffffffu;
  if (inode->u.i_bops->read(inode, buffer, geometry.geo_nsectors, 1) !=
      -EINVAL ||
      inode->u.i_bops->read(inode, buffer, geometry.geo_nsectors - 1, 2) !=
      -EINVAL ||
      inode->u.i_bops->read(inode, buffer, geometry.geo_nsectors, 0) != 0)
    {
      ret = -EIO;
    }

out:
  close_ret = close_blockdriver(inode);
  return ret < 0 ? ret : close_ret;
}
