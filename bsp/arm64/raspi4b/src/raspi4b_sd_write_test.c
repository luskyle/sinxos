/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_sd_write_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#ifndef CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP
#  error "SD write self-test is restricted to QEMU-only builds"
#endif

#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/string.h"

#include "raspi4b_sd.h"

int raspi4b_sd_write_selftest(uint64_t *sectors)
{
  static const char marker[] = "SINXOS QEMU DISPOSABLE SD WRITE TEST";
  unsigned char written[1024];
  unsigned char readback[1024];
  struct geometry geo;
  struct inode *inode;
  ssize_t transferred;
  unsigned int i;
  int ret;
  int close_ret;

  if (sectors == NULL)
    {
      return -EINVAL;
    }

  ret = raspi4b_sd_register();
  if (ret < 0)
    {
      return ret;
    }

  ret = open_blockdriver("/dev/mmcsd0", 0, &inode);
  if (ret < 0)
    {
      return ret;
    }

  ret = inode->u.i_bops->geometry(inode, &geo);
  if (ret < 0 || !geo.geo_available || geo.geo_nsectors < 3 ||
      geo.geo_sectorsize != 512)
    {
      ret = ret < 0 ? ret : -EIO;
      goto out;
    }

  *sectors = geo.geo_nsectors;
  transferred = inode->u.i_bops->read(inode, readback, 0, 1);
  if (transferred != 1)
    {
      ret = transferred < 0 ? (int)transferred : -EIO;
      goto out;
    }

  if ((geo.geo_nsectors != 131072 && geo.geo_nsectors != 8388608) ||
      memcmp(readback, marker, sizeof(marker)) != 0)
    {
      ret = -EPERM;
      goto out;
    }

  for (i = sizeof(marker); i < 512; i++)
    {
      if (readback[i] != 0)
        {
          ret = -EPERM;
          goto out;
        }
    }

  for (i = 0; i < sizeof(written); i++)
    {
      written[i] = (unsigned char)(i * 13u + i / 512u * 41u + 17u);
    }

  if (inode->u.i_bops->write(inode, written, geo.geo_nsectors, 1) != -EINVAL ||
      inode->u.i_bops->write(inode, written, geo.geo_nsectors - 1, 2) != -EINVAL)
    {
      ret = -EIO;
      goto out;
    }

  if (!geo.geo_writeenabled)
    {
      ret = inode->u.i_bops->write(inode, written, 0, 1) == -EROFS ? 0 : -EIO;
      goto out;
    }

  transferred = inode->u.i_bops->write(inode, written, geo.geo_nsectors - 2, 2);
  if (transferred != 2)
    {
      ret = transferred < 0 ? (int)transferred : -EIO;
      goto out;
    }

  transferred = inode->u.i_bops->read(inode, readback, geo.geo_nsectors - 2, 2);
  if (transferred != 2 || memcmp(written, readback, sizeof(written)) != 0)
    {
      ret = transferred < 0 ? (int)transferred : -EIO;
    }

out:
  close_ret = close_blockdriver(inode);
  return ret < 0 ? ret : close_ret;
}
