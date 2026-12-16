/****************************************************************************
 * drivers/random/bcm_rng200_dev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "bcm_rng200.h"

#define RNG200_READ_MAX 128u

static int bcm_rng200_open(struct file *filep)
{
  if ((filep->f_oflags & O_ACCMODE) != O_RDONLY)
    {
      return -EACCES;
    }

  return (filep->f_oflags & O_NONBLOCK) != 0 ? -ENOTSUP : 0;
}

static ssize_t bcm_rng200_read(struct file *filep, char *buffer, size_t length)
{
  struct bcm_rng200_dev_s *dev = filep->f_inode->i_private;
  size_t done = 0;
  size_t count;
  uint32_t word;
  int ret;

  if ((filep->f_oflags & O_NONBLOCK) != 0)
    {
      return -ENOTSUP;
    }

  if (length > RNG200_READ_MAX)
    {
      length = RNG200_READ_MAX;
    }

  while (done < length)
    {
      ret = bcm_rng200_read_word(dev->base, &word);
      if (ret < 0)
        {
          return done != 0 ? (ssize_t)done : ret;
        }

      count = length - done;
      if (count > sizeof(word))
        {
          count = sizeof(word);
        }

      memcpy(buffer + done, &word, count);
      done += count;
    }

  return (ssize_t)done;
}

static const struct file_operations g_rng200_fops =
{
  .open = bcm_rng200_open,
  .read = bcm_rng200_read,
};

int bcm_rng200_register(const char *path, struct bcm_rng200_dev_s *dev)
{
  if (path == NULL || dev == NULL || dev->base == 0 ||
      (dev->base & 3u) != 0 || dev->base > UINTPTR_MAX - 0x24u)
    {
      return -EINVAL;
    }

  return register_driver(path, &g_rng200_fops, 0444, dev);
}
