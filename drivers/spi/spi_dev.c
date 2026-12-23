/****************************************************************************
 * drivers/spi/spi_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/fs/ioctl.h"
#include "sinxos/libs/spi/spi_master.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/spinlock.h"
#include "sinxos/stdbool.h"
#include "sinxos/string.h"

#define SPI_DRIVER_MAX_TRANSFERS 16u
#define SPI_DRIVER_MAX_BYTES 65535u
#define SPI_DRIVER_PATH_SIZE 16u
#define SPI_DRIVER_COUNT_MAX ((unsigned int)-1)

struct spi_driver_s
{
  struct spi_driver_s *next;
  struct spi_master_s *master;
  mutex_t lock;
  unsigned int refs;
  unsigned int opens;
  bool publishing;
  bool registered;
  bool unregistering;
  bool retiring;
  bool fault;
  bool quarantined;
  char path[SPI_DRIVER_PATH_SIZE];
};

static struct spi_driver_s *g_spi_drivers;
static spinlock_t g_spi_lock = SP_UNLOCKED;

static struct spi_driver_s *find_master_locked(
  struct spi_master_s *master)
{
  for (struct spi_driver_s *driver = g_spi_drivers; driver != NULL;
       driver = driver->next)
    {
      if (driver->master == master)
        {
          return driver;
        }
    }
  return NULL;
}

static struct spi_driver_s *find_path_locked(const char *path)
{
  for (struct spi_driver_s *driver = g_spi_drivers; driver != NULL;
       driver = driver->next)
    {
      if (strcmp(driver->path, path) == 0)
        {
          return driver;
        }
    }
  return NULL;
}

static struct spi_driver_s *find_pointer_locked(void *private_data)
{
  for (struct spi_driver_s *driver = g_spi_drivers; driver != NULL;
       driver = driver->next)
    {
      if (driver == private_data)
        {
          return driver;
        }
    }
  return NULL;
}

static void remove_locked(struct spi_driver_s *driver)
{
  struct spi_driver_s **link = &g_spi_drivers;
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

static bool release_locked(struct spi_driver_s *driver)
{
  if (driver->refs != 0)
    {
      driver->refs--;
    }
  return driver->refs == 0 && !driver->registered &&
         !driver->publishing && !driver->quarantined;
}

static int destroy_driver(struct spi_driver_s *driver)
{
  int ret = nxmutex_destroy(&driver->lock);
  if (ret == 0)
    {
      kmm_free(driver);
    }
  return ret;
}

static void release_driver(struct spi_driver_s *driver)
{
  irqstate_t flags = spin_lock_irqsave(&g_spi_lock);
  bool destroy = release_locked(driver);
  spin_unlock_irqrestore(&g_spi_lock, flags);
  if (destroy)
    {
      (void)destroy_driver(driver);
    }
}

static void mark_fault(struct spi_driver_s *driver)
{
  irqstate_t flags = spin_lock_irqsave(&g_spi_lock);
  driver->fault = true;
  spin_unlock_irqrestore(&g_spi_lock, flags);
}

static int operation_state(struct spi_driver_s *driver)
{
  irqstate_t flags = spin_lock_irqsave(&g_spi_lock);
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
  spin_unlock_irqrestore(&g_spi_lock, flags);
  return ret;
}

static int unlock_device(struct spi_driver_s *driver, int error)
{
  int unlock = nxmutex_unlock(&driver->lock);
  if (unlock == 0)
    {
      return error;
    }
  mark_fault(driver);
  return -EUCLEAN;
}

static int build_path(int bus, char path[SPI_DRIVER_PATH_SIZE])
{
  char digits[3];
  unsigned int count = 0;
  unsigned int value;

  if (bus < 0 || bus > 99)
    {
      return -EINVAL;
    }
  memcpy(path, "/dev/spi", 8);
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

static bool wraps(const void *pointer, size_t size)
{
  return (uintptr_t)pointer > UINTPTR_MAX - size;
}

static bool overlaps(const void *left, size_t left_size,
                     const void *right, size_t right_size)
{
  return (uintptr_t)left < (uintptr_t)right + right_size &&
         (uintptr_t)right < (uintptr_t)left + left_size;
}

static int validate_sequence(const struct spi_sequence_s *sequence)
{
  size_t bytes = 0;
  size_t descriptors;

  if (sequence == NULL || wraps(sequence, sizeof(*sequence)))
    {
      return -EINVAL;
    }
  if (sequence->ntrans == 0 || sequence->trans == NULL)
    {
      return -EINVAL;
    }
  if (sequence->ntrans > SPI_DRIVER_MAX_TRANSFERS)
    {
      return -E2BIG;
    }
  if (sequence->nbits != 8 || sequence->mode > 3)
    {
      return -ENOTSUP;
    }
  if (sequence->frequency == 0)
    {
      return -EINVAL;
    }
  descriptors = (size_t)sequence->ntrans * sizeof(*sequence->trans);
  if (wraps(sequence->trans, descriptors))
    {
      return -EOVERFLOW;
    }
#ifdef CONFIG_SPI_DELAY_CONTROL
  if (sequence->a != 0 || sequence->b != 0 || sequence->c != 0 ||
      sequence->i != 0)
    {
      return -ENOTSUP;
    }
#endif
  for (unsigned int i = 0; i < sequence->ntrans; i++)
    {
      const struct spi_trans_s *transfer = &sequence->trans[i];
      if (transfer->nwords == 0)
        {
          return -EINVAL;
        }
      if (transfer->nwords > SPI_DRIVER_MAX_BYTES - bytes)
        {
          return -E2BIG;
        }
      if (transfer->delay != 0 && !transfer->deselect)
        {
          return -ENOTSUP;
        }
#ifdef CONFIG_SPI_CMDDATA
      if (transfer->cmd)
        {
          return -ENOTSUP;
        }
#endif
#ifdef CONFIG_SPI_HWFEATURES
      if (transfer->hwfeat != 0)
        {
          return -ENOTSUP;
        }
#endif
      if ((transfer->txbuffer != NULL &&
           wraps(transfer->txbuffer, transfer->nwords)) ||
          (transfer->rxbuffer != NULL &&
           wraps(transfer->rxbuffer, transfer->nwords)))
        {
          return -EOVERFLOW;
        }
      if ((transfer->txbuffer != NULL &&
           (overlaps(transfer->txbuffer, transfer->nwords,
                     sequence, sizeof(*sequence)) ||
            overlaps(transfer->txbuffer, transfer->nwords,
                     sequence->trans, descriptors))) ||
          (transfer->rxbuffer != NULL &&
           (overlaps(transfer->rxbuffer, transfer->nwords,
                     sequence, sizeof(*sequence)) ||
            overlaps(transfer->rxbuffer, transfer->nwords,
                     sequence->trans, descriptors))))
        {
          return -EINVAL;
        }
      bytes += transfer->nwords;
    }
  if (!sequence->trans[sequence->ntrans - 1u].deselect)
    {
      return -ENOTSUP;
    }
  return 0;
}

static struct spi_driver_s *acquire_from_inode(struct inode *inode, int *error)
{
  irqstate_t flags;
  struct spi_driver_s *driver;

  *error = -ENODEV;
  if (inode == NULL)
    {
      return NULL;
    }
  flags = spin_lock_irqsave(&g_spi_lock);
  driver = find_pointer_locked(inode->i_private);
  if (driver != NULL && driver->registered && !driver->publishing &&
      !driver->unregistering && !driver->retiring && !driver->quarantined)
    {
      if (driver->fault)
        {
          *error = -EUCLEAN;
          driver = NULL;
        }
      else if (driver->refs == SPI_DRIVER_COUNT_MAX)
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
  spin_unlock_irqrestore(&g_spi_lock, flags);
  return driver;
}

static struct spi_driver_s *acquire_from_file(struct file *file, int *error)
{
  irqstate_t flags;
  struct spi_driver_s *driver;

  *error = -ENODEV;
  if (file == NULL)
    {
      return NULL;
    }
  flags = spin_lock_irqsave(&g_spi_lock);
  driver = file->f_priv;
  if (driver == NULL)
    {
      driver = NULL;
    }
  else if (driver->refs == SPI_DRIVER_COUNT_MAX)
    {
      *error = -EMFILE;
      driver = NULL;
    }
  else
    {
      driver->refs++;
      *error = 0;
    }
  spin_unlock_irqrestore(&g_spi_lock, flags);
  return driver;
}

static int spi_open(struct file *file)
{
  int ret;
  bool committed = false;
  bool destroy;
  struct spi_driver_s *driver = acquire_from_inode(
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
  irqstate_t flags = spin_lock_irqsave(&g_spi_lock);
  if (!driver->registered || driver->publishing ||
      driver->unregistering || driver->retiring || driver->quarantined)
    {
      ret = -ENODEV;
    }
  else if (driver->fault)
    {
      ret = -EUCLEAN;
    }
  else if (driver->opens == SPI_DRIVER_COUNT_MAX)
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
  spin_unlock_irqrestore(&g_spi_lock, flags);

  if (nxmutex_unlock(&driver->lock) != 0)
    {
      flags = spin_lock_irqsave(&g_spi_lock);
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
      spin_unlock_irqrestore(&g_spi_lock, flags);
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

static int spi_close(struct file *file)
{
  bool skip;
  bool destroy;
  irqstate_t flags;
  struct spi_driver_s *driver;

  if (file == NULL)
    {
      return -ENODEV;
    }
  flags = spin_lock_irqsave(&g_spi_lock);
  driver = (struct spi_driver_s *)file->f_priv;
  if (driver == NULL)
    {
      spin_unlock_irqrestore(&g_spi_lock, flags);
      return -ENODEV;
    }
  skip = driver->fault || driver->quarantined;
  spin_unlock_irqrestore(&g_spi_lock, flags);
  if (!skip)
    {
      int ret = nxmutex_lock(&driver->lock);
      if (ret != 0)
        {
          mark_fault(driver);
        }
      flags = spin_lock_irqsave(&g_spi_lock);
      if (driver->opens != 0)
        {
          driver->opens--;
        }
      spin_unlock_irqrestore(&g_spi_lock, flags);
      if (ret == 0 && nxmutex_unlock(&driver->lock) != 0)
        {
          mark_fault(driver);
        }
    }
  else
    {
      flags = spin_lock_irqsave(&g_spi_lock);
      if (driver->opens != 0)
        {
          driver->opens--;
        }
      spin_unlock_irqrestore(&g_spi_lock, flags);
    }
  flags = spin_lock_irqsave(&g_spi_lock);
  file->f_priv = NULL;
  destroy = release_locked(driver);
  spin_unlock_irqrestore(&g_spi_lock, flags);
  if (destroy)
    {
      (void)destroy_driver(driver);
    }
  return 0;
}

static int spi_ioctl(struct file *file, int command, unsigned long argument)
{
  int ret;
  bool locked = false;
  struct spi_driver_s *driver = acquire_from_file(file, &ret);
  if (driver == NULL)
    {
      return ret;
    }
  if (command == SPIIOC_TRANSFER)
    {
      const struct spi_sequence_s *sequence =
        (const struct spi_sequence_s *)(uintptr_t)argument;
      ret = validate_sequence(sequence);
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
          ret = driver->master->ops->transfer(driver->master, sequence);
          if (ret > 0)
            {
              ret = -EIO;
            }
        }
      locked = false;
      ret = unlock_device(driver, ret);
      goto out;
    }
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
static int spi_unlink(struct inode *inode)
{
  struct spi_driver_s *driver;
  irqstate_t flags;
  int ret;

  if (inode == NULL)
    {
      return -EINVAL;
    }
  flags = spin_lock_irqsave(&g_spi_lock);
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
  spin_unlock_irqrestore(&g_spi_lock, flags);
  return ret;
}
#endif

static const struct file_operations g_spi_fops =
{
  .open = spi_open,
  .close = spi_close,
  .ioctl = spi_ioctl,
#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
  .unlink = spi_unlink,
#endif
};

int spi_register(struct spi_master_s *master, int bus)
{
  int ret;
  irqstate_t flags;
  char path[SPI_DRIVER_PATH_SIZE];

  if (master == NULL || master->ops == NULL || master->ops->transfer == NULL)
    {
      return -EINVAL;
    }
  ret = build_path(bus, path);
  if (ret != 0)
    {
      return ret;
    }
  struct spi_driver_s *driver = kmm_zalloc(sizeof(*driver));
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

  flags = spin_lock_irqsave(&g_spi_lock);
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
      driver->next = g_spi_drivers;
      g_spi_drivers = driver;
      ret = 0;
    }
  spin_unlock_irqrestore(&g_spi_lock, flags);
  if (ret != 0)
    {
      (void)nxmutex_destroy(&driver->lock);
      kmm_free(driver);
      return ret;
    }

  ret = register_driver(driver->path, &g_spi_fops, 0666, driver);
  if (ret != 0)
    {
      flags = spin_lock_irqsave(&g_spi_lock);
      remove_locked(driver);
      driver->publishing = false;
      driver->refs = 0;
      spin_unlock_irqrestore(&g_spi_lock, flags);
      (void)destroy_driver(driver);
      return ret < 0 ? ret : -EIO;
    }

  flags = spin_lock_irqsave(&g_spi_lock);
  driver->publishing = false;
  driver->registered = true;
  spin_unlock_irqrestore(&g_spi_lock, flags);
  return 0;
}

int spi_unregister(struct spi_master_s *master)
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
  flags = spin_lock_irqsave(&g_spi_lock);
  struct spi_driver_s *driver = find_master_locked(master);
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
  spin_unlock_irqrestore(&g_spi_lock, flags);
  if (ret != 0)
    {
      return ret;
    }

  if (drain)
    {
      ret = nxmutex_lock(&driver->lock);
      if (ret != 0)
        {
          flags = spin_lock_irqsave(&g_spi_lock);
          driver->fault = true;
          driver->unregistering = false;
          driver->retiring = false;
          spin_unlock_irqrestore(&g_spi_lock, flags);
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
  flags = spin_lock_irqsave(&g_spi_lock);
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
  spin_unlock_irqrestore(&g_spi_lock, flags);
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
