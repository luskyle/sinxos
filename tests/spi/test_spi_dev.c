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
#include "sinxos/libs/spi/spi_master.h"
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

struct mock_master
{
  struct spi_master_s master;
  int transfer_result;
  unsigned int transfer_calls;
  const struct spi_sequence_s *seen_sequence;
  bool serialize;
  pthread_mutex_t serial_lock;
  pthread_cond_t serial_cond;
  bool serial_entered;
  bool serial_release;
  unsigned int inside;
  unsigned int max_inside;
};

static struct mock_master g_master0;
static struct mock_master g_master1;

static int mock_transfer(struct spi_master_s *master,
                         const struct spi_sequence_s *sequence)
{
  struct mock_master *model = (struct mock_master *)master;
  model->transfer_calls++;
  model->seen_sequence = sequence;
  if (model->serialize)
    {
      assert(pthread_mutex_lock(&model->serial_lock) == 0);
      model->inside++;
      if (model->inside > model->max_inside)
        {
          model->max_inside = model->inside;
        }
      model->serial_entered = true;
      assert(pthread_cond_broadcast(&model->serial_cond) == 0);
      while (!model->serial_release)
        {
          assert(pthread_cond_wait(&model->serial_cond,
                                   &model->serial_lock) == 0);
        }
      model->inside--;
      assert(pthread_mutex_unlock(&model->serial_lock) == 0);
    }
  return model->transfer_result;
}

static const struct spi_master_ops_s g_ops =
{
  .transfer = mock_transfer,
};

static void mock_initialize(struct mock_master *model)
{
  memset(model, 0, sizeof(*model));
  assert(pthread_mutex_init(&model->serial_lock, NULL) == 0);
  assert(pthread_cond_init(&model->serial_cond, NULL) == 0);
  model->master.ops = &g_ops;
}

static void mock_reset_state(struct mock_master *model)
{
  model->master.ops = &g_ops;
  model->transfer_result = 0;
  model->transfer_calls = 0;
  model->seen_sequence = NULL;
  model->serialize = false;
  model->serial_entered = false;
  model->serial_release = false;
  model->inside = 0;
  model->max_inside = 0;
}

static void wait_serial_entered(struct mock_master *model)
{
  assert(pthread_mutex_lock(&model->serial_lock) == 0);
  while (!model->serial_entered)
    {
      assert(pthread_cond_wait(&model->serial_cond,
                               &model->serial_lock) == 0);
    }
  assert(pthread_mutex_unlock(&model->serial_lock) == 0);
}

static void release_serial(struct mock_master *model)
{
  assert(pthread_mutex_lock(&model->serial_lock) == 0);
  model->serial_release = true;
  assert(pthread_cond_broadcast(&model->serial_cond) == 0);
  assert(pthread_mutex_unlock(&model->serial_lock) == 0);
}

static struct file open_device(struct vfs_node *node)
{
  assert(node != NULL && node->ops != NULL && node->ops->open != NULL);
  struct file file = { .f_oflags = O_RDWR, .f_inode = &node->inode };
  assert(node->ops->open(&file) == 0);
  assert(file.f_priv != NULL);
  return file;
}

static void close_device(struct vfs_node *node, struct file *file)
{
  assert(node != NULL && node->ops != NULL && node->ops->close != NULL);
  assert(node->ops->close(file) == 0);
  assert(file->f_priv == NULL);
}

static void assert_clean(void)
{
  assert(named_nodes() == 0);
  assert(g_live_allocations == 0);
  assert(g_total_allocations == g_total_frees);
  assert(atomic_load(&g_blocked_lockers) == 0);
  assert(atomic_load(&g_last_mutex) == 0);
}

static void registration_and_paths(void)
{
  struct spi_master_s empty = {0};
  struct spi_master_ops_s no_transfer = {0};
  empty.ops = &no_transfer;

  assert(spi_register(NULL, 0) == -EINVAL);
  assert(spi_register(&empty, 0) == -EINVAL);
  assert(spi_register(&g_master0.master, -1) == -EINVAL);
  assert(spi_register(&g_master0.master, 100) == -EINVAL);
  assert(named_nodes() == 0 && g_live_allocations == 0);

  g_fail_allocation = 1;
  assert(spi_register(&g_master0.master, 0) == -ENOMEM);
  g_fail_mutex_init = 1;
  assert(spi_register(&g_master0.master, 0) == -EIO);
  assert(named_nodes() == 0 && g_live_allocations == 0);

  assert(spi_register(&g_master0.master, 0) == 0);
  struct vfs_node *node = find_node("/dev/spi0");
  assert(node != NULL && node->mode == 0666 &&
         node->inode.i_private == node->priv &&
         node->ops->open != NULL && node->ops->close != NULL &&
         node->ops->ioctl != NULL && node->ops->unlink != NULL);
  assert(spi_register(&g_master0.master, 1) == -EBUSY);
  assert(spi_register(&g_master1.master, 0) == -EEXIST);
  assert(spi_unregister(NULL) == -EINVAL);
  assert(spi_unregister(&g_master1.master) == -ENOENT);
  assert(spi_unregister(&g_master0.master) == 0);
  assert(find_node("/dev/spi0") == NULL && node->inode.i_private == NULL);
  assert(spi_unregister(&g_master0.master) == -ENOENT);
  assert_clean();

  assert(spi_register(&g_master0.master, 9) == 0);
  assert(spi_register(&g_master1.master, 99) == 0);
  assert(find_node("/dev/spi9") != NULL);
  assert(find_node("/dev/spi99") != NULL);
  assert(spi_unregister(&g_master0.master) == 0);
  assert(spi_unregister(&g_master1.master) == 0);
  assert_clean();

  g_register_error = -EIO;
  assert(spi_register(&g_master0.master, 3) == -EIO);
  assert(named_nodes() == 0 && g_live_allocations == 0);
  g_register_error = 7;
  assert(spi_register(&g_master0.master, 3) == -EIO);
  assert(named_nodes() == 0 && g_live_allocations == 0);
  assert(spi_register(&g_master0.master, 3) == 0);
  assert(spi_unregister(&g_master0.master) == 0);
  assert_clean();
}

static void open_close_and_busy_unregister(void)
{
  assert(spi_register(&g_master0.master, 1) == 0);
  struct vfs_node *node = find_node("/dev/spi1");
  struct file first = open_device(node);
  struct file second = open_device(node);
  unsigned int calls = g_unregister_calls;
  assert(spi_unregister(&g_master0.master) == -EBUSY);
  assert(g_unregister_calls == calls && find_node("/dev/spi1") != NULL);
  close_device(node, &first);
  assert(spi_unregister(&g_master0.master) == -EBUSY);
  close_device(node, &second);
  assert(spi_unregister(&g_master0.master) == 0);
  assert(node->inode.i_private == NULL);
  struct file stale = { .f_oflags = O_RDWR, .f_inode = &node->inode };
  assert(node->ops->open(&stale) == -ENODEV);
  assert(stale.f_priv == NULL);
  assert_clean();

  struct inode foreign = { .i_private = &g_master0 };
  struct file bad = { .f_inode = &foreign };
  assert(spi_register(&g_master0.master, 2) == 0);
  node = find_node("/dev/spi2");
  assert(node->ops->open(NULL) == -ENODEV);
  assert(node->ops->close(NULL) == -ENODEV);
  assert(spi_register(&g_master1.master, 4) == 0);
  struct vfs_node *other = find_node("/dev/spi4");
  assert(other->ops->open(&bad) == -ENODEV);
  assert(spi_unregister(&g_master1.master) == 0);
  assert(spi_unregister(&g_master0.master) == 0);
  assert_clean();
}

static void open_and_close_failures(void)
{
  assert(spi_register(&g_master0.master, 2) == 0);
  struct vfs_node *node = find_node("/dev/spi2");
  struct file file = open_device(node);
  g_fail_mutex_lock = 1;
  struct file rejected = { .f_inode = &node->inode };
  assert(node->ops->open(&rejected) == -EIO);
  assert(rejected.f_priv == NULL);
  close_device(node, &file);
  assert(spi_unregister(&g_master0.master) == 0);
  assert_clean();

  assert(spi_register(&g_master0.master, 3) == 0);
  node = find_node("/dev/spi3");
  struct file failed = { .f_inode = &node->inode };
  g_fail_mutex_unlock = 1;
  assert(node->ops->open(&failed) == -EUCLEAN);
  assert(failed.f_priv == NULL);
  assert(node->ops->open(&failed) == -EUCLEAN);
  assert(spi_unregister(&g_master0.master) == 0);
  assert_clean();

  assert(spi_register(&g_master0.master, 4) == 0);
  node = find_node("/dev/spi4");
  file = open_device(node);
  g_fail_mutex_lock = 1;
  close_device(node, &file);
  struct file faulted = { .f_inode = &node->inode };
  assert(node->ops->open(&faulted) == -EUCLEAN);
  assert(spi_unregister(&g_master0.master) == 0);
  assert_clean();

  assert(spi_register(&g_master0.master, 5) == 0);
  node = find_node("/dev/spi5");
  file = open_device(node);
  g_fail_mutex_unlock = 1;
  close_device(node, &file);
  faulted.f_inode = &node->inode;
  assert(node->ops->open(&faulted) == -EUCLEAN);
  assert(spi_unregister(&g_master0.master) == 0);
  assert_clean();
}

static void transfer_validation_and_errors(void)
{
  uint8_t tx[4] = { 1, 2, 3, 4 };
  uint8_t rx[4] = { 0 };
  struct spi_trans_s transfers[17];
  memset(transfers, 0, sizeof(transfers));
  transfers[0] = (struct spi_trans_s)
    { .nwords = 2, .txbuffer = tx, .deselect = false };
  transfers[1] = (struct spi_trans_s)
    { .nwords = 3, .rxbuffer = rx, .deselect = true };
  struct spi_sequence_s sequence =
    {
      .dev = 0x12345678u,
      .mode = 3,
      .nbits = 8,
      .ntrans = 2,
      .frequency = 1000000u,
      .trans = transfers
    };

  mock_reset_state(&g_master0);
  assert(spi_register(&g_master0.master, 6) == 0);
  struct vfs_node *node = find_node("/dev/spi6");
  struct file file = open_device(node);
  assert(node->ops->ioctl(&file, 0x1234, 0) == -ENOTTY);
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER, 0) == -EINVAL);
  assert(g_master0.transfer_calls == 0);

  sequence.ntrans = 0;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EINVAL);
  sequence.ntrans = 17;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -E2BIG);
  sequence.ntrans = 1;
  sequence.trans = NULL;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EINVAL);
  sequence.trans = transfers;
  sequence.ntrans = 2;

  struct spi_sequence_s saved_sequence = sequence;
  struct spi_trans_s saved = transfers[0];
  struct spi_trans_s saved1 = transfers[1];
  sequence.mode = 4;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -ENOTSUP);
  sequence = saved_sequence;
  sequence.nbits = 7;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -ENOTSUP);
  sequence = saved_sequence;
  sequence.frequency = 0;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EINVAL);
  sequence = saved_sequence;
  sequence.trans = (struct spi_trans_s *)(uintptr_t)(UINTPTR_MAX - 4u);
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EOVERFLOW);
  sequence = saved_sequence;

  transfers[0].nwords = 0;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EINVAL);
  transfers[0] = saved;
  transfers[0].nwords = 65536;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -E2BIG);
  transfers[0] = saved;
  transfers[1].nwords = 40000;
  transfers[0].nwords = 30000;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -E2BIG);
  transfers[0] = saved;
  transfers[1] = saved1;
  transfers[0].delay = 1;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -ENOTSUP);
  transfers[0] = saved;
  transfers[1].delay = 1234u;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == 0);
  assert(g_master0.transfer_calls == 1 &&
         g_master0.seen_sequence == &sequence &&
         g_master0.seen_sequence->trans[1].delay == 1234u);
  transfers[1] = saved1;
  transfers[1].deselect = false;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -ENOTSUP);
  transfers[1].deselect = true;
  transfers[0].txbuffer = (const void *)(uintptr_t)(UINTPTR_MAX - 1u);
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EOVERFLOW);
  transfers[0] = saved;
  transfers[1].rxbuffer = (void *)(uintptr_t)(UINTPTR_MAX - 2u);
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EOVERFLOW);
  transfers[1] = saved1;
  transfers[0].txbuffer = &transfers[1];
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EINVAL);
  transfers[0] = saved;
  transfers[1].rxbuffer = &sequence;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EINVAL);
  transfers[1] = saved1;
#ifdef CONFIG_SPI_DELAY_CONTROL
  sequence.a = 1;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -ENOTSUP);
  sequence = saved_sequence;
#endif
#ifdef CONFIG_SPI_CMDDATA
  transfers[0].cmd = true;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -ENOTSUP);
  transfers[0] = saved;
#endif
#ifdef CONFIG_SPI_HWFEATURES
  transfers[0].hwfeat = 1;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -ENOTSUP);
  transfers[0] = saved;
#endif
  assert(g_master0.transfer_calls == 1);

  transfers[0] = (struct spi_trans_s)
    { .nwords = 4, .deselect = true };
  sequence.ntrans = 1;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == 0);
  assert(g_master0.transfer_calls == 2 &&
         g_master0.seen_sequence == &sequence);

  for (unsigned int i = 0; i < 16; i++)
    {
      transfers[i] = (struct spi_trans_s)
        { .nwords = 1, .txbuffer = tx, .deselect = i == 15u };
    }
  sequence.ntrans = 16;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == 0);
  assert(g_master0.transfer_calls == 3);

  transfers[0] = saved;
  transfers[1] = saved1;
  sequence = saved_sequence;
  g_master0.transfer_result = 5;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EIO);
  g_master0.transfer_result = -ENXIO;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -ENXIO);
  g_master0.transfer_result = 0;

  unsigned int calls = g_master0.transfer_calls;
  g_fail_mutex_lock = 1;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EIO);
  assert(g_master0.transfer_calls == calls);

  g_fail_mutex_unlock = 1;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EUCLEAN);
  calls = g_master0.transfer_calls;
  assert(node->ops->ioctl(&file, SPIIOC_TRANSFER,
                          (unsigned long)&sequence) == -EUCLEAN);
  assert(g_master0.transfer_calls == calls);
  close_device(node, &file);
  assert(spi_unregister(&g_master0.master) == 0);
  assert_clean();
}

struct ioctl_thread
{
  struct vfs_node *node;
  struct file *file;
  struct spi_sequence_s *sequence;
  int result;
};

static void *ioctl_thread(void *arg)
{
  struct ioctl_thread *thread = arg;
  thread->result = thread->node->ops->ioctl(
    thread->file, SPIIOC_TRANSFER, (unsigned long)thread->sequence);
  return NULL;
}

static void transfer_serialization(void)
{
  mock_reset_state(&g_master0);
  assert(spi_register(&g_master0.master, 7) == 0);
  struct vfs_node *node = find_node("/dev/spi7");
  struct file file = open_device(node);
  uint8_t byte = 0;
  struct spi_trans_s transfer =
    { .nwords = 1, .txbuffer = &byte, .deselect = true };
  struct spi_sequence_s sequence =
    {
      .dev = 1,
      .nbits = 8,
      .ntrans = 1,
      .frequency = 1000000,
      .trans = &transfer
    };
  g_master0.serialize = true;
  struct ioctl_thread first =
    { node, &file, &sequence, -1 };
  struct ioctl_thread second =
    { node, &file, &sequence, -1 };
  pthread_t first_thread;
  pthread_t second_thread;
  assert(pthread_create(&first_thread, NULL, ioctl_thread, &first) == 0);
  wait_serial_entered(&g_master0);
  assert(pthread_create(&second_thread, NULL, ioctl_thread, &second) == 0);
  for (unsigned int i = 0; i < 100000 &&
       atomic_load(&g_blocked_lockers) == 0; i++)
    {
      sched_yield();
    }
  assert(atomic_load(&g_blocked_lockers) == 1);
  assert(g_master0.transfer_calls == 1 &&
         g_master0.max_inside == 1);
  release_serial(&g_master0);
  assert(pthread_join(first_thread, NULL) == 0);
  assert(pthread_join(second_thread, NULL) == 0);
  assert(first.result == 0 && second.result == 0);
  assert(g_master0.transfer_calls == 2 &&
         g_master0.max_inside == 1 && g_master0.inside == 0);
  g_master0.serialize = false;
  close_device(node, &file);
  assert(spi_unregister(&g_master0.master) == 0);
  assert_clean();
}

static void unregister_failures_and_recovery(void)
{
  assert(spi_register(&g_master0.master, 10) == 0);
  struct vfs_node *node = find_node("/dev/spi10");
  node->crefs = 1;
  assert(spi_unregister(&g_master0.master) == 0);
  assert(node->inode.i_private == NULL);
  struct file stale = { .f_inode = &node->inode };
  assert(node->ops->open(&stale) == -ENODEV);
  node->crefs = 0;
  assert_clean();

  assert(spi_register(&g_master0.master, 11) == 0);
  g_fail_mutex_lock = 1;
  assert(spi_unregister(&g_master0.master) == -EIO);
  node = find_node("/dev/spi11");
  struct file faulted = { .f_inode = &node->inode };
  assert(node->ops->open(&faulted) == -EUCLEAN);
  assert(spi_unregister(&g_master0.master) == 0);
  assert_clean();

  assert(spi_register(&g_master0.master, 12) == 0);
  node = find_node("/dev/spi12");
  g_fail_mutex_unlock = 1;
  assert(spi_unregister(&g_master0.master) == -EUCLEAN);
  assert(find_node("/dev/spi12") == NULL);
  assert_clean();
}

static void vfs_failure_quarantine(void)
{
  assert(spi_register(&g_master0.master, 13) == 0);
  g_unregister_error = -EIO;
  assert(spi_unregister(&g_master0.master) == -EIO);
  struct vfs_node *node = find_node("/dev/spi13");
  assert(node != NULL && node->inode.i_private != NULL);
  struct file rejected = { .f_inode = &node->inode };
  assert(node->ops->open(&rejected) == -ENODEV);
  assert(spi_register(&g_master0.master, 14) == -EBUSY);
  assert(spi_register(&g_master1.master, 13) == -EEXIST);
  assert(spi_unregister(&g_master0.master) == -EUCLEAN);
  /* The VFS outcome is uncertain: retain and quarantine the object/path. */
  assert(g_live_allocations == 1);
  assert(named_nodes() == 1);
}

int main(void)
{
  mock_initialize(&g_master0);
  mock_initialize(&g_master1);

  registration_and_paths();
  open_close_and_busy_unregister();
  open_and_close_failures();
  transfer_validation_and_errors();
  transfer_serialization();
  unregister_failures_and_recovery();
  vfs_failure_quarantine();

  assert(g_total_allocations == g_total_frees + 1);
  puts("spi_dev: all checks passed");
  return 0;
}
