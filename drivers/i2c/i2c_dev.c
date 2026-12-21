/****************************************************************************
 * drivers/i2c/i2c_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/fs/ioctl.h"
#include "sinxos/libs/i2c/i2c_master.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/spinlock.h"
#include "sinxos/stdbool.h"
#include "sinxos/string.h"

#define I2C_DRIVER_MAX_MESSAGES 16u
#define I2C_DRIVER_MAX_MESSAGE_LENGTH 65535u
#define I2C_DRIVER_PATH_SIZE 16u
#define I2C_DRIVER_ALLOWED_FLAGS \
  (I2C_M_READ | I2C_M_TEN | I2C_M_NOSTOP | I2C_M_NOSTART)
#define I2C_DRIVER_COUNT_MAX ((unsigned int)-1)

struct i2c_driver_s
{
  struct i2c_driver_s *next;
  struct i2c_master_s *master;
  mutex_t lock;
  unsigned int refs;
  unsigned int opens;
  bool publishing;
  bool registered;
  bool unregistering;
  bool retiring;
  bool fault;
  bool quarantined;
  char path[I2C_DRIVER_PATH_SIZE];
};

static struct i2c_driver_s *g_i2c_drivers;
static spinlock_t g_i2c_lock = SP_UNLOCKED;

static struct i2c_driver_s *find_master_locked(
  struct i2c_master_s *master)
{
  for (struct i2c_driver_s *driver = g_i2c_drivers; driver != NULL;
       driver = driver->next)
    {
      if (driver->master == master)
        {
          return driver;
        }
    }
  return NULL;
}

static struct i2c_driver_s *find_path_locked(const char *path)
{
  for (struct i2c_driver_s *driver = g_i2c_drivers; driver != NULL;
       driver = driver->next)
    {
      if (strcmp(driver->path, path) == 0)
        {
          return driver;
        }
    }
  return NULL;
}

static struct i2c_driver_s *find_pointer_locked(void *private_data)
{
  for (struct i2c_driver_s *driver = g_i2c_drivers; driver != NULL;
       driver = driver->next)
    {
      if (driver == private_data)
        {
          return driver;
        }
    }
  return NULL;
}

static void remove_locked(struct i2c_driver_s *driver)
{
  struct i2c_driver_s **link = &g_i2c_drivers;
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

static bool release_locked(struct i2c_driver_s *driver)
{
  if (driver->refs != 0)
    {
      driver->refs--;
    }
  return driver->refs == 0 && !driver->registered &&
         !driver->publishing && !driver->quarantined;
}

static int destroy_driver(struct i2c_driver_s *driver)
{
  int ret = nxmutex_destroy(&driver->lock);
  if (ret == 0)
    {
      kmm_free(driver);
    }
  return ret;
}

static void release_driver(struct i2c_driver_s *driver)
{
  irqstate_t flags = spin_lock_irqsave(&g_i2c_lock);
  bool destroy = release_locked(driver);
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  if (destroy)
    {
      (void)destroy_driver(driver);
    }
}

static void mark_fault(struct i2c_driver_s *driver)
{
  irqstate_t flags = spin_lock_irqsave(&g_i2c_lock);
  driver->fault = true;
  spin_unlock_irqrestore(&g_i2c_lock, flags);
}

static int operation_state(struct i2c_driver_s *driver)
{
  irqstate_t flags = spin_lock_irqsave(&g_i2c_lock);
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
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  return ret;
}

static int unlock_device(struct i2c_driver_s *driver, int error)
{
  int unlock = nxmutex_unlock(&driver->lock);
  if (unlock == 0)
    {
      return error;
    }
  mark_fault(driver);
  return -EUCLEAN;
}

static int build_path(int bus, char path[I2C_DRIVER_PATH_SIZE])
{
  char digits[3];
  unsigned int count = 0;
  unsigned int value;

  if (bus < 0 || bus > 99)
    {
      return -EINVAL;
    }
  memcpy(path, "/dev/i2c", 8);
  value = (unsigned int)bus;
  do
    {
      digits[count++] = (char)('0' + value % 10u);
      value /= 10u;
    }
  while (value != 0);
  for (unsigned int i = 0; i < count; i++)
    {
      path[8u + i] = digits[count - 1u - i];
    }
  path[8u + count] = '\0';
  return 0;
}

static int validate_transfer(struct i2c_transfer_s *transfer)
{
  if (transfer == NULL)
    {
      return -EINVAL;
    }
  if (transfer->msgc == 0 || transfer->msgc > I2C_DRIVER_MAX_MESSAGES)
    {
      return transfer->msgc > I2C_DRIVER_MAX_MESSAGES ? -E2BIG : -EINVAL;
    }
  if (transfer->msgv == NULL)
    {
      return -EINVAL;
    }
  for (size_t i = 0; i < transfer->msgc; i++)
    {
      struct i2c_msg_s *message = &transfer->msgv[i];
      if (message->length < 0 ||
          (size_t)message->length > I2C_DRIVER_MAX_MESSAGE_LENGTH ||
          (message->length != 0 && message->buffer == NULL) ||
          (message->flags & (uint16_t)~I2C_DRIVER_ALLOWED_FLAGS) != 0)
        {
          return -EINVAL;
        }
    }
  return 0;
}

static struct i2c_driver_s *acquire_from_inode(struct inode *inode, int *error)
{
  irqstate_t flags;
  struct i2c_driver_s *driver;

  *error = -ENODEV;
  if (inode == NULL)
    {
      return NULL;
    }
  flags = spin_lock_irqsave(&g_i2c_lock);
  driver = find_pointer_locked(inode->i_private);
  if (driver != NULL && driver->registered && !driver->publishing &&
      !driver->unregistering && !driver->retiring && !driver->quarantined)
    {
      if (driver->fault)
        {
          *error = -EUCLEAN;
          driver = NULL;
        }
      else if (driver->refs == I2C_DRIVER_COUNT_MAX)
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
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  return driver;
}

static struct i2c_driver_s *acquire_from_file(struct file *file, int *error)
{
  irqstate_t flags;
  struct i2c_driver_s *driver;

  *error = -ENODEV;
  if (file == NULL)
    {
      return NULL;
    }
  flags = spin_lock_irqsave(&g_i2c_lock);
  driver = file->f_priv;
  if (driver == NULL)
    {
      driver = NULL;
    }
  else if (driver->refs == I2C_DRIVER_COUNT_MAX)
    {
      *error = -EMFILE;
      driver = NULL;
    }
  else
    {
      driver->refs++;
      *error = 0;
    }
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  return driver;
}

static int i2c_open(struct file *file)
{
  int ret;
  bool committed = false;
  bool destroy;
  struct i2c_driver_s *driver = acquire_from_inode(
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
  irqstate_t flags = spin_lock_irqsave(&g_i2c_lock);
  if (!driver->registered || driver->publishing ||
      driver->unregistering || driver->retiring || driver->quarantined)
    {
      ret = -ENODEV;
    }
  else if (driver->fault)
    {
      ret = -EUCLEAN;
    }
  else if (driver->opens == I2C_DRIVER_COUNT_MAX)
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
  spin_unlock_irqrestore(&g_i2c_lock, flags);

  if (nxmutex_unlock(&driver->lock) != 0)
    {
      flags = spin_lock_irqsave(&g_i2c_lock);
      driver->fault = true;
      if (committed)
        {
          file->f_priv = NULL;
          if (driver->opens != 0)
            {
              driver->opens--;
            }
        }
      destroy = release_locked(driver);
      spin_unlock_irqrestore(&g_i2c_lock, flags);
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

static int i2c_close(struct file *file)
{
  bool skip;
  bool destroy;
  irqstate_t flags;
  struct i2c_driver_s *driver;

  if (file == NULL)
    {
      return -ENODEV;
    }
  flags = spin_lock_irqsave(&g_i2c_lock);
  driver = (struct i2c_driver_s *)file->f_priv;
  if (driver == NULL)
    {
      spin_unlock_irqrestore(&g_i2c_lock, flags);
      return -ENODEV;
    }
  skip = driver->fault || driver->quarantined;
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  if (!skip)
    {
      int ret = nxmutex_lock(&driver->lock);
      if (ret != 0)
        {
          mark_fault(driver);
        }
      flags = spin_lock_irqsave(&g_i2c_lock);
      if (driver->opens != 0)
        {
          driver->opens--;
        }
      spin_unlock_irqrestore(&g_i2c_lock, flags);
      if (ret == 0 && nxmutex_unlock(&driver->lock) != 0)
        {
          mark_fault(driver);
        }
    }
  else
    {
      flags = spin_lock_irqsave(&g_i2c_lock);
      if (driver->opens != 0)
        {
          driver->opens--;
        }
      spin_unlock_irqrestore(&g_i2c_lock, flags);
    }
  flags = spin_lock_irqsave(&g_i2c_lock);
  file->f_priv = NULL;
  destroy = release_locked(driver);
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  if (destroy)
    {
      (void)destroy_driver(driver);
    }
  return 0;
}

static int i2c_ioctl(struct file *file, int command, unsigned long argument)
{
  int ret;
  bool locked = false;
  struct i2c_driver_s *driver = acquire_from_file(file, &ret);
  if (driver == NULL)
    {
      return ret;
    }
  if (command == I2CIOC_TRANSFER)
    {
      struct i2c_transfer_s *transfer =
        (struct i2c_transfer_s *)(uintptr_t)argument;
      ret = validate_transfer(transfer);
      if (ret != 0)
        {
          goto out;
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
      locked = true;
      ret = operation_state(driver);
      if (ret != 0 || driver->master == NULL || driver->master->ops == NULL ||
          driver->master->ops->transfer == NULL)
        {
          if (ret == 0)
            {
              ret = -ENODEV;
            }
        }
      else
        {
          ret = I2C_TRANSFER(driver->master, transfer->msgv,
                             (int)transfer->msgc);
          if (ret > 0)
            {
              ret = 0;
            }
        }
      locked = false;
      ret = unlock_device(driver, ret);
      goto out;
    }
#ifdef CONFIG_I2C_RESET
  if (command == I2CIOC_RESET)
    {
      if (argument != 0)
        {
          ret = -EINVAL;
          goto out;
        }
      ret = operation_state(driver);
      if (ret != 0)
        {
          goto out;
        }
      if (driver->master == NULL || driver->master->ops == NULL ||
          driver->master->ops->reset == NULL)
        {
          ret = -ENOTSUP;
          goto out;
        }
      ret = nxmutex_lock(&driver->lock);
      if (ret != 0)
        {
          ret = ret < 0 ? ret : -EIO;
          goto out;
        }
      locked = true;
      ret = operation_state(driver);
      if (ret == 0 && (driver->master == NULL ||
                       driver->master->ops == NULL ||
                       driver->master->ops->reset == NULL))
        {
          ret = -ENOTSUP;
        }
      else if (ret == 0)
        {
          ret = I2C_RESET(driver->master);
          if (ret > 0)
            {
              ret = -EIO;
            }
        }
      locked = false;
      ret = unlock_device(driver, ret);
      goto out;
    }
#endif
  ret = -ENOTTY;

out:
  if (locked)
    {
      ret = unlock_device(driver, ret);
    }
  release_driver(driver);
  return ret;
}

#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
static int i2c_unlink(struct inode *inode)
{
  struct i2c_driver_s *driver;
  irqstate_t flags;
  int ret;

  if (inode == NULL)
    {
      return -EINVAL;
    }
  flags = spin_lock_irqsave(&g_i2c_lock);
  driver = find_pointer_locked(inode->i_private);
  inode->i_private = NULL;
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
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  return ret;
}
#endif

static const struct file_operations g_i2c_fops =
{
  .open = i2c_open,
  .close = i2c_close,
  .ioctl = i2c_ioctl,
#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
  .unlink = i2c_unlink,
#endif
};

int i2c_register(struct i2c_master_s *master, int bus)
{
  int ret;
  irqstate_t flags;
  char path[I2C_DRIVER_PATH_SIZE];

  if (master == NULL || master->ops == NULL || master->ops->transfer == NULL)
    {
      return -EINVAL;
    }
  ret = build_path(bus, path);
  if (ret != 0)
    {
      return ret;
    }
  struct i2c_driver_s *driver = kmm_zalloc(sizeof(*driver));
  if (driver == NULL)
    {
      return -ENOMEM;
    }
  ret = nxmutex_init(&driver->lock);
  if (ret != 0)
    {
      kmm_free(driver);
      return ret < 0 ? ret : -EIO;
    }
  driver->master = master;
  memcpy(driver->path, path, sizeof(path));

  flags = spin_lock_irqsave(&g_i2c_lock);
  if (find_master_locked(master) != NULL)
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
      driver->next = g_i2c_drivers;
      g_i2c_drivers = driver;
      ret = 0;
    }
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  if (ret != 0)
    {
      (void)nxmutex_destroy(&driver->lock);
      kmm_free(driver);
      return ret;
    }

  ret = register_driver(driver->path, &g_i2c_fops, 0666, driver);
  if (ret != 0)
    {
      flags = spin_lock_irqsave(&g_i2c_lock);
      remove_locked(driver);
      driver->publishing = false;
      driver->refs = 0;
      spin_unlock_irqrestore(&g_i2c_lock, flags);
      (void)destroy_driver(driver);
      return ret < 0 ? ret : -EIO;
    }

  flags = spin_lock_irqsave(&g_i2c_lock);
  driver->publishing = false;
  driver->registered = true;
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  return 0;
}

int i2c_unregister(struct i2c_master_s *master)
{
  int ret;
  int sync_error = 0;
  bool destroy = false;
  bool drain;
  irqstate_t flags;

  if (master == NULL)
    {
      return -EINVAL;
    }
  flags = spin_lock_irqsave(&g_i2c_lock);
  struct i2c_driver_s *driver = find_master_locked(master);
  if (driver == NULL)
    {
      ret = -ENOENT;
    }
  else if (driver->quarantined)
    {
      ret = -EUCLEAN;
    }
  else if (driver->publishing || driver->unregistering ||
           driver->opens != 0)
    {
      ret = -EBUSY;
    }
  else
    {
      driver->unregistering = true;
      driver->retiring = true;
      drain = !driver->fault;
      ret = 0;
    }
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  if (ret != 0)
    {
      return ret;
    }

  if (drain)
    {
      ret = nxmutex_lock(&driver->lock);
      if (ret != 0)
        {
          flags = spin_lock_irqsave(&g_i2c_lock);
          driver->fault = true;
          driver->unregistering = false;
          driver->retiring = false;
          spin_unlock_irqrestore(&g_i2c_lock, flags);
          return ret < 0 ? ret : -EIO;
        }
      ret = nxmutex_unlock(&driver->lock);
      if (ret != 0)
        {
          mark_fault(driver);
          sync_error = -EUCLEAN;
        }
    }

  ret = unregister_driver(driver->path);
  flags = spin_lock_irqsave(&g_i2c_lock);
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
  spin_unlock_irqrestore(&g_i2c_lock, flags);
  if (destroy)
    {
      int destroy_error = destroy_driver(driver);
      if (ret == 0 && destroy_error != 0)
        {
          ret = -EUCLEAN;
        }
    }
  return ret;
}
