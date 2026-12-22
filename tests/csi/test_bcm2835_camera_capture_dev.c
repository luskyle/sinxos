// SPDX-License-Identifier: Apache-2.0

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
#include "sinxos/mm/map.h"
#include "sinxos/sys/mman.h"
#include "drivers/media/bcm2835_camera_capture_dev.h"

enum fake_event_e
{
  FAKE_FRAME,
  FAKE_RELEASE,
  FAKE_RECOVER
};

struct fake_context_s
{
  uint8_t data[32];
  uint32_t size;
  uintptr_t address;
  unsigned int frame_calls;
  unsigned int release_calls;
  unsigned int recover_calls;
  unsigned int last_poll_limit;
  int frame_error;
  int release_error;
  int recover_error;
  int ready_result;
  void (*notify)(void *context, uint32_t events);
  void *notify_context;
};

static unsigned int g_scenarios;
static const struct file_operations *g_fops;
static void *g_private;
static char g_path[64];
static unsigned int g_mode;
static unsigned int g_register_calls;
static unsigned int g_unregister_calls;
static unsigned int g_mutex_init_calls;
static unsigned int g_mutex_destroy_calls;
static int g_register_result;
static int g_unregister_result;
static bool g_driver_registered;
static bool g_lock_held;
static bool g_fail_lock;
static bool g_interrupt;
static unsigned int g_events[64];
static unsigned int g_event_count;
static unsigned int g_poll_notify_calls;
static struct pollfd *g_poll_notify_fds;
static uint32_t g_poll_notify_events;
static unsigned int g_map_add_calls;
static unsigned int g_map_remove_calls;
static int g_map_add_error;
static bool g_map_added;
static struct mm_map_entry_s g_map_entry;

static void event(unsigned int value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

int nxmutex_init(mutex_t *mutex)
{
  g_mutex_init_calls++;
  *mutex = 0;
  return 0;
}

int nxmutex_destroy(mutex_t *mutex)
{
  g_mutex_destroy_calls++;
  assert(*mutex == 0);
  return 0;
}

int nxmutex_lock(mutex_t *mutex)
{
  assert(!g_lock_held);
  if (g_fail_lock)
    {
      return -EIO;
    }
  *mutex = 1;
  g_lock_held = true;
  return 0;
}

int nxmutex_unlock(mutex_t *mutex)
{
  assert(g_lock_held);
  *mutex = 0;
  g_lock_held = false;
  return 0;
}

int register_driver(const char *path, const struct file_operations *fops,
                    unsigned int mode, void *priv)
{
  g_register_calls++;
  if (g_register_result < 0)
    {
      return g_register_result;
    }
  assert(strlen(path) < sizeof(g_path));
  strcpy(g_path, path);
  g_fops = fops;
  g_mode = mode;
  g_private = priv;
  g_driver_registered = true;
  return 0;
}

int unregister_driver(const char *path)
{
  g_unregister_calls++;
  assert(g_driver_registered && g_fops != NULL);
  assert(strcmp(path, g_path) == 0);
  if (g_unregister_result < 0)
    {
      return g_unregister_result;
    }
  g_fops = NULL;
  g_private = NULL;
  g_driver_registered = false;
  return 0;
}

void poll_notify(struct pollfd **fds, int count, pollevent_t events)
{
  assert(fds != NULL && count == 1 && fds[0] != NULL);
  g_poll_notify_calls++;
  g_poll_notify_fds = fds[0];
  g_poll_notify_events = events;
  fds[0]->revents |= events;
}

int mm_map_add(struct mm_map_s *mm, struct mm_map_entry_s *entry)
{
  assert(mm == (struct mm_map_s *)1 && entry != NULL && !g_map_added);
  g_map_add_calls++;
  if (g_map_add_error < 0)
    {
      return g_map_add_error;
    }
  g_map_entry = *entry;
  g_map_entry.flink = NULL;
  g_map_added = true;
  return 0;
}

int mm_map_remove(struct mm_map_s *mm, struct mm_map_entry_s *entry)
{
  assert(mm == (struct mm_map_s *)1 && entry != NULL && g_map_added);
  assert(entry->vaddr == g_map_entry.vaddr &&
         entry->length == g_map_entry.length &&
         entry->priv.p == g_map_entry.priv.p);
  g_map_remove_calls++;
  g_map_added = false;
  memset(entry, 0, sizeof(*entry));
  return 0;
}

static void reset_model(void)
{
  g_fops = NULL;
  g_private = NULL;
  g_path[0] = '\0';
  g_mode = 0;
  g_register_calls = 0;
  g_unregister_calls = 0;
  g_mutex_init_calls = 0;
  g_mutex_destroy_calls = 0;
  g_register_result = 0;
  g_unregister_result = 0;
  g_driver_registered = false;
  g_lock_held = false;
  g_fail_lock = false;
  g_interrupt = false;
  g_event_count = 0;
  g_poll_notify_calls = 0;
  g_poll_notify_fds = NULL;
  g_poll_notify_events = 0;
  g_map_add_calls = 0;
  g_map_remove_calls = 0;
  g_map_add_error = 0;
  g_map_added = false;
  memset(&g_map_entry, 0, sizeof(g_map_entry));
}

static void fake_reset(struct fake_context_s *context)
{
  memset(context, 0, sizeof(*context));
  context->address = (uintptr_t)context->data;
  context->size = 12u;
  memcpy(context->data, "abcdefghijkl", 12u);
}

static int fake_frame(void *opaque,
                      unsigned int poll_limit,
                      struct bcm2835_camera_capture_dev_frame_s *frame)
{
  struct fake_context_s *context = opaque;

  event(FAKE_FRAME);
  context->frame_calls++;
  context->last_poll_limit = poll_limit;
  if (context->frame_error < 0)
    {
      return context->frame_error;
    }
  frame->cpu_address = context->address;
  frame->size_bytes = context->size;
  return 0;
}

static int fake_release(void *opaque)
{
  struct fake_context_s *context = opaque;

  event(FAKE_RELEASE);
  context->release_calls++;
  return context->release_error;
}

static int fake_recover(void *opaque)
{
  struct fake_context_s *context = opaque;

  event(FAKE_RECOVER);
  context->recover_calls++;
  return context->recover_error;
}

static int fake_ready(void *opaque)
{
  struct fake_context_s *context = opaque;

  return context->ready_result;
}

static void fake_set_notify(void *opaque,
                            void (*notify)(void *context, uint32_t events),
                            void *notify_context)
{
  struct fake_context_s *context = opaque;

  context->notify = notify;
  context->notify_context = notify_context;
}

static const struct bcm2835_camera_capture_dev_ops_s g_fake_ops =
{
  .frame = fake_frame,
  .release = fake_release,
  .recover = fake_recover,
  .ready = fake_ready,
  .set_notify = fake_set_notify
};

static void register_ok(struct bcm2835_camera_capture_dev_s *dev,
                        struct fake_context_s *context)
{
  memset(dev, 0, sizeof(*dev));
  assert(bcm2835_camera_capture_dev_register(dev, "/dev/camera0",
                                              &g_fake_ops, context) == 0);
  assert(g_fops != NULL && g_private == dev && g_mode == 0444u &&
         strcmp(g_path, "/dev/camera0") == 0);
  assert(context->notify != NULL && context->notify_context == dev);
}

static void attach_file(struct bcm2835_camera_capture_dev_s *dev,
                        struct inode *inode, struct file *file)
{
  memset(inode, 0, sizeof(*inode));
  memset(file, 0, sizeof(*file));
  inode->i_private = dev;
  file->f_inode = inode;
  file->f_oflags = O_RDONLY;
}

static void open_ok(struct bcm2835_camera_capture_dev_s *dev,
                    struct inode *inode, struct file *file)
{
  attach_file(dev, inode, file);
  assert(g_fops->open(file) == 0);
  assert(dev->opens == 1u && file->f_pos == 0);
}

static void test_registration_and_open(void)
{
  static const struct bcm2835_camera_capture_dev_ops_s incomplete =
    { .frame = fake_frame };
  struct bcm2835_camera_capture_dev_s dev;
  struct fake_context_s context;
  struct inode inode;
  struct inode second_inode;
  struct file file;

  reset_model();
  fake_reset(&context);
  memset(&dev, 0, sizeof(dev));
  assert(bcm2835_camera_capture_dev_register(NULL, "/dev/camera0",
                                              &g_fake_ops, &context) == -EINVAL);
  assert(bcm2835_camera_capture_dev_register(&dev, NULL,
                                              &g_fake_ops, &context) == -EINVAL);
  assert(bcm2835_camera_capture_dev_register(&dev, "/dev/camera0",
                                              NULL, &context) == -EINVAL);
  assert(bcm2835_camera_capture_dev_register(&dev, "/dev/camera0",
                                              &incomplete,
                                              &context) == -EINVAL);
  assert(bcm2835_camera_capture_dev_register(&dev, "dev/camera0",
                                              &g_fake_ops, &context) == -EINVAL);
  assert(bcm2835_camera_capture_dev_register(
    &dev, "/012345678901234567890123456789012",
    &g_fake_ops, &context) == -EINVAL);
  assert(g_register_calls == 0u && dev.identity == NULL);

  g_register_result = -EEXIST;
  assert(bcm2835_camera_capture_dev_register(&dev, "/dev/camera0",
                                              &g_fake_ops, &context) == -EEXIST);
  assert(g_register_calls == 1u && g_mutex_init_calls == 1u &&
         g_mutex_destroy_calls == 1u && dev.identity == NULL &&
         dev.registered == false && !g_lock_held);

  reset_model();
  register_ok(&dev, &context);
  assert(dev.identity == &dev && dev.registered && dev.state ==
         BCM2835_CAMERA_CAPTURE_DEV_IDLE);
  assert(bcm2835_camera_capture_dev_register(&dev, "/dev/other",
                                              &g_fake_ops, &context) == -EINVAL);

  attach_file(&dev, &inode, &file);
  file.f_oflags = O_WRONLY;
  assert(g_fops->open(&file) == -EACCES);
  file.f_oflags = O_RDWR;
  assert(g_fops->open(&file) == -EACCES);
  g_interrupt = true;
  file.f_oflags = O_RDONLY;
  assert(g_fops->open(&file) == -EPERM && dev.opens == 0u);
  g_interrupt = false;
  assert(g_fops->open(&file) == 0 && dev.opens == 1u);
  struct file second;
  attach_file(&dev, &second_inode, &second);
  assert(g_fops->open(&second) == -EBUSY && dev.opens == 1u);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == -EBUSY);
  assert(dev.registered && g_driver_registered);
  assert(g_fops->close(&file) == 0 && dev.opens == 0u);
  assert(g_fops->close(&file) == -EUCLEAN);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == 0);
  assert(dev.identity == NULL && !dev.registered && !g_driver_registered);
  assert(context.notify == NULL && context.notify_context == NULL);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == -ENODEV);
  g_scenarios++;
}

static void test_short_reads_and_drain(void)
{
  struct bcm2835_camera_capture_dev_s dev;
  struct fake_context_s context;
  struct bcm2835_camera_capture_dev_status_s status;
  struct inode inode;
  struct file file;
  char output[32];

  reset_model();
  fake_reset(&context);
  register_ok(&dev, &context);
  open_ok(&dev, &inode, &file);

  assert(g_fops->read(&file, NULL, 0) == 0 && context.frame_calls == 0u);
  assert(g_fops->read(&file, NULL, 1) == -EINVAL &&
         context.frame_calls == 0u);
  file.f_oflags = O_RDWR;
  assert(g_fops->read(&file, output, 1) == -EBADF);
  file.f_oflags = O_RDONLY;
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_STATUS,
                       (unsigned long)&status) == 0);
  assert(status.state == BCM2835_CAMERA_CAPTURE_DEV_IDLE &&
         status.size_bytes == 0u && status.offset == 0u &&
         status.last_error == 0 && status.opens == 1u);

  assert(g_fops->read(&file, output, 3) == 3);
  assert(memcmp(output, "abc", 3u) == 0 && context.frame_calls == 1u &&
         context.last_poll_limit ==
         BCM2835_CAMERA_CAPTURE_DEV_DEFAULT_POLL_LIMIT);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_READING &&
         dev.offset == 3u && file.f_pos == 3);
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER, 0) == 0);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_READING &&
         dev.offset == 3u && file.f_pos == 3 &&
         context.recover_calls == 0u);
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_STATUS,
                       (unsigned long)&status) == 0);
  assert(status.state == BCM2835_CAMERA_CAPTURE_DEV_READING &&
         status.size_bytes == 12u && status.offset == 3u);

  assert(g_fops->read(&file, output, 4) == 4);
  assert(memcmp(output, "defg", 4u) == 0 && context.frame_calls == 1u &&
         context.release_calls == 0u && dev.offset == 7u);
  assert(g_fops->read(&file, output, SIZE_MAX) == 5);
  assert(memcmp(output, "hijkl", 5u) == 0 && dev.offset == 12u);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_DRAINED &&
         context.release_calls == 0u);
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_STATUS,
                       (unsigned long)&status) == 0);
  assert(status.state == BCM2835_CAMERA_CAPTURE_DEV_DRAINED &&
         status.size_bytes == 12u && status.offset == 12u);

  memcpy(context.data, "zyxwvutsrqpo", 12u);
  assert(g_fops->read(&file, output, 2) == 2);
  assert(memcmp(output, "zy", 2u) == 0 && context.release_calls == 1u &&
         context.frame_calls == 2u &&
         g_event_count == 3u && g_events[0] == FAKE_FRAME &&
         g_events[1] == FAKE_RELEASE && g_events[2] == FAKE_FRAME);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_READING &&
         dev.offset == 2u);
  assert(g_fops->close(&file) == 0);
  assert(context.release_calls == 2u &&
         dev.state == BCM2835_CAMERA_CAPTURE_DEV_IDLE &&
         dev.offset == 0u && dev.opens == 0u && file.f_pos == 0);
  assert(g_event_count == 4u && g_events[3] == FAKE_RELEASE);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == 0);
  g_scenarios++;
}

static void test_close_and_release_fault(void)
{
  struct bcm2835_camera_capture_dev_s dev;
  struct fake_context_s context;
  struct bcm2835_camera_capture_dev_status_s status;
  struct inode inode;
  struct file file;
  char output[32];
  unsigned int recover_calls;

  reset_model();
  fake_reset(&context);
  register_ok(&dev, &context);
  open_ok(&dev, &inode, &file);
  assert(g_fops->read(&file, output, sizeof(output)) == 12);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_DRAINED);
  assert(g_fops->close(&file) == 0);
  assert(context.release_calls == 1u &&
         dev.state == BCM2835_CAMERA_CAPTURE_DEV_IDLE);

  open_ok(&dev, &inode, &file);
  assert(g_fops->read(&file, output, sizeof(output)) == 12);
  context.release_error = -EIO;
  assert(g_fops->close(&file) == -EIO);
  assert(dev.opens == 0u &&
         dev.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
         dev.last_error == -EIO);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == -EUCLEAN);
  assert(dev.registered && g_driver_registered);

  assert(g_fops->open(&file) == 0 && dev.opens == 1u);
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_STATUS,
                       (unsigned long)&status) == 0);
  assert(status.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
         status.last_error == -EIO && status.size_bytes == 12u &&
         status.offset == 12u);
  context.recover_error = -EIO;
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER, 0) ==
         -EIO);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
         dev.last_error == -EIO && context.recover_calls == 1u);
  context.recover_error = 0;
  context.release_error = 0;
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER, 0) == 0);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_IDLE &&
         dev.last_error == 0 && dev.offset == 0u && context.recover_calls == 2u);
  recover_calls = context.recover_calls;
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER, 0) == 0);
  assert(context.recover_calls == recover_calls);
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_STATUS, 0) ==
         -EINVAL);
  assert(g_fops->ioctl(&file, 0, 0) == -ENOTTY);
  assert(g_fops->close(&file) == 0);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == 0);
  g_scenarios++;
}

static void test_capture_and_invalid_frame_faults(void)
{
  struct bcm2835_camera_capture_dev_s dev;
  struct fake_context_s context;
  struct bcm2835_camera_capture_dev_status_s status;
  struct inode inode;
  struct file file;
  char output[32];

  reset_model();
  fake_reset(&context);
  register_ok(&dev, &context);
  open_ok(&dev, &inode, &file);
  context.frame_error = -EIO;
  assert(g_fops->read(&file, output, sizeof(output)) == -EIO);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
         dev.last_error == -EIO && dev.offset == 0u && context.frame_calls == 1u);
  assert(g_fops->read(&file, output, sizeof(output)) == -EUCLEAN);
  assert(context.frame_calls == 1u);
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_STATUS,
                       (unsigned long)&status) == 0);
  assert(status.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
         status.last_error == -EIO && status.size_bytes == 0u);
  assert(g_fops->close(&file) == 0 && dev.opens == 0u &&
         dev.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == -EUCLEAN);
  assert(g_fops->open(&file) == 0 && dev.state ==
         BCM2835_CAMERA_CAPTURE_DEV_FAULT);
  context.frame_error = 0;
  assert(bcm2835_camera_capture_dev_recover(&dev) == 0);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_IDLE);

  context.address = 0;
  assert(g_fops->read(&file, output, sizeof(output)) == -EUCLEAN);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
         context.release_calls == 1u);
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER, 0) == 0);

  context.address = (uintptr_t)context.data;
  context.size = 0u;
  assert(g_fops->read(&file, output, sizeof(output)) == -EUCLEAN);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
         context.release_calls == 2u);
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER, 0) == 0);

  context.address = UINTPTR_MAX - 3u;
  context.size = 8u;
  context.release_error = -EIO;
  assert(g_fops->read(&file, output, sizeof(output)) == -EIO);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
         dev.last_error == -EIO && context.release_calls == 3u);
  context.release_error = 0;
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER, 0) == 0);
  assert(g_fops->close(&file) == 0);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == 0);
  g_scenarios++;
}

static void test_unregister_retry_and_lock_faults(void)
{
  struct bcm2835_camera_capture_dev_s dev;
  struct fake_context_s context;
  struct inode inode;
  struct file file;
  char output[8];

  reset_model();
  fake_reset(&context);
  register_ok(&dev, &context);
  open_ok(&dev, &inode, &file);
  assert(g_fops->close(&file) == 0);
  g_unregister_result = -EBUSY;
  assert(bcm2835_camera_capture_dev_unregister(&dev) == -EBUSY);
  assert(dev.identity == &dev && dev.registered && g_driver_registered &&
         g_fops != NULL && g_unregister_calls == 1u);
  assert(context.notify != NULL && context.notify_context == &dev);
  g_unregister_result = 0;
  assert(bcm2835_camera_capture_dev_unregister(&dev) == 0);
  assert(dev.identity == NULL && !dev.registered && !g_driver_registered &&
         g_unregister_calls == 2u);

  reset_model();
  fake_reset(&context);
  register_ok(&dev, &context);
  attach_file(&dev, &inode, &file);
  g_fail_lock = true;
  assert(g_fops->open(&file) == -EIO && dev.opens == 0u);
  g_fail_lock = false;
  assert(g_fops->open(&file) == 0);
  g_fail_lock = true;
  assert(g_fops->read(&file, output, sizeof(output)) == -EIO &&
         context.frame_calls == 0u);
  g_fail_lock = false;
  g_interrupt = true;
  assert(g_fops->read(&file, output, sizeof(output)) == -EPERM);
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_STATUS,
                       (unsigned long)&context) == -EPERM);
  assert(g_fops->close(&file) == -EPERM && dev.opens == 1u);
  g_interrupt = false;
  assert(g_fops->close(&file) == 0 && dev.opens == 0u);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == 0);
  g_scenarios++;
}

static void test_poll_and_notification(void)
{
  struct bcm2835_camera_capture_dev_s dev;
  struct fake_context_s context;
  struct inode inode;
  struct file file;
  struct pollfd pollfd = {0};
  struct pollfd second = {0};
  char output[12];
  unsigned int notifications;

  reset_model();
  fake_reset(&context);
  register_ok(&dev, &context);
  open_ok(&dev, &inode, &file);
  assert(g_fops->poll(&file, NULL, true) == -EINVAL);
  file.f_oflags = O_RDWR;
  assert(g_fops->poll(&file, &pollfd, true) == -EBADF);
  file.f_oflags = O_RDONLY;
  assert(g_fops->poll(&file, &pollfd, true) == 0);
  assert(pollfd.revents == 0u && pollfd.priv == &dev &&
         dev.poll == &pollfd && g_poll_notify_fds == &pollfd &&
         g_poll_notify_events == 0u);
  assert(g_fops->poll(&file, &second, true) == -EBUSY);

  notifications = g_poll_notify_calls;
  context.notify(context.notify_context,
                 BCM2835_CAMERA_CAPTURE_DEV_EVENT_READY);
  assert(dev.notified && (pollfd.revents & POLLIN) != 0 &&
         g_poll_notify_calls == notifications + 1u &&
         g_poll_notify_events == POLLIN);
  context.notify(context.notify_context,
                 BCM2835_CAMERA_CAPTURE_DEV_EVENT_FAULT);
  assert((pollfd.revents & POLLERR) != 0 &&
         g_poll_notify_events == POLLERR);
  assert(g_fops->poll(&file, &pollfd, false) == 0);
  assert(dev.poll == NULL && pollfd.priv == NULL);
  assert(g_fops->poll(&file, &pollfd, false) == -EINVAL);

  memset(&pollfd, 0, sizeof(pollfd));
  context.ready_result = 1;
  assert(g_fops->poll(&file, &pollfd, true) == 0 &&
         (pollfd.revents & POLLIN) != 0);
  assert(g_fops->poll(&file, &pollfd, false) == 0);
  memset(&pollfd, 0, sizeof(pollfd));
  context.ready_result = -EIO;
  assert(g_fops->poll(&file, &pollfd, true) == 0 &&
         (pollfd.revents & POLLERR) != 0);
  assert(g_fops->poll(&file, &pollfd, false) == 0);

  context.ready_result = 0;
  assert(g_fops->read(&file, output, 3) == 3);
  memset(&pollfd, 0, sizeof(pollfd));
  assert(g_fops->poll(&file, &pollfd, true) == 0 &&
         (pollfd.revents & POLLIN) != 0);
  assert(g_fops->poll(&file, &pollfd, false) == 0);
  assert(g_fops->read(&file, output, sizeof(output)) == 9);
  memset(&pollfd, 0, sizeof(pollfd));
  assert(g_fops->poll(&file, &pollfd, true) == 0 &&
         dev.state == BCM2835_CAMERA_CAPTURE_DEV_DRAINED &&
         (pollfd.revents & POLLIN) != 0);
  assert(g_fops->poll(&file, &pollfd, false) == 0);
  assert(g_fops->close(&file) == 0);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == 0);

  reset_model();
  fake_reset(&context);
  register_ok(&dev, &context);
  open_ok(&dev, &inode, &file);
  context.frame_error = -EIO;
  assert(g_fops->read(&file, output, 1) == -EIO);
  memset(&pollfd, 0, sizeof(pollfd));
  assert(g_fops->poll(&file, &pollfd, true) == 0 &&
         (pollfd.revents & POLLERR) != 0);
  assert(g_fops->poll(&file, &pollfd, false) == 0);
  assert(g_fops->close(&file) == 0);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == -EUCLEAN);
  assert(g_fops->open(&file) == 0);
  assert(bcm2835_camera_capture_dev_recover(&dev) == 0);
  assert(g_fops->close(&file) == 0);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == 0);
  g_scenarios++;
}

static void test_readonly_mmap_and_unmap(void)
{
  struct bcm2835_camera_capture_dev_s dev;
  struct fake_context_s context;
  struct inode inode;
  struct file file;
  struct mm_map_entry_s map;
  struct pollfd pollfd = {0};
  char output[16];
  unsigned int notifications;

  reset_model();
  fake_reset(&context);
  register_ok(&dev, &context);
  open_ok(&dev, &inode, &file);
  memset(&map, 0, sizeof(map));
  map.length = 12u;
  map.prot = PROT_READ;
  map.flags = MAP_SHARED;

  assert(g_fops->mmap(&file, NULL) == -EINVAL);
  file.f_oflags = O_RDWR;
  assert(g_fops->mmap(&file, &map) == -EBADF);
  file.f_oflags = O_RDONLY;
  map.vaddr = output;
  assert(g_fops->mmap(&file, &map) == -EINVAL);
  map.vaddr = NULL;
  map.flags = MAP_PRIVATE;
  assert(g_fops->mmap(&file, &map) == -EINVAL);
  map.flags = MAP_SHARED;
  map.prot = PROT_READ | PROT_WRITE;
  assert(g_fops->mmap(&file, &map) == -EINVAL);
  map.prot = PROT_READ;
  map.offset = 1;
  assert(g_fops->mmap(&file, &map) == -EINVAL);
  map.offset = 0;
  map.length = 11u;
  assert(context.frame_calls == 0u && g_map_add_calls == 0u);
  assert(g_fops->mmap(&file, &map) == -EINVAL);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_IDLE &&
         context.frame_calls == 1u && context.release_calls == 1u &&
         !g_map_added);

  map.length = 12u;
  context.frame_error = -ENOMEM;
  assert(g_fops->mmap(&file, &map) == -ENOMEM);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
         !g_map_added && context.frame_calls == 2u &&
         context.release_calls == 1u);
  context.frame_error = 0;
  assert(g_fops->ioctl(&file, BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER, 0) == 0);

  assert(g_fops->mmap(&file, &map) == 0);
  assert(g_map_added && g_map_add_calls == 1u &&
         context.frame_calls == 3u && context.release_calls == 1u &&
         dev.state == BCM2835_CAMERA_CAPTURE_DEV_MAPPED &&
         dev.map_address == context.address && dev.map_length == 12u &&
         map.vaddr == context.data && map.priv.p == &dev &&
         map.munmap != NULL && map.msync == NULL);
  assert(g_fops->read(&file, output, sizeof(output)) == -EBUSY);
  assert(g_fops->close(&file) == 0 && dev.opens == 0u);
  assert(dev.state == BCM2835_CAMERA_CAPTURE_DEV_MAPPED &&
         context.release_calls == 1u);
  assert(g_fops->open(&file) == -EBUSY && dev.opens == 0u);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == -EBUSY);
  assert(g_fops->poll(&file, &pollfd, true) == 0 &&
         pollfd.revents == 0u);
  notifications = g_poll_notify_calls;
  context.notify(context.notify_context,
                 BCM2835_CAMERA_CAPTURE_DEV_EVENT_READY);
  assert(dev.notified && pollfd.revents == 0u &&
         g_poll_notify_calls == notifications);
  assert(g_fops->poll(&file, &pollfd, false) == 0);

  assert(g_map_entry.munmap(NULL, &g_map_entry, context.data, 11u) == -EINVAL);
  assert(g_map_added && dev.state == BCM2835_CAMERA_CAPTURE_DEV_MAPPED);
  assert(g_map_entry.munmap(NULL, &g_map_entry, context.data, 12u) == 0);
  assert(!g_map_added && g_map_remove_calls == 1u &&
         context.release_calls == 2u &&
         dev.state == BCM2835_CAMERA_CAPTURE_DEV_IDLE &&
         dev.map_address == 0u && dev.map_length == 0u);
  assert(g_fops->open(&file) == 0 && g_fops->close(&file) == 0);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == 0);

  reset_model();
  fake_reset(&context);
  register_ok(&dev, &context);
  open_ok(&dev, &inode, &file);
  memset(&map, 0, sizeof(map));
  map.length = 12u;
  map.prot = PROT_READ;
  map.flags = MAP_SHARED;
  g_map_add_error = -ENOMEM;
  assert(g_fops->mmap(&file, &map) == -ENOMEM);
  assert(!g_map_added && dev.state == BCM2835_CAMERA_CAPTURE_DEV_IDLE &&
         dev.map_address == 0u && context.frame_calls == 1u &&
         context.release_calls == 1u);
  g_map_add_error = 0;
  memset(&map, 0, sizeof(map));
  map.length = 12u;
  map.prot = PROT_READ;
  map.flags = MAP_SHARED;
  assert(g_fops->mmap(&file, &map) == 0 && g_map_added);
  context.release_error = -EIO;
  assert(g_map_entry.munmap(NULL, &g_map_entry, context.data, 12u) == -EIO);
  assert(!g_map_added && dev.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT &&
         dev.map_address == 0u && dev.last_error == -EIO);
  assert(g_fops->close(&file) == 0 && dev.state ==
         BCM2835_CAMERA_CAPTURE_DEV_FAULT);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == -EUCLEAN);
  context.release_error = 0;
  assert(g_fops->open(&file) == 0 &&
         bcm2835_camera_capture_dev_recover(&dev) == 0 &&
         dev.state == BCM2835_CAMERA_CAPTURE_DEV_IDLE);
  assert(g_fops->close(&file) == 0);
  assert(bcm2835_camera_capture_dev_unregister(&dev) == 0);
  g_scenarios++;
}

int main(void)
{
  test_registration_and_open();
  test_short_reads_and_drain();
  test_close_and_release_fault();
  test_capture_and_invalid_frame_faults();
  test_unregister_retry_and_lock_faults();
  test_poll_and_notification();
  test_readonly_mmap_and_unmap();
  printf("BCM2835 camera capture device tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
