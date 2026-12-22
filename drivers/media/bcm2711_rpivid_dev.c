/* SPDX-License-Identifier: Apache-2.0 */

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_dev.h"

static struct bcm2711_rpivid_dev_s *rpivid_dev(struct file *filep)
{
  struct bcm2711_rpivid_dev_s *dev;

  if (filep == NULL || filep->f_inode == NULL) return NULL;
  dev = filep->f_inode->i_private;
  return dev != NULL && dev->identity == dev && dev->registered ? dev : NULL;
}

static int rpivid_dev_open(struct file *filep)
{
  struct bcm2711_rpivid_dev_s *dev = rpivid_dev(filep);
  int ret;

  if (dev == NULL) return -ENODEV;
  if ((filep->f_oflags & O_ACCMODE) != O_RDONLY) return -EACCES;
  if (up_interrupt_context()) return -EPERM;
  ret = nxmutex_lock(&dev->lock);
  if (ret < 0) return ret;
  if (!dev->registered || dev->opens == UINT32_MAX) ret = -ENODEV;
  else
    {
      dev->opens++;
      filep->f_pos = 0;
    }
  if (nxmutex_unlock(&dev->lock) < 0 && ret == 0) ret = -EIO;
  return ret;
}

static int rpivid_dev_close(struct file *filep)
{
  struct bcm2711_rpivid_dev_s *dev = rpivid_dev(filep);
  int ret;

  if (dev == NULL) return -ENODEV;
  ret = nxmutex_lock(&dev->lock);
  if (ret < 0) return ret;
  if (dev->opens == 0) ret = -EUCLEAN;
  else dev->opens--;
  if (nxmutex_unlock(&dev->lock) < 0 && ret == 0) ret = -EIO;
  return ret;
}

static ssize_t rpivid_dev_read(struct file *filep, char *buffer, size_t length)
{
  struct bcm2711_rpivid_dev_s *dev = rpivid_dev(filep);
  struct bcm2711_rpivid_dev_result_s result;
  const char *bytes = (const char *)&result;
  int ret;

  if (dev == NULL || buffer == NULL) return -EINVAL;
  if ((filep->f_oflags & O_ACCMODE) == O_WRONLY) return -EBADF;
  if (length == 0) return 0;
  memset(&result, 0, sizeof(result));
  ret = dev->ops->probe(dev->context, &result);
  if (ret < 0) return ret;
  if (filep->f_pos < 0 || filep->f_pos > (off_t)sizeof(result)) return -EINVAL;
  if (length > sizeof(result) - (size_t)filep->f_pos)
    length = sizeof(result) - (size_t)filep->f_pos;
  memcpy(buffer, bytes + filep->f_pos, length);
  filep->f_pos += (off_t)length;
  return (ssize_t)length;
}

static const struct file_operations g_rpivid_dev_fops =
{
  .open = rpivid_dev_open,
  .close = rpivid_dev_close,
  .read = rpivid_dev_read,
};

int bcm2711_rpivid_dev_register(struct bcm2711_rpivid_dev_s *dev,
                                const char *path,
                                const struct bcm2711_rpivid_dev_ops_s *ops,
                                void *context)
{
  int ret;

  if (dev == NULL || path == NULL || ops == NULL || ops->probe == NULL ||
      path[0] != '/' || dev->identity != NULL)
    return -EINVAL;
  if (strlen(path) >= sizeof(dev->path)) return -EINVAL;
  memset(dev, 0, sizeof(*dev));
  ret = nxmutex_init(&dev->lock);
  if (ret < 0) return ret;
  strcpy(dev->path, path);
  dev->ops = ops;
  dev->context = context;
  dev->identity = dev;
  ret = register_driver(dev->path, &g_rpivid_dev_fops, 0444, dev);
  if (ret < 0)
    {
      nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  dev->registered = true;
  return 0;
}

int bcm2711_rpivid_dev_unregister(struct bcm2711_rpivid_dev_s *dev)
{
  int ret;

  if (dev == NULL || dev->identity != dev || !dev->registered)
    return -ENODEV;
  ret = nxmutex_lock(&dev->lock);
  if (ret < 0) return ret;
  if (dev->opens != 0)
    {
      nxmutex_unlock(&dev->lock);
      return -EBUSY;
    }
  ret = unregister_driver(dev->path);
  if (ret == 0) dev->registered = false;
  nxmutex_unlock(&dev->lock);
  if (ret < 0) return ret;
  nxmutex_destroy(&dev->lock);
  memset(dev, 0, sizeof(*dev));
  return 0;
}
