/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rng200_random.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/spinlock.h"
#include "sinxos/string.h"

#include "raspi4b_rng200_random.h"

#define RNG200_SEED_WORDS (SINXOS_CHACHA20_RNG_SEED_SIZE / 4u)

static spinlock_t g_random_device_lock = SP_UNLOCKED;

static void secure_zero(void *memory, size_t length)
{
  volatile uint8_t *p = memory;
  while (length-- != 0)
    {
      *p++ = 0;
    }
}

static bool valid(struct raspi4b_rng200_random_s *owner)
{
  return owner != NULL && owner->identity == owner;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static void lifecycle_done(struct raspi4b_rng200_random_s *owner)
{
  irqstate_t flags = spin_lock_irqsave(&g_random_device_lock);
  owner->lifecycle_busy = false;
  spin_unlock_irqrestore(&g_random_device_lock, flags);
}

static int random_open(struct file *filep)
{
  if (filep == NULL || filep->f_inode == NULL)
    {
      return -EINVAL;
    }
  if ((filep->f_oflags & O_ACCMODE) != O_RDONLY)
    {
      return -EACCES;
    }

  struct raspi4b_rng200_random_s *owner = filep->f_inode->i_private;
  irqstate_t flags = spin_lock_irqsave(&g_random_device_lock);
  int ret = 0;
  if (!valid(owner) || !owner->ready)
    {
      ret = -ENODEV;
    }
  else if (owner->fault || !owner->prng.ready)
    {
      ret = -EUCLEAN;
    }
  else if (owner->lifecycle_busy)
    {
      ret = -EBUSY;
    }
  else
    {
      owner->opens++;
    }
  spin_unlock_irqrestore(&g_random_device_lock, flags);
  return ret;
}

static int random_close(struct file *filep)
{
  if (filep == NULL || filep->f_inode == NULL)
    {
      return -EINVAL;
    }
  struct raspi4b_rng200_random_s *owner = filep->f_inode->i_private;
  irqstate_t flags = spin_lock_irqsave(&g_random_device_lock);
  int ret = 0;
  if (!valid(owner) || owner->opens == 0)
    {
      ret = -EINVAL;
    }
  else
    {
      owner->opens--;
    }
  spin_unlock_irqrestore(&g_random_device_lock, flags);
  return ret;
}

static ssize_t random_read(struct file *filep, char *buffer, size_t length)
{
  if (filep == NULL || filep->f_inode == NULL)
    {
      return -EINVAL;
    }
  if (length > RASPI4B_RNG200_RANDOM_READ_MAX)
    {
      length = RASPI4B_RNG200_RANDOM_READ_MAX;
    }
  struct raspi4b_rng200_random_s *owner = filep->f_inode->i_private;
  int ret = raspi4b_rng200_random_read(owner, buffer, length);
  return ret < 0 ? ret : (ssize_t)length;
}

static const struct file_operations g_random_fops =
{
  .open = random_open,
  .close = random_close,
  .read = random_read,
};

int raspi4b_rng200_random_read(struct raspi4b_rng200_random_s *owner,
                               void *buffer, size_t length)
{
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (length == 0)
    {
      return 0;
    }
  if (buffer == NULL)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (owner->fault)
    {
      return -EUCLEAN;
    }
  if (!owner->ready || !owner->lock_initialized)
    {
      return -ENODEV;
    }

  int ret = normal(nxmutex_lock(&owner->lock));
  if (ret < 0)
    {
      return ret;
    }
  if (owner->fault)
    {
      ret = -EUCLEAN;
    }
  else
    {
      ret = sinxos_chacha20_rng_generate(&owner->prng, buffer, length);
      if (ret < 0)
        {
          owner->fault = true;
          sinxos_chacha20_rng_clear(&owner->prng);
        }
    }
  int unlock = normal(nxmutex_unlock(&owner->lock));
  if (unlock < 0)
    {
      owner->fault = true;
      sinxos_chacha20_rng_clear(&owner->prng);
      return unlock;
    }
  return ret;
}

int raspi4b_rng200_random_initialize(
  struct raspi4b_rng200_random_s *owner,
  const void *fdt, unsigned int fdt_size)
{
  uint8_t seed[SINXOS_CHACHA20_RNG_SEED_SIZE];
  uint32_t word;
  int ret;
  int cleanup;

  if (owner == NULL || fdt == NULL)
    {
      return -EINVAL;
    }
  if (owner->identity != NULL)
    {
      return -EBUSY;
    }
  memset(owner, 0, sizeof(*owner));
  memset(seed, 0, sizeof(seed));
  owner->identity = owner;

  ret = raspi4b_rng200_session_initialize(&owner->rng, fdt, fdt_size);
  if (ret < 0)
    {
      memset(owner, 0, sizeof(*owner));
      return ret;
    }

  for (unsigned int i = 0; i < RNG200_SEED_WORDS; i++)
    {
      word = 0;
      ret = bcm_rng200_session_read(&owner->rng, &word);
      if (ret < 0)
        {
          break;
        }
      seed[i * 4u] = (uint8_t)word;
      seed[i * 4u + 1u] = (uint8_t)(word >> 8);
      seed[i * 4u + 2u] = (uint8_t)(word >> 16);
      seed[i * 4u + 3u] = (uint8_t)(word >> 24);
    }
  if (ret == 0)
    {
      ret = sinxos_chacha20_rng_initialize(&owner->prng, seed);
    }
  secure_zero(seed, sizeof(seed));
  secure_zero(&word, sizeof(word));

  if (ret < 0)
    {
      cleanup = normal(bcm_rng200_session_recover_close(&owner->rng));
      sinxos_chacha20_rng_clear(&owner->prng);
      if (cleanup < 0)
        {
          owner->fault = true;
          return -EUCLEAN;
        }
      memset(owner, 0, sizeof(*owner));
      return ret;
    }

  ret = normal(bcm_rng200_session_close(&owner->rng));
  if (ret < 0)
    {
      sinxos_chacha20_rng_clear(&owner->prng);
      owner->fault = true;
      return ret;
    }

  ret = nxmutex_init(&owner->lock);
  if (ret < 0)
    {
      sinxos_chacha20_rng_clear(&owner->prng);
      memset(owner, 0, sizeof(*owner));
      return normal(ret);
    }
  owner->lock_initialized = true;
  owner->ready = true;
  return 0;
}

int raspi4b_rng200_random_register(struct raspi4b_rng200_random_s *owner)
{
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (!owner->ready || owner->fault || !owner->prng.ready)
    {
      return owner->fault ? -EUCLEAN : -ENODEV;
    }
  irqstate_t flags = spin_lock_irqsave(&g_random_device_lock);
  if (owner->lifecycle_busy || owner->random_registered ||
      owner->urandom_registered)
    {
      spin_unlock_irqrestore(&g_random_device_lock, flags);
      return -EBUSY;
    }
  owner->lifecycle_busy = true;
  spin_unlock_irqrestore(&g_random_device_lock, flags);

  int ret = normal(register_driver("/dev/urandom", &g_random_fops, 0444,
                                   owner));
  if (ret < 0)
    {
      lifecycle_done(owner);
      return ret;
    }
  flags = spin_lock_irqsave(&g_random_device_lock);
  owner->urandom_registered = true;
  spin_unlock_irqrestore(&g_random_device_lock, flags);
  ret = normal(register_driver("/dev/random", &g_random_fops, 0444, owner));
  if (ret == 0)
    {
      flags = spin_lock_irqsave(&g_random_device_lock);
      owner->random_registered = true;
      owner->lifecycle_busy = false;
      spin_unlock_irqrestore(&g_random_device_lock, flags);
      return 0;
    }

  int cleanup = normal(unregister_driver("/dev/urandom"));
  if (cleanup < 0)
    {
      owner->fault = true;
      lifecycle_done(owner);
      return -EUCLEAN;
    }
  flags = spin_lock_irqsave(&g_random_device_lock);
  owner->urandom_registered = false;
  owner->lifecycle_busy = false;
  spin_unlock_irqrestore(&g_random_device_lock, flags);
  return ret;
}

static int close_common(struct raspi4b_rng200_random_s *owner, bool recover)
{
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (owner->fault && !recover)
    {
      return -EUCLEAN;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }

  irqstate_t flags = spin_lock_irqsave(&g_random_device_lock);
  if (owner->opens != 0)
    {
      spin_unlock_irqrestore(&g_random_device_lock, flags);
      return -EBUSY;
    }
  if (owner->lifecycle_busy)
    {
      spin_unlock_irqrestore(&g_random_device_lock, flags);
      return -EBUSY;
    }
  owner->lifecycle_busy = true;
  spin_unlock_irqrestore(&g_random_device_lock, flags);

  if (owner->urandom_registered)
    {
      int ret = normal(unregister_driver("/dev/urandom"));
      if (ret < 0 && ret != -ENOENT)
        {
          owner->fault = true;
          lifecycle_done(owner);
          return ret;
        }
      flags = spin_lock_irqsave(&g_random_device_lock);
      owner->urandom_registered = false;
      spin_unlock_irqrestore(&g_random_device_lock, flags);
    }
  if (owner->random_registered)
    {
      int ret = normal(unregister_driver("/dev/random"));
      if (ret < 0 && ret != -ENOENT)
        {
          owner->fault = true;
          lifecycle_done(owner);
          return ret;
        }
      flags = spin_lock_irqsave(&g_random_device_lock);
      owner->random_registered = false;
      spin_unlock_irqrestore(&g_random_device_lock, flags);
    }

  sinxos_chacha20_rng_clear(&owner->prng);
  if (owner->lock_initialized)
    {
      int ret = normal(nxmutex_destroy(&owner->lock));
      owner->lock_initialized = false;
      if (ret < 0)
        {
          owner->ready = false;
          owner->fault = true;
          lifecycle_done(owner);
          return ret;
        }
    }
  owner->ready = false;

  if (owner->rng.identity != NULL)
    {
      int ret = normal(bcm_rng200_session_recover_close(&owner->rng));
      if (ret < 0)
        {
          owner->fault = true;
          lifecycle_done(owner);
          return ret;
        }
    }
  memset(owner, 0, sizeof(*owner));
  return 0;
}

int raspi4b_rng200_random_close(struct raspi4b_rng200_random_s *owner)
{
  return close_common(owner, false);
}

int raspi4b_rng200_random_recover_close(
  struct raspi4b_rng200_random_s *owner)
{
  return close_common(owner, true);
}
