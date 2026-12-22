/****************************************************************************
 * drivers/video/bcm2835_framebuffer_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/video/fb.h"
#include "sinxos/mm/map.h"
#include "sinxos/sched-private.h"
#include "sinxos/string.h"
#include "sinxos/sys/mman.h"

#include "bcm2835_framebuffer_dev.h"

static struct bcm2835_framebuffer_dev_s *device(struct file *file)
{
  if (file == NULL || file->f_inode == NULL)
    {
      return NULL;
    }

  struct bcm2835_framebuffer_dev_s *dev = file->f_inode->i_private;
  return dev != NULL && dev->identity == dev && dev->registered ? dev : NULL;
}

static int open_flags_allowed(int flags)
{
  int access = flags & O_ACCMODE;

  if (access != O_RDONLY && access != O_WRONLY && access != O_RDWR)
    {
      return -EINVAL;
    }
  if ((flags & (O_TRUNC | O_APPEND)) != 0)
    {
      return -EINVAL;
    }
  return 0;
}

static int access_allowed(int flags, bool reading)
{
  int ret = open_flags_allowed(flags);
  if (ret < 0)
    {
      return ret;
    }

  int access = flags & O_ACCMODE;
  if (reading && access == O_WRONLY)
    {
      return -EBADF;
    }
  if (!reading && access == O_RDONLY)
    {
      return -EBADF;
    }
  return 0;
}

static int device_lock(struct bcm2835_framebuffer_dev_s *dev)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }

  int ret = nxmutex_lock(&dev->lock);
  return ret < 0 ? ret : 0;
}

static int device_unlock(struct bcm2835_framebuffer_dev_s *dev)
{
  int ret = nxmutex_unlock(&dev->lock);
  return ret < 0 ? ret : 0;
}

static int framebuffer_open(struct file *filep)
{
  struct bcm2835_framebuffer_dev_s *dev = device(filep);
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  ret = open_flags_allowed(filep->f_oflags);
  if (ret < 0)
    {
      return ret;
    }
  ret = device_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered || !dev->surface->active || dev->opens == ~0u)
    {
      device_unlock(dev);
      return !dev->registered || !dev->surface->active ? -ENODEV : -EOVERFLOW;
    }

  dev->opens++;
  filep->f_pos = 0;
  return device_unlock(dev);
}

static int framebuffer_close(struct file *filep)
{
  struct bcm2835_framebuffer_dev_s *dev = device(filep);
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  ret = device_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens == 0)
    {
      device_unlock(dev);
      return -EUCLEAN;
    }
  dev->opens--;
  return device_unlock(dev);
}

static ssize_t framebuffer_read(struct file *filep, char *buffer, size_t length)
{
  struct bcm2835_framebuffer_dev_s *dev = device(filep);
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  ret = access_allowed(filep->f_oflags, true);
  if (ret < 0)
    {
      return ret;
    }
  if (length == 0)
    {
      return 0;
    }
  if (buffer == NULL)
    {
      return -EINVAL;
    }

  ret = device_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered || !dev->surface->active)
    {
      device_unlock(dev);
      return -ENODEV;
    }

  off_t position = filep->f_pos;
  uint32_t size = dev->surface->size_bytes;
  if (position < 0 || (uint64_t)position > size)
    {
      device_unlock(dev);
      return -ERANGE;
    }
  if (length > size - (uint32_t)position)
    {
      device_unlock(dev);
      return -ERANGE;
    }

  memmove(buffer, dev->surface->memory + position, length);
  filep->f_pos = position + (off_t)length;
  return device_unlock(dev) < 0 ? -EIO : (ssize_t)length;
}

static ssize_t framebuffer_write(struct file *filep, const char *buffer,
                                 size_t length)
{
  struct bcm2835_framebuffer_dev_s *dev = device(filep);
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  ret = access_allowed(filep->f_oflags, false);
  if (ret < 0)
    {
      return ret;
    }
  if (length == 0)
    {
      return 0;
    }
  if (buffer == NULL)
    {
      return -EINVAL;
    }

  ret = device_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered || !dev->surface->active)
    {
      device_unlock(dev);
      return -ENODEV;
    }

  off_t position = filep->f_pos;
  uint32_t size = dev->surface->size_bytes;
  if (position < 0 || (uint64_t)position > size)
    {
      device_unlock(dev);
      return -ERANGE;
    }
  if (length > size - (uint32_t)position)
    {
      device_unlock(dev);
      return -ERANGE;
    }

  memmove(dev->surface->memory + position, buffer, length);
  dev->surface->io.flush(dev->surface->io.context,
                         (uintptr_t)dev->surface->memory + position, length);
  filep->f_pos = position + (off_t)length;
  return device_unlock(dev) < 0 ? -EIO : (ssize_t)length;
}

static off_t framebuffer_seek(struct file *filep, off_t offset, int whence)
{
  struct bcm2835_framebuffer_dev_s *dev = device(filep);
  int64_t base;
  int64_t position;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  if (!dev->registered || !dev->surface->active)
    {
      return -ENODEV;
    }

  if (whence == SEEK_SET)
    {
      base = 0;
    }
  else if (whence == SEEK_CUR)
    {
      base = filep->f_pos;
    }
  else if (whence == SEEK_END)
    {
      base = dev->surface->size_bytes;
    }
  else
    {
      return -EINVAL;
    }

  if ((offset > 0 && base > INT64_MAX - (int64_t)offset) ||
      (offset < 0 && base < INT64_MIN - (int64_t)offset))
    {
      return -EOVERFLOW;
    }
  position = base + offset;
  if (position < 0 || (uint64_t)position > dev->surface->size_bytes)
    {
      return -ERANGE;
    }

  filep->f_pos = (off_t)position;
  return filep->f_pos;
}

static int framebuffer_ioctl(struct file *filep, int command, unsigned long arg)
{
  struct bcm2835_framebuffer_dev_s *dev = device(filep);
  int ret;

  if (dev == NULL)
    {
      return -ENODEV;
    }
  ret = device_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered || !dev->surface->active)
    {
      device_unlock(dev);
      return -ENODEV;
    }

  struct bcm2835_framebuffer_surface_s *surface = dev->surface;
  if (command == FBIOGET_VIDEOINFO)
    {
      if (arg == 0)
        {
          ret = -EINVAL;
        }
      else
        {
          struct fb_videoinfo_s info;
          memset(&info, 0, sizeof(info));
          info.fmt = FB_FMT_RGB32;
          info.xres = (fb_coord_t)surface->width;
          info.yres = (fb_coord_t)surface->height;
          info.nplanes = 1;
          memcpy((void *)arg, &info, sizeof(info));
          ret = 0;
        }
    }
  else if (command == FBIOGET_PLANEINFO)
    {
      if (arg == 0 || surface->pitch_bytes > UINT16_MAX)
        {
          ret = arg == 0 ? -EINVAL : -EOVERFLOW;
        }
      else
        {
          struct fb_planeinfo_s info;
          memset(&info, 0, sizeof(info));
          info.fbmem = surface->memory;
          info.fblen = surface->size_bytes;
          info.stride = (fb_coord_t)surface->pitch_bytes;
          info.display = 0;
          info.bpp = 32;
          info.xres_virtual = surface->width;
          info.yres_virtual = surface->height;
          memcpy((void *)arg, &info, sizeof(info));
          ret = 0;
        }
    }
  else if (command == FBIOGET_VSCREENINFO)
    {
      if (arg == 0)
        {
          ret = -EINVAL;
        }
      else
        {
          struct fb_var_screeninfo info;
          memset(&info, 0, sizeof(info));
          info.xres = surface->width;
          info.yres = surface->height;
          info.xres_virtual = surface->width;
          info.yres_virtual = surface->height;
          info.bits_per_pixel = 32;
          info.red.length = info.green.length = info.blue.length = 8;
          if (surface->pixel_order == BCM2835_FRAMEBUFFER_RGB)
            {
              info.red.offset = 0;
              info.green.offset = 8;
              info.blue.offset = 16;
            }
          else
            {
              info.red.offset = 16;
              info.green.offset = 8;
              info.blue.offset = 0;
            }
          info.vmode = FB_VMODE_NONINTERLACED;
          memcpy((void *)arg, &info, sizeof(info));
          ret = 0;
        }
    }
  else if (command == FBIOGET_FSCREENINFO)
    {
      if (arg == 0)
        {
          ret = -EINVAL;
        }
      else
        {
          struct fb_fix_screeninfo info;
          memset(&info, 0, sizeof(info));
          memcpy(info.id, "bcm2835fb", sizeof("bcm2835fb"));
          info.smem_start = (unsigned long)dev->physical_start;
          info.smem_len = surface->size_bytes;
          info.type = FB_TYPE_PACKED_PIXELS;
          info.visual = FB_VISUAL_TRUECOLOR;
          info.line_length = surface->pitch_bytes;
          info.accel = FB_ACCEL_NONE;
          memcpy((void *)arg, &info, sizeof(info));
          ret = 0;
        }
    }
  else if (command == FBIOSET_BLANK)
    {
      if (arg > FB_BLANK_POWERDOWN)
        {
          ret = -EINVAL;
        }
      else if (dev->ops == NULL)
        {
          ret = -ENOTSUP;
        }
      else
        {
          ret = dev->ops->blank(dev->ops->context,
                                arg != FB_BLANK_UNBLANK);
        }
    }
  else
    {
      ret = -ENOTTY;
    }

  return device_unlock(dev) < 0 ? -EIO : ret;
}

static int framebuffer_msync(struct mm_map_entry_s *entry, void *start,
                             size_t length, int flags)
{
  struct bcm2835_framebuffer_dev_s *dev;
  uintptr_t address;
  int ret;

  (void)flags;
  if (entry == NULL || entry->priv.p == NULL || start == NULL ||
      length == 0)
    {
      return -EINVAL;
    }
  dev = entry->priv.p;
  if (dev->identity != dev)
    {
      return -ENODEV;
    }
  address = (uintptr_t)start;
  if (address < (uintptr_t)entry->vaddr ||
      address - (uintptr_t)entry->vaddr > entry->length ||
      length > entry->length -
        (address - (uintptr_t)entry->vaddr))
    {
      return -EINVAL;
    }
  ret = device_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered || !dev->surface->active ||
      dev->surface->memory != entry->vaddr)
    {
      ret = -ENODEV;
    }
  else
    {
      dev->surface->io.flush(dev->surface->io.context, address, length);
      ret = 0;
    }
  return device_unlock(dev) < 0 ? -EIO : ret;
}

static int framebuffer_munmap(struct task_group_s *group,
                              struct mm_map_entry_s *entry,
                              void *start, size_t length)
{
  struct bcm2835_framebuffer_dev_s *dev;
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
  ret = device_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->surface->active || dev->mappings == 0u ||
      dev->surface->memory != entry->vaddr ||
      dev->surface->size_bytes != entry->length)
    {
      ret = -EINVAL;
    }
  else
    {
      ret = mm_map_remove(get_group_mm(group), entry);
      if (ret == 0)
        {
          ret = bcm2835_framebuffer_surface_flush_all(dev->surface);
          dev->mappings--;
        }
    }
  return device_unlock(dev) < 0 ? -EIO : ret;
}

static int framebuffer_mmap(struct file *filep, struct mm_map_entry_s *map)
{
  struct bcm2835_framebuffer_dev_s *dev = device(filep);
  struct mm_map_s *mm = get_current_mm();
  int access;
  int failure;
  int ret;

  if (dev == NULL || map == NULL || mm == NULL || map->vaddr != NULL ||
      map->offset != 0 || map->flags != MAP_SHARED || map->prot == 0 ||
      (map->prot & ~(PROT_READ | PROT_WRITE)) != 0)
    {
      return -EINVAL;
    }
  ret = open_flags_allowed(filep->f_oflags);
  if (ret < 0)
    {
      return ret;
    }
  access = filep->f_oflags & O_ACCMODE;
  if (((map->prot & PROT_WRITE) != 0 && access == O_RDONLY) ||
      ((map->prot & PROT_READ) != 0 && access == O_WRONLY))
    {
      return -EACCES;
    }
  ret = device_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered || !dev->surface->active ||
      map->length != dev->surface->size_bytes || dev->mappings == ~0u)
    {
      ret = !dev->registered || !dev->surface->active ? -ENODEV :
        map->length != dev->surface->size_bytes ? -EINVAL : -EOVERFLOW;
      return device_unlock(dev) < 0 ? -EIO : ret;
    }

  map->vaddr = dev->surface->memory;
  map->length = dev->surface->size_bytes;
  map->offset = 0;
  map->priv.p = dev;
  map->msync = framebuffer_msync;
  map->munmap = framebuffer_munmap;
  dev->mappings++;
  ret = device_unlock(dev);
  if (ret < 0)
    {
      return ret;
    }
  ret = mm_map_add(mm, map);
  if (ret < 0)
    {
      failure = ret;
      ret = device_lock(dev);
      if (ret < 0)
        {
          return ret;
        }
      if (dev->mappings != 0u)
        {
          dev->mappings--;
        }
      ret = device_unlock(dev);
      return ret < 0 ? ret : failure;
    }
  return 0;
}

static const struct file_operations g_framebuffer_fops =
{
  .open = framebuffer_open,
  .close = framebuffer_close,
  .read = framebuffer_read,
  .write = framebuffer_write,
  .seek = framebuffer_seek,
  .ioctl = framebuffer_ioctl,
  .mmap = framebuffer_mmap,
};

int bcm2835_framebuffer_dev_register(
  struct bcm2835_framebuffer_dev_s *dev, const char *path,
  struct bcm2835_framebuffer_surface_s *surface, uintptr_t physical_start,
  const struct bcm2835_framebuffer_dev_ops_s *ops)
{
  size_t length;
  int ret;

  if (dev == NULL || path == NULL || surface == NULL ||
      !surface->active || surface->memory == NULL || physical_start == 0 ||
      path[0] != '/' || (ops != NULL && ops->blank == NULL))
    {
      return -EINVAL;
    }
  if (dev->identity != NULL)
    {
      return -EBUSY;
    }
  length = strlen(path);
  if (length == 0 || length >= sizeof(dev->path))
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
  dev->surface = surface;
  dev->ops = ops;
  dev->physical_start = physical_start;
  dev->identity = dev;
  dev->registered = true;
  ret = register_driver(dev->path, &g_framebuffer_fops, 0666, dev);
  if (ret < 0)
    {
      nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  return 0;
}

int bcm2835_framebuffer_dev_unregister(
  struct bcm2835_framebuffer_dev_s *dev)
{
  int ret;

  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  ret = device_lock(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens != 0 || dev->mappings != 0)
    {
      device_unlock(dev);
      return -EBUSY;
    }

  ret = unregister_driver(dev->path);
  if (ret < 0)
    {
      device_unlock(dev);
      return ret;
    }
  dev->registered = false;
  ret = device_unlock(dev);
  nxmutex_destroy(&dev->lock);
  memset(dev, 0, sizeof(*dev));
  return ret;
}
