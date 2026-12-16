/****************************************************************************
 * drivers/thermal/bcm2711_thermal_dev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "bcm2711_thermal.h"

static int bcm2711_thermal_open(struct file *filep)
{
  if ((filep->f_oflags & O_ACCMODE) != O_RDONLY)
    {
      return -EACCES;
    }

  return 0;
}

static ssize_t bcm2711_thermal_dev_read(struct file *filep, char *buffer,
                                        size_t length)
{
  struct bcm2711_thermal_dev_s *dev;
  char line[16];
  unsigned int line_length;
  unsigned int count;
  int temperature;
  int ret;

  if (filep == NULL || filep->f_inode == NULL || buffer == NULL)
    {
      return -EINVAL;
    }

  if (length == 0)
    {
      return 0;
    }

  dev = filep->f_inode->i_private;
  if (dev == NULL)
    {
      return -EINVAL;
    }

  ret = bcm2711_thermal_read_millidegrees(&dev->sensor, &temperature);
  if (ret < 0)
    {
      return ret;
    }

  {
    char digits[10];
    unsigned int magnitude;
    unsigned int ndigits = 0;

    line_length = 0;
    if (temperature < 0)
      {
        line[line_length++] = '-';
        magnitude = 0u - (unsigned int)temperature;
      }
    else
      {
        magnitude = (unsigned int)temperature;
      }

    do
      {
        digits[ndigits++] = (char)('0' + magnitude % 10u);
        magnitude /= 10u;
      }
    while (magnitude != 0);

    while (ndigits > 0)
      {
        line[line_length++] = digits[--ndigits];
      }

    line[line_length++] = '\n';
  }

  count = length < line_length ? (unsigned int)length : line_length;
  memcpy(buffer, line, count);
  return (ssize_t)count;
}

static const struct file_operations g_bcm2711_thermal_fops =
{
  .open = bcm2711_thermal_open,
  .read = bcm2711_thermal_dev_read,
};

int bcm2711_thermal_register(const char *path,
                             struct bcm2711_thermal_dev_s *dev)
{
  if (path == NULL || dev == NULL ||
      bcm2711_thermal_validate(&dev->sensor) < 0)
    {
      return -EINVAL;
    }

  return register_driver(path, &g_bcm2711_thermal_fops, 0444, dev);
}
