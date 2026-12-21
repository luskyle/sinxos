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
#include "drivers/video/bcm2835_framebuffer_dev.h"

static const struct file_operations *registered_ops;
static void *registered_device;
static char registered_path[64];
static unsigned int registered_mode;
static bool lock_held, fail_lock, fail_unlock, interrupt;
static uintptr_t flush_start;
static size_t flush_length;
static unsigned int flush_calls;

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
  struct inode inode = {0};
  struct file file = {0}, second = {0};
  char data[64], out[64];

  memset(&dev, 0, sizeof(dev));
  memset(memory, 0xaa, sizeof(memory));
  assert(bcm2835_framebuffer_surface_initialize(
    &surface, &info, memory, sizeof(memory), &io) == 0);
  inode.i_private = &dev;
  file.f_inode = &inode;
  second.f_inode = &inode;

  assert(bcm2835_framebuffer_dev_register(NULL, "/dev/fb0", &surface,
                                          0x10000000) == -EINVAL);
  assert(bcm2835_framebuffer_dev_register(&dev, NULL, &surface,
                                          0x10000000) == -EINVAL);
  assert(bcm2835_framebuffer_dev_register(&dev, "/dev/fb0", NULL,
                                          0x10000000) == -EINVAL);
  assert(bcm2835_framebuffer_dev_register(&dev, "/dev/fb0", &surface, 0) ==
         -EINVAL);
  assert(bcm2835_framebuffer_dev_register(
    &dev, "/012345678901234567890123456789012", &surface, 0x10000000) ==
    -EINVAL);
  assert(bcm2835_framebuffer_dev_register(&dev, "/dev/fb0", &surface,
                                          0x10000000) == 0);
  assert(registered_ops && registered_device == &dev &&
         registered_mode == 0666 && strcmp(registered_path, "/dev/fb0") == 0);
  assert(bcm2835_framebuffer_dev_register(&dev, "/dev/fb0", &surface,
                                          0x10000000) == -EBUSY);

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
  assert(registered_ops->ioctl(&file, 0, 0) == -ENOTTY);

  assert(bcm2835_framebuffer_dev_unregister(&dev) == -EBUSY);
  file.f_oflags = O_RDWR;
  assert(registered_ops->close(&file) == 0 && dev.opens == 1);
  assert(registered_ops->close(&second) == 0 && dev.opens == 0);
  assert(registered_ops->close(&file) == -EUCLEAN);
  assert(bcm2835_framebuffer_dev_unregister(&dev) == 0);
  assert(dev.identity == NULL && registered_ops == NULL && !lock_held);
  assert(bcm2835_framebuffer_dev_unregister(&dev) == -ENODEV);
  puts("BCM2835 framebuffer device tests passed.");
  return 0;
}
