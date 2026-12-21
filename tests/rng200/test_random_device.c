/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/spinlock.h"
#include "bsp/arm64/raspi4b/src/raspi4b_rng200_random.h"

#define BASE 0xfe104000u

struct device_slot_s
{
  const struct file_operations *ops;
  void *private_data;
  bool registered;
};

static struct device_slot_s g_urandom;
static struct device_slot_s g_random;
static const char *g_register_fail;
static int g_register_error;
static const char *g_unregister_fail;
static int g_unregister_error;
static unsigned int g_unregister_order[2];
static unsigned int g_unregister_count;

static uint32_t g_control;
static uint32_t g_status;
static uint32_t g_count;
static uint32_t g_words[32];
static unsigned int g_word_index;
static unsigned int g_word_count;
static unsigned int g_writes;
static unsigned int g_data_reads;
static unsigned int g_delays;
static bool g_drop_second_write;
static bool g_fail_after_data;

static int g_session_init_error;
static int g_lock_error;
static int g_unlock_error;
static int g_init_error;
static int g_destroy_error;
static bool g_interrupt;
static bool g_spin_locked;

static const uint8_t g_expected[96] =
  {
    0x8b,0x99,0xb2,0x28,0x8a,0x17,0xef,0x0b,
    0x96,0xac,0x43,0xfa,0x85,0x2e,0xf0,0x11,
    0xda,0x3c,0x17,0x0d,0x0f,0xdf,0x4c,0xba,
    0x1f,0xc7,0xe6,0x97,0x7e,0x3a,0xf8,0x5c,
    0x23,0x34,0x13,0xfd,0x74,0x98,0xc9,0x92,
    0xec,0x21,0xb2,0xa1,0x2e,0xc1,0xcd,0xd7,
    0x2d,0xf3,0x49,0x06,0xce,0xcf,0xed,0x9d,
    0x47,0x78,0x73,0x0b,0x53,0xcf,0x2d,0x7a,
    0xe6,0x5e,0x49,0xa2,0x12,0x50,0x0d,0x7f,
    0x5b,0xc0,0xb9,0x93,0x7a,0x9e,0x51,0x71,
    0x2c,0x9d,0xeb,0x39,0xb2,0xec,0x9b,0x62,
    0xe6,0xac,0x04,0x77,0xc6,0xda,0xf0,0xad
  };

uint32_t getreg32(unsigned long address)
{
  switch (address - BASE)
    {
      case 0x00: return g_control;
      case 0x18:
        return g_status | (g_fail_after_data && g_data_reads ? 0x20u : 0);
      case 0x20:
        assert(g_word_index < g_word_count);
        g_data_reads++;
        return g_words[g_word_index++];
      case 0x24: return g_count;
      default: assert(0); return 0;
    }
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address == BASE);
  g_writes++;
  if (g_drop_second_write && g_writes == 2)
    {
      return;
    }
  g_control = value;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 10);
  g_delays++;
}

int nxmutex_init(mutex_t *mutex)
{
  assert(mutex != NULL);
  return g_init_error;
}

int nxmutex_destroy(mutex_t *mutex)
{
  assert(mutex != NULL);
  return g_destroy_error;
}

int nxmutex_lock(mutex_t *mutex)
{
  assert(mutex != NULL);
  return g_lock_error;
}

int nxmutex_unlock(mutex_t *mutex)
{
  assert(mutex != NULL);
  return g_unlock_error;
}

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock != NULL && !g_spin_locked);
  g_spin_locked = true;
  return 11;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock != NULL && flags == 11 && g_spin_locked);
  g_spin_locked = false;
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static struct device_slot_s *slot(const char *path)
{
  if (strcmp(path, "/dev/urandom") == 0)
    {
      return &g_urandom;
    }
  if (strcmp(path, "/dev/random") == 0)
    {
      return &g_random;
    }
  assert(0);
  return NULL;
}

int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv)
{
  assert(mode == 0444 && ops != NULL && priv != NULL);
  if (g_register_fail != NULL && strcmp(g_register_fail, path) == 0)
    {
      return g_register_error;
    }
  struct device_slot_s *entry = slot(path);
  if (entry->registered)
    {
      return -EEXIST;
    }
  entry->ops = ops;
  entry->private_data = priv;
  entry->registered = true;
  return 0;
}

int unregister_driver(const char *path)
{
  if (g_unregister_fail != NULL && strcmp(g_unregister_fail, path) == 0)
    {
      return g_unregister_error;
    }
  struct device_slot_s *entry = slot(path);
  if (!entry->registered)
    {
      return -ENOENT;
    }
  entry->registered = false;
  entry->ops = NULL;
  entry->private_data = NULL;
  if (g_unregister_count < 2)
    {
      g_unregister_order[g_unregister_count++] =
        strcmp(path, "/dev/urandom") == 0 ? 0u : 1u;
    }
  return 0;
}

int raspi4b_rng200_session_initialize(struct bcm_rng200_session_s *session,
                                      const void *fdt, unsigned int fdt_size)
{
  assert(fdt == (const void *)0x1000u && fdt_size == 100u);
  if (g_session_init_error < 0)
    {
      return g_session_init_error;
    }
  return bcm_rng200_session_initialize(session, BASE);
}

static void reset_mock(void)
{
  assert(!g_urandom.registered && !g_random.registered && !g_spin_locked);
  memset(&g_urandom, 0, sizeof(g_urandom));
  memset(&g_random, 0, sizeof(g_random));
  g_register_fail = NULL;
  g_register_error = 0;
  g_unregister_fail = NULL;
  g_unregister_error = 0;
  memset(g_unregister_order, 0, sizeof(g_unregister_order));
  g_unregister_count = 0;
  g_control = 0;
  g_status = 0;
  g_count = 1;
  g_word_index = 0;
  g_word_count = 16;
  for (unsigned int i = 0; i < 16; i++)
    {
      unsigned int base = i * 4u;
      g_words[i] = (uint32_t)base | ((uint32_t)(base + 1) << 8) |
                   ((uint32_t)(base + 2) << 16) |
                   ((uint32_t)(base + 3) << 24);
    }
  g_writes = 0;
  g_data_reads = 0;
  g_delays = 0;
  g_drop_second_write = false;
  g_fail_after_data = false;
  g_session_init_error = 0;
  g_lock_error = 0;
  g_unlock_error = 0;
  g_init_error = 0;
  g_destroy_error = 0;
  g_interrupt = false;
}

static void initialized(struct raspi4b_rng200_random_s *owner)
{
  memset(owner, 0, sizeof(*owner));
  assert(raspi4b_rng200_random_initialize(owner, (const void *)0x1000u,
                                          100u) == 0);
  assert(owner->ready && owner->prng.ready && owner->lock_initialized &&
         owner->rng.identity == NULL && g_control == 0 && g_writes == 2);
}

static void test_normal_and_device(void)
{
  uint8_t bytes[96];
  char capped[RASPI4B_RNG200_RANDOM_READ_MAX];
  reset_mock();
  struct raspi4b_rng200_random_s owner;
  initialized(&owner);
  assert(raspi4b_rng200_random_read(&owner, bytes, sizeof(bytes)) == 0);
  assert(memcmp(bytes, g_expected, sizeof(bytes)) == 0);
  assert(raspi4b_rng200_random_initialize(&owner, (const void *)0x1000u,
                                          100u) == -EBUSY);
  assert(raspi4b_rng200_random_register(&owner) == 0);
  assert(raspi4b_rng200_random_register(&owner) == -EBUSY);
  assert(g_urandom.registered && g_random.registered &&
         g_urandom.private_data == &owner &&
         g_random.private_data == &owner);

  struct inode inode = { .i_private = &owner };
  struct file file = { .f_oflags = O_RDONLY | O_NONBLOCK,
                       .f_inode = &inode };
  struct file file2 = { .f_oflags = O_RDONLY, .f_inode = &inode };
  assert(g_urandom.ops->open(&file) == 0 && owner.opens == 1);
  assert(g_random.ops->open(&file2) == 0 && owner.opens == 2);
  file.f_oflags = O_WRONLY;
  assert(g_urandom.ops->open(&file) == -EACCES && owner.opens == 2);
  file.f_oflags = O_RDONLY;
  assert(g_urandom.ops->read(&file, NULL, 0) == 0);
  assert(g_urandom.ops->read(&file, capped, sizeof(capped)) ==
         RASPI4B_RNG200_RANDOM_READ_MAX);
  assert(raspi4b_rng200_random_close(&owner) == -EBUSY);
  assert(g_urandom.registered && g_random.registered);
  assert(g_urandom.ops->close(&file) == 0 && owner.opens == 1);
  assert(g_random.ops->close(&file2) == 0 && owner.opens == 0);
  assert(g_random.ops->close(&file2) == -EINVAL);
  assert(raspi4b_rng200_random_close(&owner) == 0);
  assert(!g_urandom.registered && !g_random.registered);
  assert(g_unregister_count == 2 && g_unregister_order[0] == 0 &&
         g_unregister_order[1] == 1);
  assert(owner.identity == NULL && owner.opens == 0);
}

static void test_initialization_failures(void)
{
  struct raspi4b_rng200_random_s owner;
  reset_mock();
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_rng200_random_initialize(NULL, (const void *)0x1000u, 100u) ==
         -EINVAL);
  assert(raspi4b_rng200_random_initialize(&owner, NULL, 100u) == -EINVAL);
  g_session_init_error = -ENODEV;
  assert(raspi4b_rng200_random_initialize(&owner, (const void *)0x1000u,
                                          100u) == -ENODEV);
  assert(owner.identity == NULL && g_writes == 0);

  reset_mock();
  memset(&owner, 0, sizeof(owner));
  g_words[3] = 0;
  assert(raspi4b_rng200_random_initialize(&owner, (const void *)0x1000u,
                                          100u) == -EIO);
  assert(owner.identity == NULL && g_control == 0 && g_writes == 2);

  reset_mock();
  memset(&owner, 0, sizeof(owner));
  g_drop_second_write = true;
  assert(raspi4b_rng200_random_initialize(&owner, (const void *)0x1000u,
                                          100u) == -EUCLEAN);
  assert(owner.identity == &owner && owner.fault && !owner.ready &&
         owner.rng.identity == &owner.rng && g_control == 1);
  g_drop_second_write = false;
  assert(raspi4b_rng200_random_recover_close(&owner) == 0);
  assert(owner.identity == NULL && g_control == 0);

  reset_mock();
  memset(&owner, 0, sizeof(owner));
  g_init_error = -ENOMEM;
  assert(raspi4b_rng200_random_initialize(&owner, (const void *)0x1000u,
                                          100u) == -ENOMEM);
  assert(owner.identity == NULL && g_control == 0 && g_writes == 2);
}

static void test_registration_failures(void)
{
  struct raspi4b_rng200_random_s owner;
  reset_mock();
  initialized(&owner);
  g_register_fail = "/dev/random";
  g_register_error = -EEXIST;
  assert(raspi4b_rng200_random_register(&owner) == -EEXIST);
  assert(!g_urandom.registered && !g_random.registered && owner.ready &&
         !owner.fault);
  assert(raspi4b_rng200_random_close(&owner) == 0);

  reset_mock();
  initialized(&owner);
  g_register_fail = "/dev/random";
  g_register_error = -EEXIST;
  g_unregister_fail = "/dev/urandom";
  g_unregister_error = -EIO;
  assert(raspi4b_rng200_random_register(&owner) == -EUCLEAN);
  assert(g_urandom.registered && !g_random.registered && owner.fault &&
         owner.urandom_registered);
  g_register_fail = NULL;
  g_unregister_fail = NULL;
  assert(raspi4b_rng200_random_recover_close(&owner) == 0);
  assert(!g_urandom.registered && !g_random.registered);
}

static void test_read_and_close_faults(void)
{
  struct raspi4b_rng200_random_s owner;
  char byte[16];
  reset_mock();
  initialized(&owner);
  assert(raspi4b_rng200_random_register(&owner) == 0);
  struct inode inode = { .i_private = &owner };
  struct file file = { .f_oflags = O_RDONLY, .f_inode = &inode };
  assert(g_urandom.ops->open(&file) == 0);
  g_unlock_error = -EPERM;
  assert(g_urandom.ops->read(&file, byte, sizeof(byte)) == -EPERM);
  g_unlock_error = 0;
  assert(owner.fault && !owner.prng.ready);
  assert(g_urandom.ops->read(&file, byte, sizeof(byte)) == -EUCLEAN);
  assert(g_urandom.ops->close(&file) == 0 && owner.opens == 0);
  assert(raspi4b_rng200_random_close(&owner) == -EUCLEAN);
  assert(raspi4b_rng200_random_recover_close(&owner) == 0);
  assert(!g_urandom.registered && !g_random.registered);

  reset_mock();
  initialized(&owner);
  assert(raspi4b_rng200_random_register(&owner) == 0);
  g_unregister_fail = "/dev/urandom";
  g_unregister_error = -EIO;
  assert(raspi4b_rng200_random_close(&owner) == -EIO);
  assert(owner.fault && g_urandom.registered && g_random.registered);
  g_unregister_fail = NULL;
  assert(raspi4b_rng200_random_recover_close(&owner) == 0);
  assert(!g_urandom.registered && !g_random.registered);

  reset_mock();
  initialized(&owner);
  g_interrupt = true;
  assert(raspi4b_rng200_random_read(&owner, byte, sizeof(byte)) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_rng200_random_read(&owner, NULL, 1) == -EINVAL);
  g_destroy_error = -EIO;
  assert(raspi4b_rng200_random_close(&owner) == -EIO);
  assert(owner.fault && !owner.lock_initialized && owner.identity == &owner);
  g_destroy_error = 0;
  assert(raspi4b_rng200_random_recover_close(&owner) == 0);
  assert(owner.identity == NULL);
}

int main(void)
{
  test_normal_and_device();
  test_initialization_failures();
  test_registration_failures();
  test_read_and_close_faults();
  puts("RNG200 CSPRNG device tests passed.");
  return 0;
}
