/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/ioexpander/gpio.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/spinlock.h"

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

struct vfs_node
{
  bool named;
  char path[32];
  const struct file_operations *ops;
  unsigned int mode;
  void *priv;
  struct inode inode;
  unsigned int crefs;
};

static struct vfs_node g_nodes[128];
static unsigned int g_node_count;
static int g_register_error;
static int g_unregister_error;
static unsigned int g_register_calls;
static unsigned int g_unregister_calls;
static unsigned int g_live_allocations;
static unsigned int g_total_allocations;
static unsigned int g_total_frees;
static int g_fail_allocation;
static int g_fail_mutex_init;
static int g_fail_mutex_lock;
static int g_fail_mutex_unlock;
static int g_fail_mutex_destroy;
static atomic_int g_blocked_lockers;
static atomic_uintptr_t g_last_mutex;

#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
static pid_t g_signal_pid = 100;
static unsigned int g_notify_calls;
static int g_notify_result;
static struct
{
  pid_t pid;
  int signo;
  int code;
  int value;
} g_notifications[32];

pid_t getpid(void)
{
  return g_signal_pid;
}

int nxsig_notification(pid_t pid, struct sigevent *event, int code,
                       struct sigwork_s *work)
{
  assert(event != NULL && event->sigev_notify == SIGEV_SIGNAL);
  (void)work;
  assert(g_notify_calls < ARRAY_SIZE(g_notifications));
  g_notifications[g_notify_calls].pid = pid;
  g_notifications[g_notify_calls].signo = event->sigev_signo;
  g_notifications[g_notify_calls].code = code;
  g_notifications[g_notify_calls].value = event->sigev_value.sival_int;
  g_notify_calls++;
  return g_notify_result;
}
#endif

static struct vfs_node *find_node(const char *path)
{
  for (unsigned int i = 0; i < g_node_count; i++)
    {
      if (g_nodes[i].named && strcmp(g_nodes[i].path, path) == 0)
        {
          return &g_nodes[i];
        }
    }
  return NULL;
}

static unsigned int named_nodes(void)
{
  unsigned int count = 0;
  for (unsigned int i = 0; i < g_node_count; i++)
    {
      if (g_nodes[i].named)
        {
          count++;
        }
    }
  return count;
}

int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv)
{
  g_register_calls++;
  assert(path != NULL && ops != NULL);
  if (g_register_error != 0)
    {
      int ret = g_register_error;
      g_register_error = 0;
      return ret;
    }
  if (find_node(path) != NULL)
    {
      return -EEXIST;
    }
  assert(g_node_count < ARRAY_SIZE(g_nodes));
  struct vfs_node *node = &g_nodes[g_node_count++];
  memset(node, 0, sizeof(*node));
  node->named = true;
  strcpy(node->path, path);
  node->ops = ops;
  node->mode = mode;
  node->priv = priv;
  node->inode.i_private = priv;
  return 0;
}

int unregister_driver(const char *path)
{
  g_unregister_calls++;
  struct vfs_node *node = find_node(path);
  if (node == NULL)
    {
      return -ENOENT;
    }
  if (g_unregister_error != 0)
    {
      int ret = g_unregister_error;
      g_unregister_error = 0;
      return ret;
    }
  int unlink_ret = -ENXIO;
  if (node->ops->unlink != NULL)
    {
      unlink_ret = node->ops->unlink(&node->inode);
    }
  node->named = false;
  if (unlink_ret >= 0)
    {
      /* nx_unlink treats inode_remove() returning -EBUSY as success. */
      return 0;
    }
  /* unregister_driver() falls back to inode_remove() after nx_unlink fails. */
  return node->crefs == 0 ? 0 : -EBUSY;
}

irqstate_t spin_lock_irqsave(volatile spinlock_t *lock)
{
  int ret = pthread_mutex_lock((spinlock_t *)lock);
  assert(ret == 0);
  return 0;
}

void spin_unlock_irqrestore(volatile spinlock_t *lock, irqstate_t flags)
{
  (void)flags;
  int ret = pthread_mutex_unlock((spinlock_t *)lock);
  assert(ret == 0);
}

int nxmutex_init(mutex_t *mutex)
{
  if (g_fail_mutex_init)
    {
      g_fail_mutex_init = 0;
      return -EIO;
    }
  int ret = pthread_mutex_init(&mutex->mutex, NULL);
  assert(ret == 0);
  mutex->initialized = true;
  return 0;
}

int nxmutex_lock(mutex_t *mutex)
{
  assert(mutex->initialized);
  if (g_fail_mutex_lock)
    {
      g_fail_mutex_lock = 0;
      return -EIO;
    }
  int ret = pthread_mutex_trylock(&mutex->mutex);
  if (ret == EBUSY)
    {
      atomic_fetch_add(&g_blocked_lockers, 1);
      ret = pthread_mutex_lock(&mutex->mutex);
      atomic_fetch_sub(&g_blocked_lockers, 1);
    }
  assert(ret == 0);
  atomic_store(&g_last_mutex, (uintptr_t)mutex);
  return 0;
}

int nxmutex_unlock(mutex_t *mutex)
{
  assert(mutex->initialized);
  if (g_fail_mutex_unlock)
    {
      g_fail_mutex_unlock = 0;
      return -EIO;
    }
  int ret = pthread_mutex_unlock(&mutex->mutex);
  assert(ret == 0);
  if (atomic_load(&g_last_mutex) == (uintptr_t)mutex)
    {
      atomic_store(&g_last_mutex, 0);
    }
  return 0;
}

int nxmutex_destroy(mutex_t *mutex)
{
  assert(mutex->initialized);
  if (g_fail_mutex_destroy)
    {
      g_fail_mutex_destroy = 0;
      return -EIO;
    }
  int ret = pthread_mutex_destroy(&mutex->mutex);
  if (ret == EBUSY)
    {
      /* nxsem_destroy() releases holders and always succeeds for a mutex. */
      assert(pthread_mutex_unlock(&mutex->mutex) == 0);
      ret = pthread_mutex_destroy(&mutex->mutex);
    }
  assert(ret == 0);
  if (atomic_load(&g_last_mutex) == (uintptr_t)mutex)
    {
      atomic_store(&g_last_mutex, 0);
    }
  mutex->initialized = false;
  return 0;
}

void *kmm_zalloc(size_t size)
{
  assert(size > 0 && size <= 65535);
  if (g_fail_allocation)
    {
      g_fail_allocation = 0;
      return NULL;
    }
  void *memory = calloc(1, size);
  assert(memory != NULL);
  g_live_allocations++;
  g_total_allocations++;
  return memory;
}

void *kmm_malloc(size_t size)
{
  return kmm_zalloc(size);
}

void kmm_free(void *pointer)
{
  assert(pointer != NULL && g_live_allocations != 0);
  g_live_allocations--;
  g_total_frees++;
  free(pointer);
}

struct mock_gpio
{
  struct gpio_dev_s dev;
  int read_result;
  int write_result;
  int setpintype_result;
  unsigned int read_calls;
  unsigned int write_calls;
  unsigned int setpintype_calls;
  bool value;
  bool written;
  enum gpio_pintype_e requested;
#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
  pin_interrupt_t attached;
  unsigned int attach_calls;
  unsigned int enable_calls;
  int attach_result;
  int attach_null_result;
  unsigned int attach_fail_call;
  int enable_result;
  bool enabled;
#endif
};

static struct mock_gpio g_gpio0;
static struct mock_gpio g_gpio1;

static int mock_read(struct gpio_dev_s *dev, bool *value)
{
  struct mock_gpio *model = (struct mock_gpio *)dev;
  model->read_calls++;
  if (model->read_result == 0)
    {
      *value = model->value;
    }
  return model->read_result;
}

static int mock_write(struct gpio_dev_s *dev, bool value)
{
  struct mock_gpio *model = (struct mock_gpio *)dev;
  model->write_calls++;
  if (model->write_result == 0)
    {
      model->written = value;
    }
  return model->write_result;
}

static int mock_setpintype(struct gpio_dev_s *dev,
                           enum gpio_pintype_e type)
{
  struct mock_gpio *model = (struct mock_gpio *)dev;
  model->setpintype_calls++;
  model->requested = type;
  return model->setpintype_result;
}

#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
static int mock_attach(struct gpio_dev_s *dev, pin_interrupt_t callback)
{
  struct mock_gpio *model = (struct mock_gpio *)dev;
  model->attach_calls++;
  if (callback != NULL && model->attach_fail_call == model->attach_calls)
    {
      return model->attach_result;
    }
  if (callback == NULL && model->attach_null_result != 0)
    {
      return model->attach_null_result;
    }
  model->attached = callback;
  return 0;
}

static int mock_enable(struct gpio_dev_s *dev, bool enable)
{
  struct mock_gpio *model = (struct mock_gpio *)dev;
  model->enable_calls++;
  if (model->enable_result != 0)
    {
      return model->enable_result;
    }
  model->enabled = enable;
  return 0;
}
#endif

static const struct gpio_operations_s g_ops =
{
  .go_read = mock_read,
  .go_write = mock_write,
  .go_setpintype = mock_setpintype
};

#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
static const struct gpio_operations_s g_signal_ops =
{
  .go_read = mock_read,
  .go_write = mock_write,
  .go_attach = mock_attach,
  .go_enable = mock_enable,
  .go_setpintype = mock_setpintype
};
#endif

static void initialize_model(struct mock_gpio *model,
                             enum gpio_pintype_e type)
{
  memset(model, 0, sizeof(*model));
  model->dev.gp_pintype = (uint8_t)type;
  model->dev.gp_ops = &g_ops;
}

static void reset_model(void)
{
  assert(named_nodes() == 0 && g_live_allocations == 0 &&
         g_total_allocations == g_total_frees &&
         atomic_load(&g_blocked_lockers) == 0 &&
         atomic_load(&g_last_mutex) == 0);
  g_node_count = 0;
  g_register_error = 0;
  g_unregister_error = 0;
  g_register_calls = 0;
  g_unregister_calls = 0;
  g_fail_allocation = 0;
  g_fail_mutex_init = 0;
  g_fail_mutex_lock = 0;
  g_fail_mutex_unlock = 0;
  g_fail_mutex_destroy = 0;
#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
  g_signal_pid = 100;
  g_notify_calls = 0;
  g_notify_result = 0;
  memset(g_notifications, 0, sizeof(g_notifications));
#endif
  initialize_model(&g_gpio0, GPIO_INPUT_PIN);
  initialize_model(&g_gpio1, GPIO_OUTPUT_PIN);
}

static struct file open_device(struct vfs_node *node)
{
  assert(node != NULL && node->ops != NULL && node->ops->open != NULL);
  struct file file = { .f_oflags = O_RDWR, .f_inode = &node->inode };
  assert(node->ops->open(&file) == 0);
  return file;
}

static void close_device(struct vfs_node *node, struct file *file)
{
  assert(node != NULL && node->ops != NULL && node->ops->close != NULL);
  assert(node->ops->close(file) == 0);
}

static void assert_clean(void)
{
  assert(named_nodes() == 0 && g_live_allocations == 0 &&
         g_total_allocations == g_total_frees &&
         atomic_load(&g_blocked_lockers) == 0 &&
         atomic_load(&g_last_mutex) == 0);
}

static void registration_and_paths(void)
{
  reset_model();
  struct gpio_dev_s empty = { 0 };
  struct gpio_operations_s partial = { 0 };

  assert(gpio_pin_register(NULL, 0) == -EINVAL);
  assert(gpio_pin_register(&empty, 0) == -EINVAL);
  empty.gp_ops = &partial;
  assert(gpio_pin_register(&empty, 0) == -EINVAL);
  partial.go_setpintype = mock_setpintype;
  assert(gpio_pin_register(&empty, 0) == -EINVAL);
  partial.go_read = mock_read;
  empty.gp_pintype = GPIO_OUTPUT_PIN;
  assert(gpio_pin_register(&empty, 0) == -EINVAL);
  empty.gp_pintype = GPIO_INPUT_PIN;
  assert(gpio_pin_register(&g_gpio0.dev, -1) == -EINVAL);
  assert(gpio_pin_register(&g_gpio0.dev, 100) == -EINVAL);
  assert(gpio_pin_register_byname(&g_gpio0.dev, NULL) == -EINVAL);
  assert(gpio_pin_register_byname(&g_gpio0.dev, "") == -EINVAL);
  assert(gpio_pin_register_byname(&g_gpio0.dev, "a/b") == -EINVAL);
  assert(gpio_pin_register_byname(&g_gpio0.dev, "..") == -EINVAL);
  assert(gpio_pin_register_byname(&g_gpio0.dev,
    "abcdefghijklmnopqrstuvwxyz012345") == -ENAMETOOLONG);
  assert(named_nodes() == 0 && g_live_allocations == 0);

  g_fail_allocation = 1;
  assert(gpio_pin_register(&g_gpio0.dev, 0) == -ENOMEM);
  g_fail_mutex_init = 1;
  assert(gpio_pin_register(&g_gpio0.dev, 0) == -EIO);
  assert(named_nodes() == 0 && g_live_allocations == 0);

  assert(gpio_pin_register(&g_gpio0.dev, 0) == 0);
  struct vfs_node *node = find_node("/dev/gpio0");
  assert(node != NULL && node->mode == 0666 &&
         node->inode.i_private == node->priv &&
         node->ops->open != NULL && node->ops->close != NULL &&
         node->ops->ioctl != NULL && node->ops->unlink != NULL);
  assert(gpio_pin_register(&g_gpio0.dev, 1) == -EBUSY);
  assert(gpio_pin_register(&g_gpio1.dev, 0) == -EEXIST);
  assert(gpio_pin_unregister(NULL, 0) == -EINVAL);
  assert(gpio_pin_unregister(&g_gpio0.dev, 1) == -ENOENT);
  assert(gpio_pin_unregister(&g_gpio0.dev, 0) == 0);
  assert(find_node("/dev/gpio0") == NULL && node->inode.i_private == NULL);
  assert(gpio_pin_unregister(&g_gpio0.dev, 0) == -ENOENT);
  assert_clean();

  reset_model();
  assert(gpio_pin_register_byname(&g_gpio0.dev, "led_run") == 0);
  assert(find_node("/dev/led_run") != NULL);
  assert(gpio_pin_unregister_byname(&g_gpio0.dev, "led_other") == -ENOENT);
  assert(gpio_pin_unregister_byname(&g_gpio0.dev, "led_run") == 0);
  assert_clean();

  reset_model();
  g_register_error = -EIO;
  assert(gpio_pin_register(&g_gpio0.dev, 3) == -EIO);
  g_register_error = 7;
  assert(gpio_pin_register(&g_gpio0.dev, 3) == -EIO);
  assert(named_nodes() == 0 && g_live_allocations == 0);
  assert_clean();
}

static void open_close_and_unregistration(void)
{
  reset_model();
  assert(gpio_pin_register(&g_gpio0.dev, 1) == 0);
  struct vfs_node *node = find_node("/dev/gpio1");
  struct file first = open_device(node);
  struct file second = open_device(node);
  unsigned int calls = g_unregister_calls;
  assert(gpio_pin_unregister(&g_gpio0.dev, 1) == -EBUSY);
  assert(g_unregister_calls == calls);
  close_device(node, &first);
  assert(gpio_pin_unregister(&g_gpio0.dev, 1) == -EBUSY);
  close_device(node, &second);
  assert(gpio_pin_unregister(&g_gpio0.dev, 1) == 0);
  assert(node->inode.i_private == NULL);
  struct file stale = { .f_inode = &node->inode };
  assert(node->ops->open(&stale) == -ENODEV && stale.f_priv == NULL);
  assert_clean();

  reset_model();
  assert(gpio_pin_register(&g_gpio0.dev, 2) == 0);
  node = find_node("/dev/gpio2");
  struct file file = open_device(node);
  g_fail_mutex_lock = 1;
  struct file rejected = { .f_inode = &node->inode };
  assert(node->ops->open(&rejected) == -EIO && rejected.f_priv == NULL);
  close_device(node, &file);
  assert(gpio_pin_unregister(&g_gpio0.dev, 2) == 0);
  assert_clean();

  reset_model();
  assert(gpio_pin_register(&g_gpio0.dev, 3) == 0);
  node = find_node("/dev/gpio3");
  struct file failed = { .f_inode = &node->inode };
  g_fail_mutex_unlock = 1;
  assert(node->ops->open(&failed) == -EUCLEAN);
  assert(node->ops->open(&failed) == -EUCLEAN);
  assert(gpio_pin_unregister(&g_gpio0.dev, 3) == 0);
  assert_clean();

  reset_model();
  assert(gpio_pin_register(&g_gpio0.dev, 4) == 0);
  node = find_node("/dev/gpio4");
  assert(node->ops->open(NULL) == -ENODEV);
  assert(node->ops->close(NULL) == -ENODEV);
  assert(gpio_pin_unregister(&g_gpio0.dev, 4) == 0);
  assert_clean();
}

static void ioctl_lifecycle_and_errors(void)
{
  reset_model();
  assert(gpio_pin_register(&g_gpio0.dev, 5) == 0);
  struct vfs_node *node = find_node("/dev/gpio5");
  struct file file = open_device(node);
  struct mock_gpio *model = &g_gpio0;
  bool value = false;
  enum gpio_pintype_e type = GPIO_NPINTYPES;

  assert(node->ops->ioctl(&file, 0x1234, 0) == -ENOTTY);
  assert(node->ops->ioctl(&file, GPIOC_READ, 0) == -EINVAL);
  assert(node->ops->ioctl(&file, GPIOC_PINTYPE, 0) == -EINVAL);
  assert(node->ops->ioctl(&file, GPIOC_READ, (unsigned long)&value) == 0);
  assert(model->read_calls == 1 && !value);
  model->value = true;
  assert(node->ops->ioctl(&file, GPIOC_READ, (unsigned long)&value) == 0 &&
         value && model->read_calls == 2);

  assert(node->ops->ioctl(&file, GPIOC_WRITE, 1) == -EPERM);
  assert(node->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_OUTPUT_PIN) == 0);
  assert(model->setpintype_calls == 1 &&
         model->requested == GPIO_OUTPUT_PIN &&
         model->dev.gp_pintype == GPIO_OUTPUT_PIN);
  assert(node->ops->ioctl(&file, GPIOC_PINTYPE, (unsigned long)&type) == 0 &&
         type == GPIO_OUTPUT_PIN);
  assert(node->ops->ioctl(&file, GPIOC_WRITE, 2) == -EINVAL);
  assert(node->ops->ioctl(&file, GPIOC_WRITE, 1) == 0 &&
         model->write_calls == 1 && model->written);
  assert(node->ops->ioctl(&file, GPIOC_WRITE, 0) == 0 &&
         model->write_calls == 2 && !model->written);
  assert(node->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_INTERRUPT_RISING_PIN) == -ENOTSUP);
  assert(node->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_NPINTYPES) == -ENOTSUP);
#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 0) == -EINVAL);
  assert(node->ops->ioctl(&file, GPIOC_UNREGISTER, 0) == 0);
#else
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 0) == -ENOTSUP);
  assert(node->ops->ioctl(&file, GPIOC_UNREGISTER, 0) == -ENOTSUP);
#endif

  model->read_result = -ENXIO;
  assert(node->ops->ioctl(&file, GPIOC_READ, (unsigned long)&value) ==
         -ENXIO);
  model->read_result = 4;
  assert(node->ops->ioctl(&file, GPIOC_READ, (unsigned long)&value) ==
         -EIO);
  model->read_result = 0;
  model->write_result = -EIO;
  assert(node->ops->ioctl(&file, GPIOC_WRITE, 1) == -EIO);
  model->write_result = 3;
  assert(node->ops->ioctl(&file, GPIOC_WRITE, 1) == -EIO);
  model->write_result = 0;
  model->setpintype_result = -ERANGE;
  assert(node->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_INPUT_PIN_PULLUP) == -ERANGE);
  model->setpintype_result = 0;

  g_fail_mutex_lock = 1;
  assert(node->ops->ioctl(&file, GPIOC_READ, (unsigned long)&value) == -EIO);
  g_fail_mutex_unlock = 1;
  assert(node->ops->ioctl(&file, GPIOC_READ, (unsigned long)&value) ==
         -EUCLEAN);
  unsigned int calls = model->read_calls;
  assert(node->ops->ioctl(&file, GPIOC_READ, (unsigned long)&value) ==
         -EUCLEAN && model->read_calls == calls);
  close_device(node, &file);
  assert(gpio_pin_unregister(&g_gpio0.dev, 5) == 0);
  assert_clean();
}

static void unregister_failures_and_quarantine(void)
{
  reset_model();
  assert(gpio_pin_register(&g_gpio0.dev, 10) == 0);
  g_fail_mutex_lock = 1;
  assert(gpio_pin_unregister(&g_gpio0.dev, 10) == -EIO);
  struct vfs_node *node = find_node("/dev/gpio10");
  struct file faulted = { .f_inode = &node->inode };
  assert(node->ops->open(&faulted) == -EUCLEAN);
  assert(gpio_pin_unregister(&g_gpio0.dev, 10) == 0);
  assert_clean();

  reset_model();
  assert(gpio_pin_register(&g_gpio0.dev, 11) == 0);
  g_fail_mutex_unlock = 1;
  assert(gpio_pin_unregister(&g_gpio0.dev, 11) == -EUCLEAN);
  assert(find_node("/dev/gpio11") == NULL);
  assert_clean();

  reset_model();
  assert(gpio_pin_register(&g_gpio0.dev, 12) == 0);
  g_unregister_error = -EIO;
  assert(gpio_pin_unregister(&g_gpio0.dev, 12) == -EIO);
  node = find_node("/dev/gpio12");
  assert(node != NULL && node->inode.i_private != NULL);
  struct file rejected = { .f_inode = &node->inode };
  assert(node->ops->open(&rejected) == -ENODEV);
  assert(gpio_pin_register(&g_gpio0.dev, 13) == -EBUSY);
  assert(gpio_pin_register(&g_gpio1.dev, 12) == -EEXIST);
  assert(gpio_pin_unregister(&g_gpio0.dev, 12) == -EUCLEAN);
  assert(g_live_allocations == 1 && named_nodes() == 1);
}

#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
static void signal_delivery(void)
{
  reset_model();
  g_gpio0.dev.gp_pintype = GPIO_INTERRUPT_RISING_PIN;
  assert(gpio_pin_register(&g_gpio0.dev, 19) == -ENOTSUP);
  assert_clean();

  reset_model();
  g_gpio0.dev.gp_ops = &g_signal_ops;
  g_gpio0.dev.gp_pintype = GPIO_INTERRUPT_RISING_PIN;
  assert(gpio_pin_register(&g_gpio0.dev, 20) == 0);
  struct vfs_node *node = find_node("/dev/gpio20");
  struct file file = open_device(node);

  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 0) == -EINVAL);
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, MAX_SIGNO + 1u) == -EINVAL);
  assert(node->ops->ioctl(&file, GPIOC_UNREGISTER, 1) == -EINVAL);
  assert(node->ops->ioctl(&file, GPIOC_UNREGISTER, 0) == 0);
  assert(g_gpio0.attach_calls == 0 && g_gpio0.enable_calls == 0);

  g_signal_pid = 101;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 10) == 0);
  assert(g_gpio0.attach_calls == 1 && g_gpio0.enable_calls == 1 &&
         g_gpio0.attached != NULL && g_gpio0.enabled &&
         g_gpio0.dev.register_count == 1 &&
         g_gpio0.dev.gp_signals[0].gp_pid == 101 &&
         g_gpio0.dev.gp_signals[0].gp_event.sigev_notify == SIGEV_SIGNAL &&
         g_gpio0.dev.gp_signals[0].gp_event.sigev_signo == 10);
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 12) == 0 &&
         g_gpio0.dev.register_count == 1 && g_gpio0.attach_calls == 1 &&
         g_gpio0.dev.gp_signals[0].gp_event.sigev_signo == 12);
  assert(g_gpio0.attached(&g_gpio0.dev, 7) == 0 &&
         g_gpio0.dev.int_count == 1 && g_notify_calls == 1 &&
         g_notifications[0].pid == 101 &&
         g_notifications[0].signo == 12 &&
         g_notifications[0].code == SI_QUEUE &&
         g_notifications[0].value == 7);

  g_signal_pid = 202;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 14) == 0 &&
         g_gpio0.dev.register_count == 2 && g_gpio0.attach_calls == 1);
  assert(g_gpio0.attached(&g_gpio0.dev, 8) == 0 &&
         g_gpio0.dev.int_count == 2 && g_notify_calls == 3 &&
         g_notifications[1].pid == 101 && g_notifications[1].value == 8 &&
         g_notifications[2].pid == 202 &&
         g_notifications[2].signo == 14 && g_notifications[2].value == 8);

  g_signal_pid = 303;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 16) == 0);
  g_signal_pid = 404;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 18) == 0 &&
         g_gpio0.dev.register_count == CONFIG_DEV_GPIO_NSIGNALS);
  g_signal_pid = 505;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 20) == -ENOSPC);
  assert(node->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_INPUT_PIN) == -EBUSY);

  g_notify_result = -EPERM;
  assert(g_gpio0.attached(&g_gpio0.dev, 9) == 0 &&
         g_gpio0.dev.int_count == 3 &&
         g_notify_calls == 3u + CONFIG_DEV_GPIO_NSIGNALS &&
         g_notifications[3].value == 9);
  g_notify_result = 0;

  g_signal_pid = 202;
  assert(node->ops->ioctl(&file, GPIOC_UNREGISTER, 0) == 0 &&
         g_gpio0.dev.register_count == CONFIG_DEV_GPIO_NSIGNALS - 1u &&
         g_gpio0.enable_calls == 1 && g_gpio0.enabled);
  for (unsigned int i = 0; i < CONFIG_DEV_GPIO_NSIGNALS - 1u; i++)
    {
      g_signal_pid = i == 0 ? 101 : i == 1 ? 303 : 404;
      assert(node->ops->ioctl(&file, GPIOC_UNREGISTER, 0) == 0);
    }
  assert(g_gpio0.dev.register_count == 0 &&
         g_gpio0.attach_calls == 2 && g_gpio0.enable_calls == 2 &&
         g_gpio0.attached == NULL && !g_gpio0.enabled);
  assert(node->ops->ioctl(&file, GPIOC_UNREGISTER, 0) == 0 &&
         g_gpio0.attach_calls == 2);

  g_signal_pid = 101;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 10) == 0 &&
         g_gpio0.attach_calls == 3 && g_gpio0.enable_calls == 3);
  assert(node->ops->close(&file) == 0 &&
         g_gpio0.dev.register_count == 0 && !g_gpio0.enabled &&
         g_gpio0.attached == NULL && g_gpio0.attach_calls == 4 &&
         g_gpio0.enable_calls == 4);
  assert(gpio_pin_unregister(&g_gpio0.dev, 20) == 0);
  assert_clean();

  reset_model();
  g_gpio0.dev.gp_ops = &g_signal_ops;
  g_gpio0.dev.gp_pintype = GPIO_INTERRUPT_FALLING_PIN;
  assert(gpio_pin_register(&g_gpio0.dev, 21) == 0);
  node = find_node("/dev/gpio21");
  struct file first = open_device(node);
  struct file second = open_device(node);
  g_signal_pid = 101;
  assert(node->ops->ioctl(&first, GPIOC_REGISTER, 10) == 0);
  assert(node->ops->close(&first) == 0 && g_gpio0.dev.register_count == 1 &&
         g_gpio0.enabled);
  assert(node->ops->close(&second) == 0 && g_gpio0.dev.register_count == 0 &&
         !g_gpio0.enabled && g_gpio0.attached == NULL);
  assert(gpio_pin_unregister(&g_gpio0.dev, 21) == 0);
  assert_clean();

  reset_model();
  g_gpio0.dev.gp_ops = &g_signal_ops;
  assert(gpio_pin_register(&g_gpio0.dev, 22) == 0);
  node = find_node("/dev/gpio22");
  file = open_device(node);
  g_signal_pid = 101;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 10) == -EINVAL);
  assert(node->ops->ioctl(&file, GPIOC_SETPINTYPE,
                          GPIO_INTERRUPT_BOTH_PIN) == 0 &&
         g_gpio0.dev.gp_pintype == GPIO_INTERRUPT_BOTH_PIN);
  g_gpio0.attach_result = -EIO;
  g_gpio0.attach_fail_call = 1;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 10) == -EIO &&
         g_gpio0.dev.register_count == 0 && g_gpio0.attach_calls == 1 &&
         g_gpio0.enable_calls == 0);
  bool value = false;
  assert(node->ops->ioctl(&file, GPIOC_READ,
                          (unsigned long)&value) == 0);
  g_gpio0.attach_result = 0;
  g_gpio0.attach_fail_call = 0;
  g_gpio0.enable_result = -EIO;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 10) == -EIO &&
         g_gpio0.dev.register_count == 0 && g_gpio0.attach_calls == 3 &&
         g_gpio0.enable_calls == 1 && g_gpio0.attached == NULL);
  g_gpio0.enable_result = 0;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 10) == 0);
  g_gpio0.enable_result = -EIO;
  assert(node->ops->ioctl(&file, GPIOC_UNREGISTER, 0) == -EIO &&
         g_gpio0.dev.register_count == 0 && g_gpio0.attached == NULL &&
         node->ops->ioctl(&file, GPIOC_READ,
                          (unsigned long)&value) == -EUCLEAN);
  g_gpio0.enable_result = 0;
  close_device(node, &file);
  assert(gpio_pin_unregister(&g_gpio0.dev, 22) == 0);
  assert_clean();

  reset_model();
  g_gpio0.dev.gp_ops = &g_signal_ops;
  g_gpio0.dev.gp_pintype = GPIO_INTERRUPT_RISING_PIN;
  assert(gpio_pin_register(&g_gpio0.dev, 23) == 0);
  node = find_node("/dev/gpio23");
  file = open_device(node);
  g_signal_pid = 101;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 10) == 0);
  g_gpio0.enable_result = -EIO;
  g_gpio0.attach_fail_call = 2;
  assert(node->ops->ioctl(&file, GPIOC_UNREGISTER, 0) == -EIO &&
         g_gpio0.dev.register_count == 0 &&
         node->ops->ioctl(&file, GPIOC_READ,
                          (unsigned long)&value) == -EUCLEAN);
  g_gpio0.enable_result = 0;
  g_gpio0.attach_fail_call = 0;
  close_device(node, &file);
  assert(gpio_pin_unregister(&g_gpio0.dev, 23) == 0);
  assert_clean();

  reset_model();
  g_gpio0.dev.gp_ops = &g_signal_ops;
  g_gpio0.dev.gp_pintype = GPIO_INTERRUPT_RISING_PIN;
  assert(gpio_pin_register(&g_gpio0.dev, 24) == 0);
  node = find_node("/dev/gpio24");
  file = open_device(node);
  g_signal_pid = 101;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 10) == 0);
  g_gpio0.attach_null_result = -EIO;
  assert(node->ops->ioctl(&file, GPIOC_UNREGISTER, 0) == -EIO &&
         g_gpio0.dev.register_count == 0 &&
         node->ops->ioctl(&file, GPIOC_READ,
                          (unsigned long)&value) == -EUCLEAN);
  g_gpio0.attach_null_result = 0;
  close_device(node, &file);
  assert(gpio_pin_unregister(&g_gpio0.dev, 24) == 0);
  assert_clean();

  reset_model();
  g_gpio0.dev.gp_ops = &g_signal_ops;
  g_gpio0.dev.gp_pintype = GPIO_INTERRUPT_RISING_PIN;
  assert(gpio_pin_register(&g_gpio0.dev, 25) == 0);
  node = find_node("/dev/gpio25");
  file = open_device(node);
  g_signal_pid = 101;
  g_gpio0.enable_result = -EIO;
  g_gpio0.attach_null_result = -EIO;
  assert(node->ops->ioctl(&file, GPIOC_REGISTER, 10) == -EUCLEAN &&
         g_gpio0.dev.register_count == 0 && g_gpio0.attach_calls == 2);
  assert(node->ops->ioctl(&file, GPIOC_READ,
                          (unsigned long)&value) == -EUCLEAN);
  g_gpio0.enable_result = 0;
  g_gpio0.attach_null_result = 0;
  close_device(node, &file);
  assert(gpio_pin_unregister(&g_gpio0.dev, 25) == 0);
  assert_clean();
}
#endif

int main(void)
{
  registration_and_paths();
  open_close_and_unregistration();
  ioctl_lifecycle_and_errors();
#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
  signal_delivery();
#endif
  unregister_failures_and_quarantine();
  assert(g_total_allocations == g_total_frees + 1);
  puts("gpio_dev: all checks passed");
  return 0;
}

