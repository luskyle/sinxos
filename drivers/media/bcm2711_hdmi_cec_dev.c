/****************************************************************************
 * drivers/media/bcm2711_hdmi_cec_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_cec_dev.h"

static struct bcm2711_hdmi_cec_dev_s *device(struct file *file)
{
  struct bcm2711_hdmi_cec_dev_s *dev;

  if (file == NULL || file->f_inode == NULL)
    {
      return NULL;
    }
  dev = file->f_inode->i_private;
  return dev != NULL && dev->identity == dev && dev->registered ? dev : NULL;
}

static int lock_device(struct bcm2711_hdmi_cec_dev_s *dev)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  return nxmutex_lock(&dev->lock) < 0 ? -EIO : 0;
}

static int unlock_device(struct bcm2711_hdmi_cec_dev_s *dev)
{
  return nxmutex_unlock(&dev->lock) < 0 ? -EIO : 0;
}

static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static void sync_fault(struct bcm2711_hdmi_cec_dev_s *dev)
{
  if (dev->ops.faulted(dev->ops.context))
    {
      dev->fault = true;
    }
}

static int cec_dev_open(struct file *file)
{
  struct bcm2711_hdmi_cec_dev_s *dev = device(file);
  int access;
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  access = file->f_oflags & O_ACCMODE;
  if ((access != O_RDONLY && access != O_WRONLY && access != O_RDWR) ||
      (file->f_oflags & (O_TRUNC | O_APPEND)) != 0)
    {
      return -EINVAL;
    }
  ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered)
    {
      ret = -ENODEV;
    }
  else if (dev->opens != 0)
    {
      ret = -EBUSY;
    }
  else if (dev->fault || dev->started)
    {
      ret = dev->fault ? -EUCLEAN : -EBUSY;
    }
  else
    {
      dev->logical_address = BCM2711_HDMI_CEC_ADDR_UNREGISTERED;
      dev->opens = 1u;
      file->f_pos = 0;
    }
  ret = unlock_device(dev) < 0 ? -EIO : ret;
  return ret;
}

static int cec_dev_close(struct file *file)
{
  struct bcm2711_hdmi_cec_dev_s *dev = device(file);
  int ret;
  int lockret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens != 1u)
    {
      ret = -EUCLEAN;
    }
  else if (dev->fault)
    {
      ret = -EUCLEAN;
    }
  else if (dev->started)
    {
      ret = dev->ops.stop(dev->ops.context);
      if (ret < 0)
        {
          sync_fault(dev);
          if (!dev->fault)
            {
              dev->fault = true;
            }
        }
      else
        {
          dev->started = false;
          dev->logical_address = BCM2711_HDMI_CEC_ADDR_UNREGISTERED;
          dev->opens = 0u;
        }
    }
  else
    {
      dev->opens = 0u;
    }
  lockret = unlock_device(dev);
  return lockret < 0 ? -EIO : ret;
}

static ssize_t cec_dev_read(struct file *file, char *buffer, size_t length)
{
  struct bcm2711_hdmi_cec_dev_s *dev = device(file);
  uint8_t message[BCM2711_HDMI_CEC_MAX_MESSAGE];
  size_t actual = sizeof(message);
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  if ((file->f_oflags & O_ACCMODE) == O_WRONLY)
    {
      return -EBADF;
    }
  if (buffer == NULL || length > BCM2711_HDMI_CEC_DEV_MAX_FRAME)
    {
      return -EINVAL;
    }
  ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->fault)
    {
      ret = -EUCLEAN;
    }
  else if (dev->opens != 1u || !dev->started)
    {
      ret = -EBUSY;
    }
  else
    {
      ret = dev->ops.receive(dev->ops.context, message, &actual);
      if (ret == 0)
        {
          memcpy(buffer, message, actual);
          length = actual;
        }
      else
        {
          sync_fault(dev);
        }
    }
  (void)unlock_device(dev);
  return ret < 0 ? ret : (ssize_t)length;
}

static ssize_t cec_dev_write(struct file *file, const char *buffer,
                             size_t length)
{
  struct bcm2711_hdmi_cec_dev_s *dev = device(file);
  uint8_t message[BCM2711_HDMI_CEC_MAX_MESSAGE];
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  if ((file->f_oflags & O_ACCMODE) == O_RDONLY)
    {
      return -EBADF;
    }
  if (buffer == NULL || length == 0u ||
      length > BCM2711_HDMI_CEC_DEV_MAX_FRAME)
    {
      return -EINVAL;
    }
  memcpy(message, buffer, length);
  ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->fault)
    {
      ret = -EUCLEAN;
    }
  else if (dev->opens != 1u || !dev->started)
    {
      ret = -EBUSY;
    }
  else
    {
      ret = dev->ops.transmit(dev->ops.context, message, length, 3u);
      if (ret < 0)
        {
          sync_fault(dev);
        }
    }
  (void)unlock_device(dev);
  return ret < 0 ? ret : (ssize_t)length;
}

static int cec_dev_ioctl(struct file *file, int command,
                         unsigned long argument)
{
  struct bcm2711_hdmi_cec_dev_s *dev = device(file);
  struct bcm2711_hdmi_cec_dev_status_s status;
  uint8_t address;
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->ops.faulted(dev->ops.context))
    {
      dev->fault = true;
    }
  if (dev->fault)
    {
      ret = command == BCM2711_HDMI_CEC_IOC_RECOVER ?
            dev->ops.recover(dev->ops.context) : -EUCLEAN;
      if (ret == 0)
        {
          dev->fault = dev->ops.faulted(dev->ops.context);
          dev->started = false;
          dev->logical_address = BCM2711_HDMI_CEC_ADDR_UNREGISTERED;
        }
      goto out;
    }
  if (dev->opens != 1u)
    {
      ret = -EBUSY;
      goto out;
    }
  if (dev->ops.faulted(dev->ops.context))
    {
      dev->fault = true;
    }
  if (command == BCM2711_HDMI_CEC_IOC_STATUS)
    {
      if (argument == 0)
        {
          ret = -EINVAL;
        }
      else
        {
          memset(&status, 0, sizeof(status));
          status.logical_address = dev->logical_address;
          status.opened = 1u;
          status.started = dev->started;
          status.fault = dev->fault;
          memcpy((void *)argument, &status, sizeof(status));
          ret = 0;
        }
      goto out;
    }
  if (argument == 0 || overlaps((void *)argument, 1u, dev, sizeof(*dev)))
    {
      ret = -EINVAL;
      goto out;
    }
  switch (command)
    {
      case BCM2711_HDMI_CEC_IOC_START:
        address = *(const uint8_t *)argument;
        if (address >= BCM2711_HDMI_CEC_ADDR_UNREGISTERED)
          {
            ret = -EINVAL;
          }
        else if (dev->started)
          {
            ret = -EBUSY;
          }
        else
          {
            ret = dev->ops.start(dev->ops.context, address);
            if (ret == 0)
              {
                dev->logical_address = address;
                dev->started = true;
              }
            else
              {
                sync_fault(dev);
              }
          }
        break;
      case BCM2711_HDMI_CEC_IOC_SET_ADDRESS:
        address = *(const uint8_t *)argument;
        if (address >= BCM2711_HDMI_CEC_ADDR_UNREGISTERED)
          {
            ret = -EINVAL;
          }
        else if (!dev->started)
          {
            dev->logical_address = address;
            ret = 0;
          }
        else
          {
            ret = dev->ops.set_address(dev->ops.context, address);
            if (ret == 0)
              {
                dev->logical_address = address;
              }
            else
              {
                sync_fault(dev);
              }
          }
        break;
      case BCM2711_HDMI_CEC_IOC_GET_ADDRESS:
        if (dev->logical_address == BCM2711_HDMI_CEC_ADDR_UNREGISTERED)
          {
            ret = -ENOENT;
          }
        else
          {
            *(uint8_t *)argument = dev->logical_address;
            ret = 0;
          }
        break;
      case BCM2711_HDMI_CEC_IOC_RECOVER:
        ret = dev->ops.recover(dev->ops.context);
        if (ret == 0)
          {
            dev->started = false;
            dev->logical_address = BCM2711_HDMI_CEC_ADDR_UNREGISTERED;
            dev->fault = dev->ops.faulted(dev->ops.context);
          }
        break;
      default:
        ret = -ENOTTY;
        break;
    }
out:
  (void)unlock_device(dev);
  return ret;
}

static off_t cec_dev_seek(struct file *file, off_t offset, int whence)
{
  (void)offset;
  (void)whence;
  return device(file) == NULL ? -ENODEV : -ESPIPE;
}

static const struct file_operations g_cec_dev_fops =
{
  .open = cec_dev_open,
  .close = cec_dev_close,
  .read = cec_dev_read,
  .write = cec_dev_write,
  .seek = cec_dev_seek,
  .ioctl = cec_dev_ioctl,
};

int bcm2711_hdmi_cec_dev_register(
  struct bcm2711_hdmi_cec_dev_s *dev, const char *path,
  const struct bcm2711_hdmi_cec_dev_ops_s *ops)
{
  size_t length;
  int ret;

  if (dev == NULL || path == NULL || ops == NULL || path[0] != '/' ||
      ops->start == NULL || ops->set_address == NULL ||
      ops->transmit == NULL || ops->receive == NULL ||
      ops->stop == NULL || ops->recover == NULL || ops->faulted == NULL)
    {
      return -EINVAL;
    }
  if (dev->identity != NULL)
    {
      return -EBUSY;
    }
  length = strlen(path);
  if (length == 0u || length >= sizeof(dev->path))
    {
      return -EINVAL;
    }
  memset(dev, 0, sizeof(*dev));
  memcpy(dev->path, path, length + 1u);
  ret = nxmutex_init(&dev->lock);
  if (ret < 0)
    {
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  dev->ops = *ops;
  dev->identity = dev;
  dev->registered = true;
  ret = register_driver(dev->path, &g_cec_dev_fops, 0666, dev);
  if (ret < 0)
    {
      nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  return 0;
}

int bcm2711_hdmi_cec_dev_unregister(struct bcm2711_hdmi_cec_dev_s *dev)
{
  int ret;

  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens != 0u || dev->started || dev->fault)
    {
      ret = -EBUSY;
    }
  else
    {
      ret = unregister_driver(dev->path);
      if (ret == 0)
        {
          dev->registered = false;
        }
    }
  ret = unlock_device(dev) < 0 ? -EIO : ret;
  if (ret == 0)
    {
      nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
    }
  return ret;
}
