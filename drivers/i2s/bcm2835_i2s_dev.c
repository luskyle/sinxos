/****************************************************************************
 * drivers/i2s/bcm2835_i2s_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/string.h"

#include "bcm2835_i2s_dev.h"

static struct bcm2835_i2s_dev_s *device(struct file *file)
{
  if (file == NULL || file->f_inode == NULL)
    {
      return NULL;
    }
  struct bcm2835_i2s_dev_s *dev = file->f_inode->i_private;
  return dev != NULL && dev->identity == dev && dev->registered ? dev : NULL;
}

static int lock_device(struct bcm2835_i2s_dev_s *dev)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  int ret = nxmutex_lock(&dev->lock);
  return ret < 0 ? ret : 0;
}

static int unlock_device(struct bcm2835_i2s_dev_s *dev)
{
  int ret = nxmutex_unlock(&dev->lock);
  return ret < 0 ? -EIO : ret;
}

static bool wraps(const void *pointer, size_t size)
{
  return (uintptr_t)pointer > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static bool valid_format(const struct bcm2835_i2s_dev_format_s *format)
{
  return format != NULL && format->sample_rate_hz >= 8000u &&
         format->sample_rate_hz <= 384000u &&
         (format->data_bits == 16u || format->data_bits == 24u ||
          format->data_bits == 32u) &&
         (format->direction == BCM2835_I2S_TX ||
          format->direction == BCM2835_I2S_RX) &&
         format->timeout_us >= 1u && format->timeout_us <= 1000000u &&
         format->reserved[0] == 0 && format->reserved[1] == 0;
}

static int stream_open(struct file *file)
{
  struct bcm2835_i2s_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  int access = file->f_oflags & O_ACCMODE;
  if ((access != O_RDONLY && access != O_WRONLY && access != O_RDWR) ||
      (file->f_oflags & (O_TRUNC | O_APPEND)) != 0)
    {
      return -EINVAL;
    }
  int ret = lock_device(dev);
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
  else if (dev->fault)
    {
      ret = -EUCLEAN;
    }
  else
    {
      dev->opens = 1;
      file->f_pos = 0;
    }
  return unlock_device(dev) < 0 ? -EIO : ret;
}

static int restore_stream(struct bcm2835_i2s_dev_s *dev)
{
  if (!dev->configured && !dev->fault)
    {
      return 0;
    }
  int ret = dev->fault ? dev->ops.recover(dev->ops.context) :
                         dev->ops.restore(dev->ops.context);
  if (ret < 0)
    {
      dev->fault = true;
      return -EUCLEAN;
    }
  dev->configured = false;
  dev->fault = false;
  return 0;
}

static int stream_close(struct file *file)
{
  struct bcm2835_i2s_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens == 0)
    {
      ret = -EUCLEAN;
    }
  else
    {
      ret = restore_stream(dev);
      if (ret == 0)
        {
          dev->opens = 0;
          memset(&dev->format, 0, sizeof(dev->format));
          file->f_pos = 0;
        }
    }
  return unlock_device(dev) < 0 ? -EIO : ret;
}

static int stream_ioctl(struct file *file, int command, unsigned long argument)
{
  struct bcm2835_i2s_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered || dev->opens == 0)
    {
      ret = -ENODEV;
    }
  else
    {
      switch (command)
        {
          case BCM2835_I2SIOC_SET_FORMAT:
            {
              struct bcm2835_i2s_dev_format_s format;
              if (argument == 0 ||
                  overlaps((void *)argument, sizeof(format), dev,
                           sizeof(*dev)) || !valid_format((void *)argument))
                {
                  ret = -EINVAL;
                  break;
                }
              memcpy(&format, (void *)argument, sizeof(format));
              ret = restore_stream(dev);
              if (ret == 0)
                {
                  struct bcm2835_i2s_config_s core =
                    {format.sample_rate_hz, format.data_bits,
                     (enum bcm2835_i2s_direction_e)format.direction};
                  ret = dev->ops.configure(dev->ops.context, &core);
                  if (ret < 0)
                    {
                      dev->fault = true;
                    }
                  else
                    {
                      dev->format = format;
                      dev->configured = true;
                      file->f_pos = 0;
                    }
                }
            }
            break;

          case BCM2835_I2SIOC_GET_FORMAT:
            if (argument == 0 || !dev->configured || dev->fault ||
                overlaps((void *)argument, sizeof(dev->format), dev,
                         sizeof(*dev)))
              {
                ret = dev->fault ? -EUCLEAN :
                      !dev->configured ? -EAGAIN : -EINVAL;
                break;
              }
            memcpy((void *)argument, &dev->format, sizeof(dev->format));
            ret = 0;
            break;

          case BCM2835_I2SIOC_RESTORE:
            ret = restore_stream(dev);
            break;

          case BCM2835_I2SIOC_STATUS:
            if (argument == 0 ||
                overlaps((void *)argument,
                         sizeof(struct bcm2835_i2s_dev_status_s), dev,
                         sizeof(*dev)))
              {
                ret = -EINVAL;
                break;
              }
            struct bcm2835_i2s_dev_status_s status;
            memset(&status, 0, sizeof(status));
            status.sample_rate_hz = dev->format.sample_rate_hz;
            status.timeout_us = dev->format.timeout_us;
            status.data_bits = dev->format.data_bits;
            status.direction = dev->format.direction;
            status.configured = dev->configured;
            status.fault = dev->fault;
            status.opens = (uint8_t)dev->opens;
            memcpy((void *)argument, &status, sizeof(status));
            ret = 0;
            break;

          default:
            ret = -ENOTTY;
            break;
        }
    }
  return unlock_device(dev) < 0 ? -EIO : ret;
}

static void fill_tx_words(const char *buffer, uint32_t *words,
                          size_t count)
{
  for (size_t i = 0; i < count; i++)
    {
      memcpy(&words[i], buffer + i * sizeof(uint32_t), sizeof(words[i]));
    }
}

static ssize_t stream_write(struct file *file, const char *buffer,
                            size_t length)
{
  struct bcm2835_i2s_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  if ((file->f_oflags & O_ACCMODE) == O_RDONLY)
    {
      return -EBADF;
    }
  if (length == 0)
    {
      return 0;
    }
  if (buffer == NULL || (length & 3u) != 0 ||
      length > BCM2835_I2S_DEV_MAX_XFER || wraps(buffer, length) ||
      overlaps(buffer, length, dev, sizeof(*dev)))
    {
      return -EINVAL;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->configured || dev->fault ||
      dev->format.direction != BCM2835_I2S_TX)
    {
      ret = dev->fault ? -EUCLEAN : -EINVAL;
    }
  else if (file->f_pos < 0 || (uint64_t)file->f_pos > INT64_MAX - length)
    {
      ret = -EOVERFLOW;
    }
  else
    {
      uint32_t words[16];
      size_t count = length / sizeof(uint32_t);
      for (size_t done = 0; done < count && ret == 0; )
        {
          size_t chunk = count - done;
          if (chunk > 16u)
            {
              chunk = 16u;
            }
          fill_tx_words(buffer + done * sizeof(uint32_t), words, chunk);
          ret = dev->ops.write(dev->ops.context, words, chunk,
                               dev->format.timeout_us);
          if (ret < 0)
            {
              dev->fault = true;
              break;
            }
          done += chunk;
        }
      if (ret == 0)
        {
          file->f_pos += (off_t)length;
          ret = (int)length;
        }
    }
  return unlock_device(dev) < 0 ? -EIO : ret;
}

static ssize_t stream_read(struct file *file, char *buffer, size_t length)
{
  struct bcm2835_i2s_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  if ((file->f_oflags & O_ACCMODE) == O_WRONLY)
    {
      return -EBADF;
    }
  if (length == 0)
    {
      return 0;
    }
  if (buffer == NULL || (length & 3u) != 0 ||
      length > BCM2835_I2S_DEV_MAX_XFER || wraps(buffer, length) ||
      overlaps(buffer, length, dev, sizeof(*dev)))
    {
      return -EINVAL;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->configured || dev->fault ||
      dev->format.direction != BCM2835_I2S_RX)
    {
      ret = dev->fault ? -EUCLEAN : -EINVAL;
    }
  else if (file->f_pos < 0 || (uint64_t)file->f_pos > INT64_MAX - length)
    {
      ret = -EOVERFLOW;
    }
  else
    {
      uint32_t words[16];
      size_t count = length / sizeof(uint32_t);
      for (size_t done = 0; done < count && ret == 0; )
        {
          size_t chunk = count - done;
          if (chunk > 16u)
            {
              chunk = 16u;
            }
          ret = dev->ops.read(dev->ops.context, words, chunk,
                              dev->format.timeout_us);
          if (ret < 0)
            {
              memset(buffer, 0, length);
              dev->fault = true;
              break;
            }
          memcpy(buffer + done * sizeof(uint32_t), words,
                 chunk * sizeof(uint32_t));
          done += chunk;
        }
      if (ret == 0)
        {
          file->f_pos += (off_t)length;
          ret = (int)length;
        }
    }
  return unlock_device(dev) < 0 ? -EIO : ret;
}

static off_t stream_seek(struct file *file, off_t offset, int whence)
{
  (void)offset;
  (void)whence;
  return device(file) == NULL ? -ENODEV : -ESPIPE;
}

static const struct file_operations g_i2s_fops =
{
  .open = stream_open,
  .close = stream_close,
  .read = stream_read,
  .write = stream_write,
  .seek = stream_seek,
  .ioctl = stream_ioctl,
};

int bcm2835_i2s_dev_register(struct bcm2835_i2s_dev_s *dev,
                             const char *path,
                             const struct bcm2835_i2s_dev_ops_s *ops)
{
  if (dev == NULL || path == NULL || ops == NULL || path[0] != '/' ||
      ops->configure == NULL || ops->write == NULL || ops->read == NULL ||
      ops->restore == NULL || ops->recover == NULL)
    {
      return -EINVAL;
    }
  if (dev->identity != NULL)
    {
      return -EBUSY;
    }
  size_t length = strlen(path);
  if (length == 0 || length >= sizeof(dev->path))
    {
      return -EINVAL;
    }
  memset(dev, 0, sizeof(*dev));
  memcpy(dev->path, path, length + 1u);
  int ret = nxmutex_init(&dev->lock);
  if (ret < 0)
    {
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  dev->ops = *ops;
  dev->identity = dev;
  dev->registered = true;
  ret = register_driver(dev->path, &g_i2s_fops, 0666, dev);
  if (ret < 0)
    {
      nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  return 0;
}

int bcm2835_i2s_dev_unregister(struct bcm2835_i2s_dev_s *dev)
{
  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens != 0 || dev->configured || dev->fault)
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
