/****************************************************************************
 * drivers/media/bcm2835_camera_capture_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/limits.h"
#include "sinxos/mm/map.h"
#include "sinxos/sched-private.h"
#include "sinxos/string.h"
#include "sinxos/sys/mman.h"

#include "bcm2835_camera_capture_dev.h"

static struct bcm2835_camera_capture_dev_s *capture_dev(struct file *filep)
{
  struct bcm2835_camera_capture_dev_s *dev;

  if (filep == NULL || filep->f_inode == NULL)
    {
      return NULL;
    }
  dev = filep->f_inode->i_private;
  return dev != NULL && dev->identity == dev && dev->registered ? dev : NULL;
}

static int capture_dev_lock(struct bcm2835_camera_capture_dev_s *dev)
{
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  ret = nxmutex_lock(&dev->lock);
  return ret < 0 ? ret : 0;
}

static int capture_dev_unlock(struct bcm2835_camera_capture_dev_s *dev,
                              int ret)
{
  int unlock = nxmutex_unlock(&dev->lock);

  if (unlock < 0 && ret >= 0)
    {
      return unlock;
    }
  return ret;
}

static void capture_dev_clear_frame(
  struct bcm2835_camera_capture_dev_s *dev)
{
  memset(&dev->frame, 0, sizeof(dev->frame));
  dev->map_address = 0;
  dev->map_length = 0;
  dev->offset = 0;
  dev->state = BCM2835_CAMERA_CAPTURE_DEV_IDLE;
}

static int capture_dev_release_frame(
  struct bcm2835_camera_capture_dev_s *dev)
{
  int ret;

  if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_READING &&
      dev->state != BCM2835_CAMERA_CAPTURE_DEV_DRAINED &&
      dev->state != BCM2835_CAMERA_CAPTURE_DEV_MAPPED)
    {
      return 0;
    }
  ret = dev->ops->release(dev->context);
  if (ret < 0)
    {
      dev->last_error = ret;
      dev->state = BCM2835_CAMERA_CAPTURE_DEV_FAULT;
      return ret;
    }
  capture_dev_clear_frame(dev);
  return 0;
}

static int capture_dev_acquire_frame(
  struct bcm2835_camera_capture_dev_s *dev,
  struct bcm2835_camera_capture_dev_frame_s *out,
  enum bcm2835_camera_capture_dev_state_e next)
{
  struct bcm2835_camera_capture_dev_frame_s frame;
  int ret;

  if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_FAULT)
    {
      return -EUCLEAN;
    }
  if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_IDLE)
    {
      return -EBUSY;
    }

  memset(&frame, 0, sizeof(frame));
  ret = dev->ops->frame(dev->context,
                        BCM2835_CAMERA_CAPTURE_DEV_DEFAULT_POLL_LIMIT, &frame);
  if (ret < 0)
    {
      dev->last_error = ret;
      dev->state = BCM2835_CAMERA_CAPTURE_DEV_FAULT;
      return ret;
    }
  if (frame.cpu_address == 0 || frame.size_bytes == 0 ||
      frame.cpu_address > UINTPTR_MAX - (uintptr_t)frame.size_bytes)
    {
      int release = dev->ops->release(dev->context);

      ret = -EUCLEAN;
      dev->last_error = release < 0 ? release : ret;
      dev->state = BCM2835_CAMERA_CAPTURE_DEV_FAULT;
      return dev->last_error;
    }

  *out = frame;
  dev->offset = 0;
  dev->notified = false;
  dev->state = next;
  return 0;
}

static int capture_dev_open(struct file *filep)
{
  struct bcm2835_camera_capture_dev_s *dev = capture_dev(filep);
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  if ((filep->f_oflags & O_ACCMODE) != O_RDONLY)
    {
      return -EACCES;
    }
  ret = capture_dev_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered)
    {
      ret = -ENODEV;
    }
  else if (dev->opens != 0 ||
           dev->state == BCM2835_CAMERA_CAPTURE_DEV_MAPPED)
    {
      ret = -EBUSY;
    }
  else
    {
      dev->opens = 1;
      filep->f_pos = 0;
      if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_FAULT)
        {
          capture_dev_clear_frame(dev);
        }
    }
  return capture_dev_unlock(dev, ret);
}

static int capture_dev_close(struct file *filep)
{
  struct bcm2835_camera_capture_dev_s *dev = capture_dev(filep);
  int ret = 0;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  ret = capture_dev_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens != 1)
    {
      ret = -EUCLEAN;
    }
  else
    {
      if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
          dev->state != BCM2835_CAMERA_CAPTURE_DEV_MAPPED)
        {
          ret = capture_dev_release_frame(dev);
        }
      dev->opens = 0;
      filep->f_pos = 0;
    }
  return capture_dev_unlock(dev, ret);
}

static ssize_t capture_dev_read(struct file *filep, char *buffer,
                                size_t length)
{
  struct bcm2835_camera_capture_dev_s *dev = capture_dev(filep);
  size_t remaining;
  size_t copied;
  int ret = 0;
  int unlock;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  if ((filep->f_oflags & O_ACCMODE) != O_RDONLY)
    {
      return -EBADF;
    }
  if (length == 0)
    {
      return 0;
    }
  if (buffer == NULL)
    {
      return -EINVAL;
    }
  if (length > (size_t)INT32_MAX)
    {
      length = (size_t)INT32_MAX;
    }

  ret = capture_dev_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered)
    {
      ret = -ENODEV;
      goto out;
    }
  if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_FAULT)
    {
      ret = -EUCLEAN;
      goto out;
    }
  if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_MAPPED)
    {
      ret = -EBUSY;
      goto out;
    }

  if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_DRAINED)
    {
      ret = capture_dev_release_frame(dev);
      if (ret < 0)
        {
          goto out;
        }
      filep->f_pos = 0;
    }
  if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_IDLE)
    {
      ret = capture_dev_acquire_frame(
        dev, &dev->frame, BCM2835_CAMERA_CAPTURE_DEV_READING);
      if (ret < 0)
        {
          goto out;
        }
      filep->f_pos = 0;
    }
  if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_READING ||
      filep->f_pos != (off_t)dev->offset || dev->offset >= dev->frame.size_bytes)
    {
      ret = -EUCLEAN;
      goto out;
    }

  remaining = dev->frame.size_bytes - dev->offset;
  copied = length < remaining ? length : remaining;
  memcpy(buffer, (const void *)(dev->frame.cpu_address + dev->offset),
         copied);
  dev->offset += (uint32_t)copied;
  filep->f_pos = (off_t)dev->offset;
  if (dev->offset == dev->frame.size_bytes)
    {
      dev->state = BCM2835_CAMERA_CAPTURE_DEV_DRAINED;
    }
  unlock = nxmutex_unlock(&dev->lock);
  return unlock < 0 ? unlock : (ssize_t)copied;

out:
  return capture_dev_unlock(dev, ret);
}

static int capture_dev_mmap_close(
  struct task_group_s *group, struct mm_map_entry_s *entry,
  void *start, size_t length)
{
  struct bcm2835_camera_capture_dev_s *dev;
  int ret;

  if (entry == NULL || entry->priv.p == NULL || start != entry->vaddr ||
      length != entry->length)
    {
      return -EINVAL;
    }
  dev = entry->priv.p;
  if (dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  ret = capture_dev_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_MAPPED ||
      dev->map_address != (uintptr_t)entry->vaddr ||
      dev->map_length != entry->length)
    {
      ret = -EINVAL;
    }
  else
    {
      ret = mm_map_remove(get_group_mm(group), entry);
      if (ret == 0)
        {
          ret = capture_dev_release_frame(dev);
          dev->map_address = 0;
          dev->map_length = 0;
        }
    }
  return capture_dev_unlock(dev, ret);
}

static int capture_dev_mmap(struct file *filep,
                            struct mm_map_entry_s *map)
{
  struct bcm2835_camera_capture_dev_s *dev = capture_dev(filep);
  struct mm_map_s *mm = get_current_mm();
  uintptr_t address;
  size_t size;
  int rollback;
  int ret;

  if (dev == NULL || map == NULL || mm == NULL || map->vaddr != NULL ||
      map->length == 0 || map->offset != 0 || map->prot != PROT_READ ||
      map->flags != MAP_SHARED)
    {
      return -EINVAL;
    }
  if ((filep->f_oflags & O_ACCMODE) != O_RDONLY)
    {
      return -EBADF;
    }
  ret = capture_dev_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered || dev->opens != 1)
    {
      ret = -ENODEV;
      goto out;
    }
  if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_FAULT)
    {
      ret = -EUCLEAN;
      goto out;
    }
  if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_IDLE)
    {
      ret = -EBUSY;
      goto out;
    }

  ret = capture_dev_acquire_frame(
    dev, &dev->frame, BCM2835_CAMERA_CAPTURE_DEV_READING);
  if (ret < 0)
    {
      goto out;
    }
  if (map->length != dev->frame.size_bytes)
    {
      ret = -EINVAL;
      rollback = capture_dev_release_frame(dev);
      if (rollback < 0)
        {
          ret = rollback;
        }
      goto out;
    }

  /* Reserve USER ownership before publishing the mapping. The lock is
   * released before mm_map_add so unmap can keep mm_map -> device order. */
  dev->state = BCM2835_CAMERA_CAPTURE_DEV_MAPPED;
  dev->map_address = dev->frame.cpu_address;
  dev->map_length = dev->frame.size_bytes;
  address = dev->map_address;
  size = dev->map_length;
  map->vaddr = (void *)address;
  map->length = size;
  map->offset = 0;
  map->prot = PROT_READ;
  map->flags = MAP_SHARED;
  map->priv.p = dev;
  map->msync = NULL;
  map->munmap = capture_dev_mmap_close;
  ret = capture_dev_unlock(dev, 0);
  if (ret < 0)
    {
      return ret;
    }

  ret = mm_map_add(mm, map);
  if (ret < 0)
    {
      rollback = ret;
      ret = capture_dev_lock(dev);
      if (ret < 0)
        {
          return ret;
        }
      if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_MAPPED &&
          dev->map_address == address && dev->map_length == size)
        {
          dev->map_address = 0;
          dev->map_length = 0;
          ret = capture_dev_release_frame(dev);
          if (ret >= 0)
            {
              ret = rollback;
            }
        }
      else
        {
          ret = -EUCLEAN;
        }
      return capture_dev_unlock(dev, ret);
    }
  return 0;

out:
  return capture_dev_unlock(dev, ret);
}

static int capture_dev_status(struct bcm2835_camera_capture_dev_s *dev,
                              unsigned long arg)
{
  struct bcm2835_camera_capture_dev_status_s local;
  struct bcm2835_camera_capture_dev_status_s *status;

  if (arg == 0)
    {
      return -EINVAL;
    }
  status = (struct bcm2835_camera_capture_dev_status_s *)arg;
  memset(&local, 0, sizeof(local));
  local.state = (uint32_t)dev->state;
  local.size_bytes = dev->frame.size_bytes;
  local.offset = dev->offset;
  local.last_error = dev->last_error;
  local.opens = dev->opens;
  memcpy(status, &local, sizeof(local));
  return 0;
}

static int capture_dev_recover_locked(
  struct bcm2835_camera_capture_dev_s *dev)
{
  int ret;

  if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_FAULT)
    {
      return 0;
    }
  ret = dev->ops->recover(dev->context);
  if (ret < 0)
    {
      dev->last_error = ret;
      return ret;
    }
  capture_dev_clear_frame(dev);
  dev->last_error = 0;
  return 0;
}

static int capture_dev_ioctl(struct file *filep, int cmd, unsigned long arg)
{
  struct bcm2835_camera_capture_dev_s *dev = capture_dev(filep);
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  if (cmd != BCM2835_CAMERA_CAPTURE_IOCTL_STATUS &&
      cmd != BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER)
    {
      return -ENOTTY;
    }
  ret = capture_dev_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered)
    {
      ret = -ENODEV;
    }
  else if (cmd == BCM2835_CAMERA_CAPTURE_IOCTL_STATUS)
    {
      ret = capture_dev_status(dev, arg);
    }
  else
    {
      bool was_fault = dev->state == BCM2835_CAMERA_CAPTURE_DEV_FAULT;

      ret = capture_dev_recover_locked(dev);
      if (ret == 0 && was_fault)
        {
          filep->f_pos = 0;
        }
    }
  return capture_dev_unlock(dev, ret);
}

static void capture_dev_notify_callback(void *context, uint32_t events)
{
  bcm2835_camera_capture_dev_signal(context, events);
}

void bcm2835_camera_capture_dev_signal(
  struct bcm2835_camera_capture_dev_s *dev, uint32_t events)
{
  pollevent_t poll_events = 0;

  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return;
    }
  if ((events & BCM2835_CAMERA_CAPTURE_DEV_EVENT_READY) != 0)
    {
      dev->notified = true;
      if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_MAPPED)
        {
          poll_events |= POLLIN;
        }
    }
  if ((events & BCM2835_CAMERA_CAPTURE_DEV_EVENT_FAULT) != 0)
    {
      poll_events |= POLLERR;
    }
  if (poll_events != 0 && dev->poll != NULL)
    {
      poll_notify(&dev->poll, 1, poll_events);
    }
}

static int capture_dev_poll(struct file *filep, struct pollfd *fds,
                            bool setup)
{
  struct bcm2835_camera_capture_dev_s *dev = capture_dev(filep);
  pollevent_t events = 0;
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  if (fds == NULL)
    {
      return -EINVAL;
    }
  if ((filep->f_oflags & O_ACCMODE) != O_RDONLY)
    {
      return -EBADF;
    }
  ret = capture_dev_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered)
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
          if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_FAULT)
            {
              events = POLLERR;
            }
          else if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_MAPPED)
            {
              events = 0;
            }
          else if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_READING ||
                   dev->state == BCM2835_CAMERA_CAPTURE_DEV_DRAINED)
            {
              events = POLLIN;
            }
          else if (dev->ops->ready != NULL)
            {
              int ready = dev->ops->ready(dev->context);

              if (ready > 0)
                {
                  events = POLLIN;
                }
              else if (ready < 0)
                {
                  events = POLLERR;
                }
            }
          else if (dev->notified)
            {
              events = POLLIN;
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
  return capture_dev_unlock(dev, ret);
}

static const struct file_operations g_camera_capture_dev_fops =
{
  .open = capture_dev_open,
  .close = capture_dev_close,
  .read = capture_dev_read,
  .mmap = capture_dev_mmap,
  .ioctl = capture_dev_ioctl,
  .poll = capture_dev_poll
};

int bcm2835_camera_capture_dev_register(
  struct bcm2835_camera_capture_dev_s *dev, const char *path,
  const struct bcm2835_camera_capture_dev_ops_s *ops, void *context)
{
  int ret;

  if (dev == NULL || path == NULL || ops == NULL || ops->frame == NULL ||
      ops->release == NULL || ops->recover == NULL || path[0] != '/' ||
      dev->identity != NULL)
    {
      return -EINVAL;
    }
  if (strlen(path) >= sizeof(dev->path))
    {
      return -EINVAL;
    }

  memset(dev, 0, sizeof(*dev));
  ret = nxmutex_init(&dev->lock);
  if (ret < 0)
    {
      return ret;
    }
  strcpy(dev->path, path);
  dev->ops = ops;
  dev->context = context;
  dev->identity = dev;
  ret = register_driver(dev->path, &g_camera_capture_dev_fops, 0444, dev);
  if (ret < 0)
    {
      nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  dev->registered = true;
  if (dev->ops->set_notify != NULL)
    {
      dev->ops->set_notify(dev->context, capture_dev_notify_callback, dev);
    }
  return 0;
}

int bcm2835_camera_capture_dev_unregister(
  struct bcm2835_camera_capture_dev_s *dev)
{
  int ret;

  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  ret = capture_dev_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens != 0)
    {
      return capture_dev_unlock(dev, -EBUSY);
    }
  if (dev->state == BCM2835_CAMERA_CAPTURE_DEV_FAULT)
    {
      return capture_dev_unlock(dev, -EUCLEAN);
    }
  if (dev->state != BCM2835_CAMERA_CAPTURE_DEV_IDLE)
    {
      return capture_dev_unlock(dev, -EBUSY);
    }

  if (dev->ops->set_notify != NULL)
    {
      dev->ops->set_notify(dev->context, NULL, NULL);
    }
  ret = unregister_driver(dev->path);
  if (ret < 0)
    {
      if (dev->ops->set_notify != NULL)
        {
          dev->ops->set_notify(dev->context, capture_dev_notify_callback, dev);
        }
      return capture_dev_unlock(dev, ret);
    }
  dev->registered = false;
  ret = nxmutex_unlock(&dev->lock);
  if (ret < 0)
    {
      return ret;
    }
  ret = nxmutex_destroy(&dev->lock);
  if (ret < 0)
    {
      return ret;
    }
  memset(dev, 0, sizeof(*dev));
  return 0;
}

int bcm2835_camera_capture_dev_recover(
  struct bcm2835_camera_capture_dev_s *dev)
{
  int ret;

  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  ret = capture_dev_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered)
    {
      ret = -ENODEV;
    }
  else
    {
      ret = capture_dev_recover_locked(dev);
    }
  return capture_dev_unlock(dev, ret);
}
