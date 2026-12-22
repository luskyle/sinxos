/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sinxos/arch/irq.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/video/fb.h"
#include "sinxos/mm/map.h"
#include "sinxos/sys/mman.h"
#include "drivers/video/bcm2835_framebuffer_dev.h"

static const struct file_operations *registered_ops;
static void *registered_device;
static char registered_path[64];
static unsigned int registered_mode;
static bool lock_held, fail_lock, fail_unlock, interrupt;
static uintptr_t flush_start;
static size_t flush_length;
static unsigned int flush_calls;
static unsigned int map_add_calls;
static unsigned int map_remove_calls;
static int map_add_result;
static bool map_added;
static int blank_result;
static bool blank_argument;
static unsigned int blank_calls;
static struct mm_map_entry_s map_entry;

bool up_interrupt_context(void)
{
  return interrupt;
}

int nxmutex_init(mutex_t *mutex)
{
  *mutex = 0;
  return 0;
}

int nxmutex_destroy(mutex_t *mutex)
{
  (void)mutex;
  return 0;
}

int nxmutex_lock(mutex_t *mutex)
{
  assert(!lock_held);
  if (fail_lock)
    {
      return -EIO;
    }
  *mutex = 1;
  lock_held = true;
  return 0;
}

int nxmutex_unlock(mutex_t *mutex)
{
  assert(lock_held);
  if (fail_unlock)
    {
      return -EIO;
    }
  *mutex = 0;
  lock_held = false;
  return 0;
}

int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv)
{
  assert(strlen(path) < sizeof(registered_path));
  strcpy(registered_path, path);
  registered_ops = ops;
  registered_mode = mode;
  registered_device = priv;
  return 0;
}

int unregister_driver(const char *path)
{
  assert(registered_ops != NULL && strcmp(path, registered_path) == 0);
  registered_ops = NULL;
  registered_device = NULL;
  return 0;
}

static void flush(void *context, uintptr_t start, size_t length)
{
  assert(context == (void *)0x1234);
  flush_calls++;
  flush_start = start;
  flush_length = length;
}

static int blank(void *context, bool enabled)
{
  assert(context == (void *)0x5678);
  blank_calls++;
  blank_argument = enabled;
  return blank_result;
}

int mm_map_add(struct mm_map_s *mm, struct mm_map_entry_s *entry)
{
  assert(mm == (struct mm_map_s *)1 && entry != NULL && !map_added);
  map_add_calls++;
  if (map_add_result < 0)
    {
      return map_add_result;
    }
  map_entry = *entry;
  map_entry.flink = NULL;
  map_added = true;
  return 0;
}

int mm_map_remove(struct mm_map_s *mm, struct mm_map_entry_s *entry)
{
  assert(mm == (struct mm_map_s *)1 && entry != NULL && map_added);
  assert(entry->vaddr == map_entry.vaddr &&
         entry->length == map_entry.length &&
         entry->priv.p == map_entry.priv.p);
  map_remove_calls++;
  map_added = false;
  memset(entry, 0, sizeof(*entry));
  return 0;
}

int main(void)
{
  uint8_t memory[160];
  struct bcm2835_framebuffer_surface_s surface;
  struct bcm2835_framebuffer_info_s info =
  {
    .bus_address = 0xc1000000u,
    .size_bytes = 96,
    .pitch_bytes = 28,
    .physical_width = 5,
    .physical_height = 3,
    .virtual_width = 5,
    .virtual_height = 3,
    .depth = 32,
    .pixel_order = BCM2835_FRAMEBUFFER_RGB,
    .alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED,
    .alignment = 4096
  };
  struct bcm2835_framebuffer_flush_s io = { flush, (void *)0x1234 };
  struct bcm2835_framebuffer_dev_s dev;
  struct bcm2835_framebuffer_dev_ops_s control =
    { blank, (void *)0x5678 };
  struct bcm2835_framebuffer_dev_ops_s incomplete = { NULL, NULL };
  struct inode inode = {0};
  struct file file = {0}, second = {0};
  struct mm_map_entry_s map;
  char data[64], out[64];

  memset(&dev, 0, sizeof(dev));
  memset(memory, 0xaa, sizeof(memory));
  assert(bcm2835_framebuffer_surface_initialize(
    &surface, &info, memory, sizeof(memory), &io) == 0);
  inode.i_private = &dev;
  file.f_inode = &inode;
  second.f_inode = &inode;

  assert(bcm2835_framebuffer_dev_register(NULL, "/dev/fb0", &surface,
                                          0x10000000, &control) == -EINVAL);
  assert(bcm2835_framebuffer_dev_register(&dev, NULL, &surface,
                                          0x10000000, &control) == -EINVAL);
  assert(bcm2835_framebuffer_dev_register(&dev, "/dev/fb0", NULL,
                                          0x10000000, &control) == -EINVAL);
  assert(bcm2835_framebuffer_dev_register(&dev, "/dev/fb0", &surface, 0,
                                          &control) == -EINVAL);
  assert(bcm2835_framebuffer_dev_register(
    &dev, "/012345678901234567890123456789012", &surface, 0x10000000,
    &control) == -EINVAL);
  assert(bcm2835_framebuffer_dev_register(&dev, "/dev/fb0", &surface,
                                          0x10000000, &incomplete) ==
    -EINVAL);
  assert(bcm2835_framebuffer_dev_register(&dev, "/dev/fb0", &surface,
                                          0x10000000, &control) == 0);
  assert(registered_ops && registered_device == &dev &&
         registered_mode == 0666 && strcmp(registered_path, "/dev/fb0") == 0);
  assert(bcm2835_framebuffer_dev_register(&dev, "/dev/fb0", &surface,
                                          0x10000000, &control) == -EBUSY);

  file.f_oflags = O_RDWR;
  assert(registered_ops->open(&file) == 0 && dev.opens == 1 &&
         file.f_pos == 0);
  second.f_oflags = O_RDONLY;
  assert(registered_ops->open(&second) == 0 && dev.opens == 2);
  file.f_oflags = O_WRONLY | O_TRUNC;
  assert(registered_ops->open(&file) == -EINVAL);
  file.f_oflags = 4;
  assert(registered_ops->open(&file) == -EINVAL);
  file.f_oflags = O_WRONLY | O_APPEND;
  assert(registered_ops->open(&file) == -EINVAL);
  interrupt = true;
  file.f_oflags = O_RDWR;
  assert(registered_ops->open(&file) == -EPERM && dev.opens == 2);
  interrupt = false;
  fail_lock = true;
  assert(registered_ops->open(&file) == -EIO);
  fail_lock = false;

  file.f_oflags = O_RDWR;
  file.f_pos = 0;
  memcpy(data, "ABCD", 4);
  assert(registered_ops->write(&file, data, 4) == 4);
  assert(file.f_pos == 4 && memcmp(memory, "ABCD", 4) == 0);
  assert(flush_calls == 1 && flush_start == (uintptr_t)memory &&
         flush_length == 4);
  assert(registered_ops->write(&file, NULL, 0) == 0 && flush_calls == 1);
  assert(registered_ops->write(&file, NULL, 1) == -EINVAL);
  off_t saved = file.f_pos;
  assert(registered_ops->write(&file, data, 93) == -ERANGE &&
         file.f_pos == saved && flush_calls == 1);
  file.f_pos = 97;
  assert(registered_ops->write(&file, data, 1) == -ERANGE);
  file.f_pos = -1;
  assert(registered_ops->write(&file, data, 1) == -ERANGE);

  file.f_pos = 0;
  fail_unlock = true;
  assert(registered_ops->write(&file, "WXYZ", 4) == -EIO);
  assert(lock_held);
  lock_held = false;
  fail_unlock = false;
  assert(file.f_pos == 4 && flush_calls == 2);

  second.f_pos = 0;
  memset(out, 0, sizeof(out));
  assert(registered_ops->read(&second, out, 4) == 4);
  assert(memcmp(out, "WXYZ", 4) == 0 && second.f_pos == 4);
  second.f_oflags = O_WRONLY;
  assert(registered_ops->read(&second, out, 1) == -EBADF);
  file.f_oflags = O_RDONLY;
  assert(registered_ops->write(&file, data, 1) == -EBADF);

  file.f_oflags = O_RDWR;
  file.f_pos = 96;
  assert(registered_ops->seek(&file, 0, SEEK_SET) == 0);
  assert(registered_ops->seek(&file, 12, SEEK_SET) == 12);
  assert(registered_ops->seek(&file, 4, SEEK_CUR) == 16);
  assert(registered_ops->seek(&file, -16, SEEK_END) == 80);
  assert(registered_ops->seek(&file, 1, SEEK_END) == -ERANGE);
  assert(registered_ops->seek(&file, -97, SEEK_END) == -ERANGE);
  assert(registered_ops->seek(&file, 0, 99) == -EINVAL);
  file.f_pos = 8;
  assert(registered_ops->seek(&file, INT64_MAX, SEEK_CUR) == -EOVERFLOW);

  struct fb_videoinfo_s video;
  memset(&video, 0xaa, sizeof(video));
  assert(registered_ops->ioctl(&file, FBIOGET_VIDEOINFO, 0) == -EINVAL);
  assert(registered_ops->ioctl(&file, FBIOGET_VIDEOINFO,
                               (unsigned long)&video) == 0);
  assert(video.fmt == FB_FMT_RGB32 && video.xres == 5 && video.yres == 3 &&
         video.nplanes == 1);

  struct fb_planeinfo_s plane;
  assert(registered_ops->ioctl(&file, FBIOGET_PLANEINFO,
                               (unsigned long)&plane) == 0);
  assert(plane.fbmem == memory && plane.fblen == 96 && plane.stride == 28 &&
         plane.display == 0 && plane.bpp == 32 && plane.xres_virtual == 5 &&
         plane.yres_virtual == 3 && plane.xoffset == 0 && plane.yoffset == 0);

  struct fb_var_screeninfo var;
  assert(registered_ops->ioctl(&file, FBIOGET_VSCREENINFO,
                               (unsigned long)&var) == 0);
  assert(var.xres == 5 && var.yres == 3 && var.xres_virtual == 5 &&
         var.yres_virtual == 3 && var.bits_per_pixel == 32 &&
         var.red.offset == 0 && var.red.length == 8 && var.green.offset == 8 &&
         var.blue.offset == 16 && var.vmode == FB_VMODE_NONINTERLACED);
  surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  assert(registered_ops->ioctl(&file, FBIOGET_VSCREENINFO,
                               (unsigned long)&var) == 0);
  assert(var.red.offset == 16 && var.green.offset == 8 && var.blue.offset == 0);
  surface.pixel_order = BCM2835_FRAMEBUFFER_RGB;

  struct fb_fix_screeninfo fixed;
  assert(registered_ops->ioctl(&file, FBIOGET_FSCREENINFO,
                               (unsigned long)&fixed) == 0);
  assert(memcmp(fixed.id, "bcm2835fb", 10) == 0 &&
         fixed.smem_start == 0x10000000 && fixed.smem_len == 96 &&
         fixed.type == FB_TYPE_PACKED_PIXELS &&
         fixed.visual == FB_VISUAL_TRUECOLOR && fixed.line_length == 28 &&
         fixed.accel == FB_ACCEL_NONE);
  assert(registered_ops->ioctl(&file, FBIOPAN_DISPLAY,
                               (unsigned long)&plane) == -ENOTTY);
  blank_result = -EIO;
  assert(registered_ops->ioctl(&file, FBIOSET_BLANK, 1) == -EIO &&
         blank_calls == 1u && blank_argument);
  blank_result = 0;
  assert(registered_ops->ioctl(&file, FBIOSET_BLANK, 0) == 0 &&
         blank_calls == 2u && !blank_argument);
  assert(registered_ops->ioctl(&file, FBIOSET_BLANK, 4) == 0 &&
         blank_calls == 3u && blank_argument);
  assert(registered_ops->ioctl(&file, FBIOSET_BLANK, 5) == -EINVAL &&
         blank_calls == 3u);
  assert(registered_ops->ioctl(&file, 0, 0) == -ENOTTY);

  memset(&map, 0, sizeof(map));
  map.length = 96;
  map.prot = PROT_READ;
  map.flags = MAP_SHARED;
  file.f_oflags = O_RDONLY;
  assert(registered_ops->mmap(&file, NULL) == -EINVAL);
  map.prot = PROT_WRITE;
  assert(registered_ops->mmap(&file, &map) == -EACCES);
  file.f_oflags = O_WRONLY;
  map.prot = PROT_READ;
  second.f_oflags = O_WRONLY;
  assert(registered_ops->mmap(&second, &map) == -EACCES);
  file.f_oflags = O_RDWR;
  map.prot = PROT_READ | PROT_WRITE;
  map.flags = MAP_PRIVATE;
  assert(registered_ops->mmap(&file, &map) == -EINVAL);
  map.flags = MAP_SHARED;
  map.prot = PROT_EXEC;
  assert(registered_ops->mmap(&file, &map) == -EINVAL);
  map.prot = PROT_READ | PROT_WRITE;
  map.offset = 1;
  assert(registered_ops->mmap(&file, &map) == -EINVAL);
  map.offset = 0;
  map.length = 95;
  assert(registered_ops->mmap(&file, &map) == -EINVAL);
  assert(map_add_calls == 0u && dev.mappings == 0u);

  map.length = 96;
  map_add_result = -ENOMEM;
  assert(registered_ops->mmap(&file, &map) == -ENOMEM);
  assert(dev.mappings == 0u && !map_added && map_add_calls == 1u);
  map_add_result = 0;
  memset(&map, 0, sizeof(map));
  map.length = 96;
  map.prot = PROT_READ | PROT_WRITE;
  map.flags = MAP_SHARED;
  assert(registered_ops->mmap(&file, &map) == 0);
  assert(dev.mappings == 1u && map_added && map_add_calls == 2u &&
         map.vaddr == memory && map.priv.p == &dev &&
         map.msync != NULL && map.munmap != NULL);

  unsigned int flushes = flush_calls;
  assert(map_entry.msync(&map_entry, memory + 3, 5, 0) == 0);
  assert(flush_calls == flushes + 1u &&
         flush_start == (uintptr_t)memory + 3u && flush_length == 5u);
  assert(map_entry.msync(&map_entry, memory + 90, 7, 0) == -EINVAL);
  assert(map_entry.msync(&map_entry, memory + 3, 0, 0) == -EINVAL);
  assert(flush_calls == flushes + 1u);

  assert(bcm2835_framebuffer_dev_unregister(&dev) == -EBUSY);
  file.f_oflags = O_RDWR;
  assert(registered_ops->close(&file) == 0 && dev.opens == 1);
  assert(registered_ops->close(&second) == 0 && dev.opens == 0);
  assert(registered_ops->close(&file) == -EUCLEAN);
  assert(bcm2835_framebuffer_dev_unregister(&dev) == -EBUSY);
  assert(map_entry.munmap(NULL, &map_entry, memory, 95) == -EINVAL);
  flushes = flush_calls;
  assert(map_entry.munmap(NULL, &map_entry, memory, 96) == 0);
  assert(!map_added && map_remove_calls == 1u && dev.mappings == 0u &&
         flush_calls == flushes + 1u &&
         flush_start == (uintptr_t)memory && flush_length == 96u);
  assert(bcm2835_framebuffer_dev_unregister(&dev) == 0);
  assert(dev.identity == NULL && registered_ops == NULL && !lock_held);
  assert(bcm2835_framebuffer_dev_unregister(&dev) == -ENODEV);
  puts("BCM2835 framebuffer device tests passed.");
  return 0;
}
