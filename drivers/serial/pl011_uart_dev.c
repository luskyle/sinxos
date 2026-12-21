/****************************************************************************
 * drivers/serial/pl011_uart_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/clock.h"
#include "sinxos/poll.h"
#include "sinxos/string.h"

#include "pl011_uart_dev.h"

static struct pl011_uart_dev_s *device(struct file *file)
{
  if (file == NULL || file->f_inode == NULL)
    {
      return NULL;
    }
  struct pl011_uart_dev_s *dev = file->f_inode->i_private;
  return dev != NULL && dev->identity == dev && dev->registered ? dev : NULL;
}

static bool wraps(const void *pointer, size_t size)
{
  return (uintptr_t)pointer > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t asize,
                     const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static int lock_device(struct pl011_uart_dev_s *dev)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  int ret = nxmutex_lock(&dev->lock);
  return ret < 0 ? ret : 0;
}

static int unlock_error(struct pl011_uart_dev_s *dev, int error)
{
  int ret = nxmutex_unlock(&dev->lock);
  if (ret < 0)
    {
      dev->fault = true;
      return -EUCLEAN;
    }
  return error;
}

int pl011_uart_dev_signal(struct pl011_uart_dev_s *dev, bool fault)
{
  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  if (dev->poll != NULL)
    {
      poll_notify(&dev->poll, 1, fault ? POLLERR : POLLIN);
    }
  if (dev->waiters != 0)
    {
      int count;
      int ret = nxsem_get_value(&dev->read_wait, &count);
      if (ret < 0)
        {
          return ret;
        }
      if (count < 1)
        {
          ret = nxsem_post(&dev->read_wait);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  return 0;
}

static void fail_device(struct pl011_uart_dev_s *dev)
{
  dev->fault = true;
  pl011_uart_dev_signal(dev, true);
}

static pollevent_t ready_events(const struct pl011_uart_dev_s *dev,
                                int access, bool *lower_fault)
{
  *lower_fault = false;
  if (!dev->registered)
    {
      return POLLNVAL;
    }
  if (!dev->configured || dev->fault)
    {
      return POLLERR;
    }
  pollevent_t events = 0;
  if (access != O_RDONLY)
    {
      events |= POLLOUT;
    }
  if (access != O_WRONLY)
    {
      int ready = dev->ops.ready(dev->ops.context);
      if (ready < 0)
        {
          *lower_fault = true;
          return POLLERR;
        }
      if (ready > 0)
        {
          events |= POLLIN;
        }
    }
  return events;
}

static bool valid_config(const struct pl011_uart_dev_config_s *config)
{
  return config != NULL && config->baud_hz != 0 &&
         config->timeout_us >= 1u && config->timeout_us <= 1000000u &&
         config->flow_control <= 1u && config->reserved[0] == 0 &&
         config->reserved[1] == 0 && config->reserved[2] == 0;
}

static bool valid_path(const char *path)
{
  if (path == NULL || memcmp(path, "/dev/", 5) != 0)
    {
      return false;
    }
  size_t length = 0;
  while (length < PL011_UART_DEV_PATH_MAX && path[length] != 0)
    {
      if (length >= 5u && path[length] == '/')
        {
          return false;
        }
      length++;
    }
  return length > 5u && length < PL011_UART_DEV_PATH_MAX;
}

static int restore_stream(struct pl011_uart_dev_s *dev)
{
  if (!dev->configured && !dev->fault)
    {
      return 0;
    }
  int ret = dev->fault ? dev->ops.recover(dev->ops.context) :
                         dev->ops.restore(dev->ops.context);
  if (ret < 0)
    {
      fail_device(dev);
      return -EUCLEAN;
    }
  memset(&dev->config, 0, sizeof(dev->config));
  dev->configured = false;
  dev->fault = false;
  return 0;
}

static int interface_open(struct file *file)
{
  struct pl011_uart_dev_s *dev = device(file);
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
      ret = 0;
    }
  return unlock_error(dev, ret);
}

static int interface_close(struct file *file)
{
  struct pl011_uart_dev_s *dev = device(file);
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
  else if (dev->poll != NULL || dev->waiters != 0)
    {
      ret = -EBUSY;
    }
  else
    {
      ret = restore_stream(dev);
      if (ret == 0)
        {
          dev->opens = 0;
          file->f_pos = 0;
        }
    }
  return unlock_error(dev, ret);
}

static int interface_ioctl(struct file *file, int command,
                           unsigned long argument)
{
  struct pl011_uart_dev_s *dev = device(file);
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
      goto out;
    }
  switch (command)
    {
      case PL011_UARTIOC_SET_CONFIG:
        {
          struct pl011_uart_dev_config_s config;
          if (argument == 0 ||
              wraps((void *)(uintptr_t)argument, sizeof(config)) ||
              overlaps((void *)(uintptr_t)argument, sizeof(config), dev,
                       sizeof(*dev)) ||
              !valid_config((void *)(uintptr_t)argument))
            {
              ret = -EINVAL;
              break;
            }
          memcpy(&config, (void *)(uintptr_t)argument, sizeof(config));
          ret = restore_stream(dev);
          if (ret < 0)
            {
              break;
            }
          ret = dev->ops.configure(dev->ops.context, config.baud_hz,
                                   config.flow_control != 0);
          if (ret < 0)
            {
              if (ret != -EINVAL && ret != -ERANGE && ret != -ENOTSUP &&
                  ret != -EBUSY)
                {
                  fail_device(dev);
                }
              break;
            }
          dev->config = config;
          dev->configured = true;
          file->f_pos = 0;
        }
        break;

      case PL011_UARTIOC_GET_CONFIG:
        if (argument == 0 ||
            wraps((void *)(uintptr_t)argument, sizeof(dev->config)) ||
            overlaps((void *)(uintptr_t)argument, sizeof(dev->config), dev,
                     sizeof(*dev)))
          {
            ret = -EINVAL;
          }
        else if (dev->fault)
          {
            ret = -EUCLEAN;
          }
        else if (!dev->configured)
          {
            ret = -EAGAIN;
          }
        else
          {
            memcpy((void *)(uintptr_t)argument, &dev->config,
                   sizeof(dev->config));
            ret = 0;
          }
        break;

      case PL011_UARTIOC_RESTORE:
        if (argument != 0)
          {
            ret = -EINVAL;
          }
        else
          {
            ret = restore_stream(dev);
            file->f_pos = 0;
          }
        break;

      case PL011_UARTIOC_STATUS:
        if (argument == 0 ||
            wraps((void *)(uintptr_t)argument, sizeof(
                    struct pl011_uart_dev_status_s)) ||
            overlaps((void *)(uintptr_t)argument,
                     sizeof(struct pl011_uart_dev_status_s), dev,
                     sizeof(*dev)))
          {
            ret = -EINVAL;
          }
        else
          {
            struct pl011_uart_dev_status_s status;
            memset(&status, 0, sizeof(status));
            status.baud_hz = dev->config.baud_hz;
            status.timeout_us = dev->config.timeout_us;
            status.flow_control = dev->config.flow_control;
            status.configured = dev->configured;
            status.fault = dev->fault;
            status.opens = (uint8_t)dev->opens;
            memcpy((void *)(uintptr_t)argument, &status, sizeof(status));
            ret = 0;
          }
        break;

      case PL011_UARTIOC_FLUSH:
        if (argument != 0 || !dev->configured || dev->fault)
          {
            ret = argument != 0 ? -EINVAL :
                  dev->fault ? -EUCLEAN : -EAGAIN;
          }
        else
          {
            ret = dev->ops.flush(dev->ops.context, dev->config.timeout_us);
            if (ret < 0)
              {
                fail_device(dev);
              }
          }
        break;

      default:
        ret = -ENOTTY;
        break;
    }

out:
  return unlock_error(dev, ret);
}

static ssize_t interface_write(struct file *file, const char *buffer,
                               size_t length)
{
  struct pl011_uart_dev_s *dev = device(file);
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
  if (buffer == NULL || length > PL011_UART_DEV_MAX_XFER ||
      wraps(buffer, length) || overlaps(buffer, length, dev, sizeof(*dev)))
    {
      return -EINVAL;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->configured || dev->fault)
    {
      ret = dev->fault ? -EUCLEAN : -EAGAIN;
    }
  else if (file->f_pos < 0 || (uint64_t)file->f_pos > INT64_MAX - length)
    {
      ret = -EOVERFLOW;
    }
  else
    {
      ret = dev->ops.write(dev->ops.context, (const uint8_t *)buffer, length,
                           dev->config.timeout_us);
      if (ret < 0)
        {
          fail_device(dev);
        }
      else
        {
          file->f_pos += (off_t)length;
          ret = (int)length;
        }
    }
  return unlock_error(dev, ret);
}

/* Called with dev->lock held. The lock is released only while waiting and
 * reacquired before every normal return. A positive result means lower RX is
 * ready; negative results preserve timeout, signal and lower fault outcomes. */
static int wait_readable(struct pl011_uart_dev_s *dev, struct file *file)
{
  uint32_t total = USEC2TICK(dev->config.timeout_us);
  if (total == 0)
    {
      total = 1;
    }
  clock_t start = clock_systime_ticks();
  for (;;)
    {
      int ready = dev->ops.ready(dev->ops.context);
      if (ready != 0)
        {
          return ready;
        }
      if ((file->f_oflags & O_NONBLOCK) != 0)
        {
          return -EAGAIN;
        }

      uint32_t elapsed = (uint32_t)(clock_systime_ticks() - start);
      if (elapsed >= total)
        {
          return -ETIMEDOUT;
        }

      dev->waiters++;
      ready = dev->ops.ready(dev->ops.context);
      if (ready != 0)
        {
          dev->waiters--;
          return ready;
        }

      int ret = unlock_error(dev, 0);
      if (ret < 0)
        {
          dev->waiters--;
          return ret;
        }
      int waited = nxsem_tickwait(&dev->read_wait, total - elapsed);
      ret = lock_device(dev);
      if (ret < 0)
        {
          dev->waiters--;
          return ret;
        }
      dev->waiters--;
      if (waited < 0)
        {
          return waited;
        }
    }
}

static ssize_t interface_read(struct file *file, char *buffer, size_t length)
{
  struct pl011_uart_dev_s *dev = device(file);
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
  if (buffer == NULL || length > PL011_UART_DEV_MAX_XFER ||
      wraps(buffer, length) || overlaps(buffer, length, dev, sizeof(*dev)))
    {
      return -EINVAL;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->configured || dev->fault)
    {
      ret = dev->fault ? -EUCLEAN : -EAGAIN;
    }
  else if (file->f_pos < 0 || (uint64_t)file->f_pos > INT64_MAX - length)
    {
      ret = -EOVERFLOW;
    }
  else
    {
      int ready = wait_readable(dev, file);
      if (ready < 0)
        {
          if (ready == -EUCLEAN || ready == -EIO)
            {
              fail_device(dev);
              ret = -EUCLEAN;
            }
          else
            {
              ret = ready;
            }
        }
      else
        {
          ret = dev->ops.read(dev->ops.context, (uint8_t *)buffer, length,
                              dev->config.timeout_us);
          if (ret == -EUCLEAN)
            {
              fail_device(dev);
            }
        }
      if (ret < 0)
        {
          memset(buffer, 0, length);
        }
      else
        {
          file->f_pos += (off_t)length;
          ret = (int)length;
        }
    }
  return unlock_error(dev, ret);
}

static off_t interface_seek(struct file *file, off_t offset, int whence)
{
  (void)offset;
  (void)whence;
  return device(file) == NULL ? -ENODEV : -ESPIPE;
}

static int interface_poll(struct file *file, struct pollfd *fds, bool setup)
{
  struct pl011_uart_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  if (fds == NULL)
    {
      return -EINVAL;
    }
  int access = file->f_oflags & O_ACCMODE;
  if (access != O_RDONLY && access != O_WRONLY && access != O_RDWR)
    {
      return -EBADF;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens == 0)
    {
      ret = -ENODEV;
    }
  else if (setup)
    {
      if (dev->poll != NULL || fds->priv != NULL)
        {
          ret = -EBUSY;
        }
      else
        {
          dev->poll = fds;
          fds->priv = dev;
          bool lower_fault;
          pollevent_t events = ready_events(dev, access, &lower_fault);
          if (lower_fault)
            {
              fail_device(dev);
            }
          poll_notify(&dev->poll, 1, events);
          ret = 0;
        }
    }
  else if (dev->poll != fds || fds->priv != dev)
    {
      ret = -EINVAL;
    }
  else
    {
      dev->poll = NULL;
      fds->priv = NULL;
      ret = 0;
    }
  return unlock_error(dev, ret);
}

static const struct file_operations g_pl011_uart_dev_fops =
{
  .open = interface_open,
  .close = interface_close,
  .read = interface_read,
  .write = interface_write,
  .seek = interface_seek,
  .ioctl = interface_ioctl,
  .poll = interface_poll,
};

int pl011_uart_dev_register(struct pl011_uart_dev_s *dev, const char *path,
                            const struct pl011_uart_dev_ops_s *ops)
{
  if (dev == NULL || !valid_path(path) || ops == NULL ||
      ops->configure == NULL || ops->write == NULL || ops->read == NULL ||
      ops->flush == NULL || ops->restore == NULL || ops->recover == NULL ||
      ops->ready == NULL)
    {
      return -EINVAL;
    }
  if (wraps(ops, sizeof(*ops)) ||
      overlaps(ops, sizeof(*ops), dev, sizeof(*dev)) ||
      overlaps(path, strlen(path) + 1u, dev, sizeof(*dev)))
    {
      return -EINVAL;
    }
  if (dev->identity != NULL)
    {
      return -EBUSY;
    }
  memset(dev, 0, sizeof(*dev));
  memcpy(dev->path, path, strlen(path) + 1u);
  int ret = nxmutex_init(&dev->lock);
  if (ret < 0)
    {
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  dev->ops = *ops;
  dev->identity = dev;
  dev->registered = true;
  ret = nxsem_init(&dev->read_wait, 0, 0);
  if (ret < 0)
    {
      (void)nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  ret = register_driver(dev->path, &g_pl011_uart_dev_fops, 0666, dev);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret < 0)
    {
      (void)nxsem_destroy(&dev->read_wait);
      (void)nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  return 0;
}

int pl011_uart_dev_unregister(struct pl011_uart_dev_s *dev)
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
  if (dev->opens != 0 || dev->poll != NULL || dev->waiters != 0 ||
      dev->configured || dev->fault)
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
      else if (ret > 0)
        {
          ret = -EIO;
        }
    }
  ret = unlock_error(dev, ret);
  if (ret == 0)
    {
      (void)nxsem_destroy(&dev->read_wait);
      (void)nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
    }
  return ret;
}

int pl011_uart_dev_recover_close(struct pl011_uart_dev_s *dev)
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
  if (dev->opens != 0 || dev->poll != NULL || dev->waiters != 0)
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
      else if (ret > 0)
        {
          ret = -EIO;
        }
    }
  ret = unlock_error(dev, ret);
  if (ret == 0)
    {
      (void)nxsem_destroy(&dev->read_wait);
      (void)nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
    }
  return ret;
}
