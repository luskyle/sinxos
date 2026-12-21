/****************************************************************************
 * drivers/gpio/gpio_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/fs/ioctl.h"
#include "sinxos/libs/ioexpander/gpio.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/spinlock.h"
#include "sinxos/stdbool.h"
#include "sinxos/string.h"

#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
#  include "sinxos/libs/signal.h"
#  include "sinxos/unistd.h"
#endif

#define GPIO_DRIVER_PATH_SIZE 32u
#define GPIO_DRIVER_COUNT_MAX ((unsigned int)-1)

struct gpio_driver_s
{
  struct gpio_driver_s *next;
  struct gpio_dev_s *dev;
  mutex_t lock;
  unsigned int refs;
  unsigned int opens;
  bool publishing;
  bool registered;
  bool unregistering;
  bool retiring;
  bool fault;
  bool quarantined;
  char path[GPIO_DRIVER_PATH_SIZE];
};

static struct gpio_driver_s *g_gpio_drivers;
static spinlock_t g_gpio_lock = SP_UNLOCKED;

static bool interrupt_type(enum gpio_pintype_e type);
static bool interrupt_ops_ready(const struct gpio_dev_s *dev);

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static struct gpio_driver_s *find_dev_locked(struct gpio_dev_s *dev)
{
  for (struct gpio_driver_s *driver = g_gpio_drivers; driver != NULL;
       driver = driver->next)
    {
      if (driver->dev == dev)
        {
          return driver;
        }
    }
  return NULL;
}

static struct gpio_driver_s *find_path_locked(const char *path)
{
  for (struct gpio_driver_s *driver = g_gpio_drivers; driver != NULL;
       driver = driver->next)
    {
      if (strcmp(driver->path, path) == 0)
        {
          return driver;
        }
    }
  return NULL;
}

static struct gpio_driver_s *find_pointer_locked(void *private_data)
{
  for (struct gpio_driver_s *driver = g_gpio_drivers; driver != NULL;
       driver = driver->next)
    {
      if (driver == private_data)
        {
          return driver;
        }
    }
  return NULL;
}

static void remove_locked(struct gpio_driver_s *driver)
{
  struct gpio_driver_s **link = &g_gpio_drivers;
  while (*link != NULL && *link != driver)
    {
      link = &(*link)->next;
    }
  if (*link == driver)
    {
      *link = driver->next;
    }
  driver->next = NULL;
}

static bool release_locked(struct gpio_driver_s *driver)
{
  if (driver->refs != 0)
    {
      driver->refs--;
    }
  return driver->refs == 0 && !driver->registered &&
         !driver->publishing && !driver->quarantined;
}

static int destroy_driver(struct gpio_driver_s *driver)
{
  int ret = nxmutex_destroy(&driver->lock);
  if (ret == 0)
    {
      kmm_free(driver);
    }
  return ret;
}

static void release_driver(struct gpio_driver_s *driver)
{
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  bool destroy = release_locked(driver);
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  if (destroy)
    {
      (void)destroy_driver(driver);
    }
}

static void mark_fault(struct gpio_driver_s *driver)
{
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  driver->fault = true;
  spin_unlock_irqrestore(&g_gpio_lock, flags);
}

static int operation_state(struct gpio_driver_s *driver)
{
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  int ret;
  if (!driver->registered || driver->publishing ||
      driver->unregistering || driver->retiring || driver->quarantined)
    {
      ret = -ENODEV;
    }
  else if (driver->fault)
    {
      ret = -EUCLEAN;
    }
  else
    {
      ret = 0;
    }
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  return ret;
}

static int unlock_device(struct gpio_driver_s *driver, int error)
{
  int unlock = nxmutex_unlock(&driver->lock);
  if (unlock == 0)
    {
      return error;
    }
  mark_fault(driver);
  return -EUCLEAN;
}

#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
static int gpio_signal_handler(struct gpio_dev_s *dev, uint8_t pin)
{
  if (dev == NULL || dev->gp_ops == NULL)
    {
      return -EINVAL;
    }
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  dev->int_count++;
  for (unsigned int i = 0; i < CONFIG_DEV_GPIO_NSIGNALS; i++)
    {
      struct gpio_signal_s *signal = &dev->gp_signals[i];
      if (signal->gp_pid == 0)
        {
          continue;
        }
      struct sigevent event = signal->gp_event;
      event.sigev_value.sival_int = pin;
      (void)nxsig_notification(signal->gp_pid, &event, SI_QUEUE, NULL);
    }
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  return 0;
}

static int gpio_signal_disable(struct gpio_driver_s *driver)
{
  int disable = normal(driver->dev->gp_ops->go_enable(driver->dev, false));
  int detach = normal(driver->dev->gp_ops->go_attach(driver->dev, NULL));
  if (disable < 0 || detach < 0)
    {
      mark_fault(driver);
      return disable < 0 ? disable : detach;
    }
  return 0;
}

static int gpio_signal_register(struct gpio_driver_s *driver,
                                unsigned long argument)
{
  if (argument == 0 || argument > MAX_SIGNO)
    {
      return -EINVAL;
    }
  struct gpio_dev_s *dev = driver->dev;
  if (!interrupt_type((enum gpio_pintype_e)dev->gp_pintype))
    {
      return -EINVAL;
    }
  if (!interrupt_ops_ready(dev))
    {
      return -ENOTSUP;
    }
  pid_t pid = getpid();
  if (pid <= 0)
    {
      return -ESRCH;
    }

  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  int free_index = -1;
  for (unsigned int i = 0; i < CONFIG_DEV_GPIO_NSIGNALS; i++)
    {
      struct gpio_signal_s *signal = &dev->gp_signals[i];
      if (signal->gp_pid == pid)
        {
          signal->gp_event.sigev_signo = (uint8_t)argument;
          spin_unlock_irqrestore(&g_gpio_lock, flags);
          return 0;
        }
      if (free_index < 0 && signal->gp_pid == 0)
        {
          free_index = (int)i;
        }
    }
  if (free_index < 0)
    {
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      return -ENOSPC;
    }

  bool first = dev->register_count == 0;
  struct gpio_signal_s *signal = &dev->gp_signals[free_index];
  memset(signal, 0, sizeof(*signal));
  signal->gp_event.sigev_notify = SIGEV_SIGNAL;
  signal->gp_event.sigev_signo = (uint8_t)argument;
  signal->gp_pid = pid;
  sigwork_init(&signal->gp_work);
  dev->register_count++;
  spin_unlock_irqrestore(&g_gpio_lock, flags);

  if (!first)
    {
      return 0;
    }

  int ret = normal(dev->gp_ops->go_attach(dev, gpio_signal_handler));
  if (ret < 0)
    {
      flags = spin_lock_irqsave(&g_gpio_lock);
      memset(signal, 0, sizeof(*signal));
      dev->register_count--;
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      return ret;
    }

  ret = normal(dev->gp_ops->go_enable(dev, true));
  if (ret == 0)
    {
      return 0;
    }

  flags = spin_lock_irqsave(&g_gpio_lock);
  memset(signal, 0, sizeof(*signal));
  dev->register_count--;
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  int cleanup = normal(dev->gp_ops->go_attach(dev, NULL));
  if (cleanup < 0)
    {
      mark_fault(driver);
      return -EUCLEAN;
    }
  return ret;
}

static int gpio_signal_unregister(struct gpio_driver_s *driver, pid_t pid)
{
  struct gpio_dev_s *dev = driver->dev;
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  bool found = false;
  for (unsigned int i = 0; i < CONFIG_DEV_GPIO_NSIGNALS; i++)
    {
      if (dev->gp_signals[i].gp_pid == pid)
        {
          memset(&dev->gp_signals[i], 0, sizeof(dev->gp_signals[i]));
          dev->register_count--;
          found = true;
          break;
        }
    }
  bool last = found && dev->register_count == 0;
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  if (!last)
    {
      return 0;
    }
  return gpio_signal_disable(driver);
}

static int gpio_signal_clear_all(struct gpio_driver_s *driver)
{
  struct gpio_dev_s *dev = driver->dev;
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  bool active = dev->register_count != 0;
  memset(dev->gp_signals, 0, sizeof(dev->gp_signals));
  dev->register_count = 0;
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  return active ? gpio_signal_disable(driver) : 0;
}
#endif

static int build_path(int minor, char path[GPIO_DRIVER_PATH_SIZE])
{
  char digits[3];
  unsigned int count = 0;

  if (minor < 0 || minor > 99)
    {
      return -EINVAL;
    }
  memcpy(path, "/dev/gpio", 9);
  unsigned int value = (unsigned int)minor;
  do
    {
      digits[count++] = (char)('0' + value % 10u);
      value /= 10u;
    }
  while (value != 0);
  for (unsigned int i = 0; i < count; i++)
    {
      path[9u + i] = digits[count - 1u - i];
    }
  path[9u + count] = '\0';
  return 0;
}

static int build_name_path(const char *pinname,
                           char path[GPIO_DRIVER_PATH_SIZE])
{
  if (pinname == NULL || pinname[0] == '\0' ||
      strcmp(pinname, ".") == 0 || strcmp(pinname, "..") == 0)
    {
      return -EINVAL;
    }
  size_t length = strlen(pinname);
  if (length > GPIO_DRIVER_PATH_SIZE - 6u)
    {
      return -ENAMETOOLONG;
    }
  for (size_t i = 0; i < length; i++)
    {
      char c = pinname[i];
      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-'))
        {
          return -EINVAL;
        }
    }
  memcpy(path, "/dev/", 5);
  memcpy(path + 5, pinname, length + 1u);
  return 0;
}

static bool interrupt_type(enum gpio_pintype_e type)
{
  return type >= GPIO_INTERRUPT_PIN && type < GPIO_NPINTYPES;
}

static bool valid_pin_type(enum gpio_pintype_e type)
{
  return (type >= GPIO_INPUT_PIN && type <= GPIO_INPUT_PIN_PULLDOWN) ||
         type == GPIO_OUTPUT_PIN || type == GPIO_OUTPUT_PIN_OPENDRAIN ||
         interrupt_type(type);
}

static bool output_type(enum gpio_pintype_e type)
{
  return type == GPIO_OUTPUT_PIN || type == GPIO_OUTPUT_PIN_OPENDRAIN;
}

static bool interrupt_ops_ready(const struct gpio_dev_s *dev)
{
  return dev != NULL && dev->gp_ops != NULL &&
         dev->gp_ops->go_attach != NULL && dev->gp_ops->go_enable != NULL;
}

static bool signal_delivery_enabled(void)
{
#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
  return true;
#else
  return false;
#endif
}

static struct gpio_driver_s *acquire_from_inode(struct inode *inode,
                                                 int *error)
{
  *error = -ENODEV;
  if (inode == NULL)
    {
      return NULL;
    }
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  struct gpio_driver_s *driver = find_pointer_locked(inode->i_private);
  if (driver != NULL && driver->registered && !driver->publishing &&
      !driver->unregistering && !driver->retiring && !driver->quarantined)
    {
      if (driver->fault)
        {
          *error = -EUCLEAN;
          driver = NULL;
        }
      else if (driver->refs == GPIO_DRIVER_COUNT_MAX)
        {
          *error = -EMFILE;
          driver = NULL;
        }
      else
        {
          driver->refs++;
          *error = 0;
        }
    }
  else
    {
      driver = NULL;
    }
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  return driver;
}

static struct gpio_driver_s *acquire_from_file(struct file *file, int *error)
{
  *error = -ENODEV;
  if (file == NULL)
    {
      return NULL;
    }
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  struct gpio_driver_s *driver = file->f_priv;
  if (driver == NULL)
    {
      driver = NULL;
    }
  else if (driver->refs == GPIO_DRIVER_COUNT_MAX)
    {
      *error = -EMFILE;
      driver = NULL;
    }
  else
    {
      driver->refs++;
      *error = 0;
    }
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  return driver;
}

static int gpio_open(struct file *file)
{
  int ret;
  bool committed = false;
  struct gpio_driver_s *driver = acquire_from_inode(
    file == NULL ? NULL : file->f_inode, &ret);
  if (driver == NULL)
    {
      return ret;
    }
  ret = nxmutex_lock(&driver->lock);
  if (ret != 0)
    {
      release_driver(driver);
      return ret < 0 ? ret : -EIO;
    }
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  if (!driver->registered || driver->publishing ||
      driver->unregistering || driver->retiring || driver->quarantined)
    {
      ret = -ENODEV;
    }
  else if (driver->fault)
    {
      ret = -EUCLEAN;
    }
  else if (driver->opens == GPIO_DRIVER_COUNT_MAX)
    {
      ret = -EMFILE;
    }
  else
    {
      driver->opens++;
      file->f_priv = driver;
      committed = true;
      ret = 0;
    }
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  if (nxmutex_unlock(&driver->lock) != 0)
    {
      flags = spin_lock_irqsave(&g_gpio_lock);
      driver->fault = true;
      if (committed)
        {
          file->f_priv = NULL;
          if (driver->opens != 0)
            {
              driver->opens--;
            }
        }
      bool destroy = release_locked(driver);
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      if (destroy)
        {
          (void)destroy_driver(driver);
        }
      return -EUCLEAN;
    }
  if (!committed)
    {
      release_driver(driver);
    }
  return ret;
}

static int gpio_close(struct file *file)
{
  if (file == NULL)
    {
      return -ENODEV;
    }
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  struct gpio_driver_s *driver = file->f_priv;
  if (driver == NULL)
    {
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      return -ENODEV;
    }
  bool skip = driver->fault || driver->quarantined;
  int close_error = 0;
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  if (!skip)
    {
      int ret = nxmutex_lock(&driver->lock);
      if (ret != 0)
        {
          mark_fault(driver);
        }
      else
        {
#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
          if (driver->opens == 1 && driver->dev != NULL &&
              driver->dev->register_count != 0)
            {
              close_error = gpio_signal_clear_all(driver);
            }
#endif
        }
      flags = spin_lock_irqsave(&g_gpio_lock);
      if (driver->opens != 0)
        {
          driver->opens--;
        }
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      if (ret == 0 && nxmutex_unlock(&driver->lock) != 0)
        {
          mark_fault(driver);
        }
    }
  else
    {
      flags = spin_lock_irqsave(&g_gpio_lock);
      if (driver->opens != 0)
        {
          driver->opens--;
        }
      spin_unlock_irqrestore(&g_gpio_lock, flags);
    }
  flags = spin_lock_irqsave(&g_gpio_lock);
  file->f_priv = NULL;
  bool destroy = release_locked(driver);
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  if (destroy)
    {
      (void)destroy_driver(driver);
    }
  return close_error;
}

static int gpio_ioctl(struct file *file, int command, unsigned long argument)
{
  int ret;
  struct gpio_driver_s *driver = acquire_from_file(file, &ret);
  if (driver == NULL)
    {
      return ret;
    }
  ret = operation_state(driver);
  if (ret != 0)
    {
      goto out;
    }
  ret = nxmutex_lock(&driver->lock);
  if (ret != 0)
    {
      ret = ret < 0 ? ret : -EIO;
      goto out;
    }
  ret = operation_state(driver);
  struct gpio_dev_s *dev = driver->dev;
  if (ret == 0 && (dev == NULL || dev->gp_ops == NULL ||
                   dev->gp_ops->go_read == NULL ||
                   dev->gp_ops->go_setpintype == NULL))
    {
      ret = -ENODEV;
    }
  if (ret == 0 && command == GPIOC_READ)
    {
      bool *value = (bool *)(uintptr_t)argument;
      if (value == NULL)
        {
          ret = -EINVAL;
        }
      else
        {
          ret = normal(dev->gp_ops->go_read(dev, value));
        }
    }
  else if (ret == 0 && command == GPIOC_WRITE)
    {
      if (argument > 1u)
        {
          ret = -EINVAL;
        }
      else if (!output_type((enum gpio_pintype_e)dev->gp_pintype))
        {
          ret = -EPERM;
        }
      else if (dev->gp_ops->go_write == NULL)
        {
          ret = -ENOTSUP;
        }
      else
        {
          ret = normal(dev->gp_ops->go_write(dev, argument != 0));
        }
    }
  else if (ret == 0 && command == GPIOC_PINTYPE)
    {
      enum gpio_pintype_e *type =
        (enum gpio_pintype_e *)(uintptr_t)argument;
      if (type == NULL)
        {
          ret = -EINVAL;
        }
      else
        {
          *type = (enum gpio_pintype_e)dev->gp_pintype;
        }
    }
  else if (ret == 0 && command == GPIOC_SETPINTYPE)
    {
      enum gpio_pintype_e type = (enum gpio_pintype_e)argument;
      if (!valid_pin_type(type))
        {
          ret = -ENOTSUP;
        }
      else if (dev->register_count != 0)
        {
          ret = -EBUSY;
        }
      else if (interrupt_type(type) &&
               (!signal_delivery_enabled() || !interrupt_ops_ready(dev)))
        {
          ret = -ENOTSUP;
        }
      else if (output_type(type) && dev->gp_ops->go_write == NULL)
        {
          ret = -ENOTSUP;
        }
      else
        {
          ret = normal(dev->gp_ops->go_setpintype(dev, type));
          if (ret == 0)
            {
              dev->gp_pintype = (uint8_t)type;
            }
        }
    }
  else if (ret == 0 && command == GPIOC_REGISTER)
    {
#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
      ret = gpio_signal_register(driver, argument);
#else
      ret = -ENOTSUP;
#endif
    }
  else if (ret == 0 && command == GPIOC_UNREGISTER)
    {
#if defined(CONFIG_DEV_GPIO_NSIGNALS) && CONFIG_DEV_GPIO_NSIGNALS > 0
      pid_t pid = getpid();
      if (argument != 0)
        {
          ret = -EINVAL;
        }
      else if (pid <= 0)
        {
          ret = -ESRCH;
        }
      else
        {
          ret = gpio_signal_unregister(driver, pid);
        }
#else
      ret = -ENOTSUP;
#endif
    }
  else if (ret == 0)
    {
      ret = -ENOTTY;
    }
  ret = unlock_device(driver, ret);
out:
  release_driver(driver);
  return ret;
}

#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
static int gpio_unlink(struct inode *inode)
{
  if (inode == NULL)
    {
      return -EINVAL;
    }
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  struct gpio_driver_s *driver = find_pointer_locked(inode->i_private);
  inode->i_private = NULL;
  int ret;
  if (driver == NULL)
    {
      ret = -ENOENT;
    }
  else if (driver->unregistering)
    {
      ret = 0;
    }
  else
    {
      driver->registered = false;
      driver->retiring = true;
      driver->fault = true;
      driver->quarantined = true;
      ret = 0;
    }
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  return ret;
}
#endif

static const struct file_operations g_gpio_fops =
{
  .open = gpio_open,
  .close = gpio_close,
  .ioctl = gpio_ioctl,
#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
  .unlink = gpio_unlink,
#endif
};

static int register_path(struct gpio_dev_s *dev, const char *path)
{
  if (dev == NULL || dev->gp_ops == NULL || dev->gp_ops->go_read == NULL ||
      dev->gp_ops->go_setpintype == NULL ||
      !valid_pin_type((enum gpio_pintype_e)dev->gp_pintype))
    {
      return -EINVAL;
    }
  if (interrupt_type((enum gpio_pintype_e)dev->gp_pintype) &&
      (!signal_delivery_enabled() || !interrupt_ops_ready(dev)))
    {
      return -ENOTSUP;
    }
  if (output_type((enum gpio_pintype_e)dev->gp_pintype) &&
      dev->gp_ops->go_write == NULL)
    {
      return -EINVAL;
    }
  struct gpio_driver_s *driver = kmm_zalloc(sizeof(*driver));
  if (driver == NULL)
    {
      return -ENOMEM;
    }
  int ret = nxmutex_init(&driver->lock);
  if (ret != 0)
    {
      kmm_free(driver);
      return ret < 0 ? ret : -EIO;
    }
  driver->dev = dev;
  memcpy(driver->path, path, strlen(path) + 1u);
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  if (find_dev_locked(dev) != NULL)
    {
      ret = -EBUSY;
    }
  else if (find_path_locked(path) != NULL)
    {
      ret = -EEXIST;
    }
  else
    {
      driver->publishing = true;
      driver->refs = 1;
      driver->next = g_gpio_drivers;
      g_gpio_drivers = driver;
      ret = 0;
    }
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  if (ret != 0)
    {
      (void)nxmutex_destroy(&driver->lock);
      kmm_free(driver);
      return ret;
    }
  ret = register_driver(driver->path, &g_gpio_fops, 0666, driver);
  if (ret != 0)
    {
      flags = spin_lock_irqsave(&g_gpio_lock);
      remove_locked(driver);
      driver->publishing = false;
      driver->refs = 0;
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      (void)destroy_driver(driver);
      return ret < 0 ? ret : -EIO;
    }
  flags = spin_lock_irqsave(&g_gpio_lock);
  driver->publishing = false;
  driver->registered = true;
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  return 0;
}

static int unregister_dev(struct gpio_dev_s *dev, const char *path)
{
  if (dev == NULL || path == NULL)
    {
      return -EINVAL;
    }
  irqstate_t flags = spin_lock_irqsave(&g_gpio_lock);
  struct gpio_driver_s *driver = find_dev_locked(dev);
  if (driver == NULL || strcmp(driver->path, path) != 0)
    {
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      return -ENOENT;
    }
  if (driver->quarantined)
    {
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      return -EUCLEAN;
    }
  if (driver->publishing || driver->unregistering || driver->opens != 0 ||
      (driver->dev != NULL && driver->dev->register_count != 0))
    {
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      return -EBUSY;
    }
  driver->unregistering = true;
  driver->retiring = true;
  bool drain = !driver->fault;
  spin_unlock_irqrestore(&g_gpio_lock, flags);

  int sync_error = 0;
  if (drain)
    {
      int ret = nxmutex_lock(&driver->lock);
      if (ret != 0)
        {
          flags = spin_lock_irqsave(&g_gpio_lock);
          driver->fault = true;
          driver->unregistering = false;
          driver->retiring = false;
          spin_unlock_irqrestore(&g_gpio_lock, flags);
          return ret < 0 ? ret : -EIO;
        }
      if (nxmutex_unlock(&driver->lock) != 0)
        {
          mark_fault(driver);
          sync_error = -EUCLEAN;
        }
    }

  int ret = unregister_driver(driver->path);
  bool destroy = false;
  flags = spin_lock_irqsave(&g_gpio_lock);
  if (ret == 0)
    {
      remove_locked(driver);
      driver->registered = false;
      driver->unregistering = false;
      destroy = release_locked(driver);
      ret = sync_error;
    }
  else
    {
      driver->registered = false;
      driver->unregistering = false;
      driver->retiring = true;
      driver->fault = true;
      driver->quarantined = true;
      ret = ret < 0 ? ret : -EIO;
    }
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  if (destroy)
    {
      int cleanup = destroy_driver(driver);
      if (ret == 0 && cleanup != 0)
        {
          ret = -EUCLEAN;
        }
    }
  return ret;
}

int gpio_pin_register(struct gpio_dev_s *dev, int minor)
{
  char path[GPIO_DRIVER_PATH_SIZE];
  int ret = build_path(minor, path);
  return ret < 0 ? ret : register_path(dev, path);
}

int gpio_pin_register_byname(struct gpio_dev_s *dev, const char *pinname)
{
  char path[GPIO_DRIVER_PATH_SIZE];
  int ret = build_name_path(pinname, path);
  return ret < 0 ? ret : register_path(dev, path);
}

int gpio_pin_unregister(struct gpio_dev_s *dev, int minor)
{
  char path[GPIO_DRIVER_PATH_SIZE];
  int ret = build_path(minor, path);
  return ret < 0 ? ret : unregister_dev(dev, path);
}

int gpio_pin_unregister_byname(struct gpio_dev_s *dev, const char *pinname)
{
  char path[GPIO_DRIVER_PATH_SIZE];
  int ret = build_name_path(pinname, path);
  return ret < 0 ? ret : unregister_dev(dev, path);
}
