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
#include "sinxos/libs/i2c/i2c_master.h"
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
  struct i2c_master_s master;
  int transfer_result;
  int reset_result;
  unsigned int transfer_calls;
  unsigned int reset_calls;
  unsigned int seen_count;
  struct i2c_msg_s *seen_msgs;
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

static int mock_transfer(struct i2c_master_s *master,
                         struct i2c_msg_s *msgs, int count)
{
  struct mock_master *model = (struct mock_master *)master;
  model->transfer_calls++;
  model->seen_msgs = msgs;
  model->seen_count = (unsigned int)count;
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

#ifdef CONFIG_I2C_RESET
static int mock_reset(struct i2c_master_s *master)
{
  struct mock_master *model = (struct mock_master *)master;
  model->reset_calls++;
  return model->reset_result;
}
#endif

static const struct i2c_ops_s g_ops =
{
  .transfer = mock_transfer,
#ifdef CONFIG_I2C_RESET
  .reset = mock_reset,
#endif
};

#ifdef CONFIG_I2C_RESET
static const struct i2c_ops_s g_no_reset_ops =
{
  .transfer = mock_transfer,
};
#endif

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
  model->reset_result = 0;
  model->transfer_calls = 0;
  model->reset_calls = 0;
  model->seen_count = 0;
  model->seen_msgs = NULL;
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
  struct i2c_master_s empty = {0};
  struct i2c_ops_s no_transfer = {0};
  empty.ops = &no_transfer;

  assert(i2c_register(NULL, 0) == -EINVAL);
  assert(i2c_register(&empty, 0) == -EINVAL);
  assert(i2c_register(&g_master0.master, -1) == -EINVAL);
  assert(i2c_register(&g_master0.master, 100) == -EINVAL);
  assert(named_nodes() == 0 && g_live_allocations == 0);

  g_fail_allocation = 1;
  assert(i2c_register(&g_master0.master, 0) == -ENOMEM);
  g_fail_mutex_init = 1;
  assert(i2c_register(&g_master0.master, 0) == -EIO);
  assert(named_nodes() == 0 && g_live_allocations == 0);

  assert(i2c_register(&g_master0.master, 0) == 0);
  struct vfs_node *node = find_node("/dev/i2c0");
  assert(node != NULL && node->mode == 0666 &&
         node->inode.i_private == node->priv &&
         node->ops->open != NULL && node->ops->close != NULL &&
         node->ops->ioctl != NULL && node->ops->unlink != NULL);
  assert(i2c_register(&g_master0.master, 1) == -EBUSY);
  assert(i2c_register(&g_master1.master, 0) == -EEXIST);
  assert(i2c_unregister(NULL) == -EINVAL);
  assert(i2c_unregister(&g_master1.master) == -ENOENT);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert(find_node("/dev/i2c0") == NULL && node->inode.i_private == NULL);
  assert(i2c_unregister(&g_master0.master) == -ENOENT);
  assert_clean();

  assert(i2c_register(&g_master0.master, 9) == 0);
  assert(i2c_register(&g_master1.master, 99) == 0);
  assert(find_node("/dev/i2c9") != NULL);
  assert(find_node("/dev/i2c99") != NULL);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert(i2c_unregister(&g_master1.master) == 0);
  assert_clean();

  g_register_error = -EIO;
  assert(i2c_register(&g_master0.master, 3) == -EIO);
  assert(named_nodes() == 0 && g_live_allocations == 0);
  g_register_error = 7;
  assert(i2c_register(&g_master0.master, 3) == -EIO);
  assert(named_nodes() == 0 && g_live_allocations == 0);
  assert(i2c_register(&g_master0.master, 3) == 0);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert_clean();
}

static void open_close_and_busy_unregister(void)
{
  assert(i2c_register(&g_master0.master, 1) == 0);
  struct vfs_node *node = find_node("/dev/i2c1");
  struct file first = open_device(node);
  struct file second = open_device(node);
  unsigned int calls = g_unregister_calls;
  assert(i2c_unregister(&g_master0.master) == -EBUSY);
  assert(g_unregister_calls == calls && find_node("/dev/i2c1") != NULL);
  close_device(node, &first);
  assert(i2c_unregister(&g_master0.master) == -EBUSY);
  close_device(node, &second);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert(node->inode.i_private == NULL);
  struct file stale = { .f_oflags = O_RDWR, .f_inode = &node->inode };
  assert(node->ops->open(&stale) == -ENODEV);
  assert(stale.f_priv == NULL);
  assert_clean();

  struct inode foreign = { .i_private = &g_master0 };
  struct file bad = { .f_inode = &foreign };
  assert(i2c_register(&g_master0.master, 2) == 0);
  node = find_node("/dev/i2c2");
  assert(node->ops->open(NULL) == -ENODEV);
  assert(node->ops->close(NULL) == -ENODEV);
  assert(i2c_register(&g_master1.master, 4) == 0);
  struct vfs_node *other = find_node("/dev/i2c4");
  assert(other->ops->open(&bad) == -ENODEV);
  assert(i2c_unregister(&g_master1.master) == 0);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert_clean();
}

static void open_and_close_failures(void)
{
  assert(i2c_register(&g_master0.master, 2) == 0);
  struct vfs_node *node = find_node("/dev/i2c2");
  struct file file = open_device(node);
  g_fail_mutex_lock = 1;
  struct file rejected = { .f_inode = &node->inode };
  assert(node->ops->open(&rejected) == -EIO);
  assert(rejected.f_priv == NULL);
  close_device(node, &file);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert_clean();

  assert(i2c_register(&g_master0.master, 3) == 0);
  node = find_node("/dev/i2c3");
  struct file failed = { .f_inode = &node->inode };
  g_fail_mutex_unlock = 1;
  assert(node->ops->open(&failed) == -EUCLEAN);
  assert(failed.f_priv == NULL);
  assert(node->ops->open(&failed) == -EUCLEAN);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert_clean();

  assert(i2c_register(&g_master0.master, 4) == 0);
  node = find_node("/dev/i2c4");
  file = open_device(node);
  g_fail_mutex_lock = 1;
  close_device(node, &file);
  struct file faulted = { .f_inode = &node->inode };
  assert(node->ops->open(&faulted) == -EUCLEAN);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert_clean();

  assert(i2c_register(&g_master0.master, 5) == 0);
  node = find_node("/dev/i2c5");
  file = open_device(node);
  g_fail_mutex_unlock = 1;
  close_device(node, &file);
  faulted.f_inode = &node->inode;
  assert(node->ops->open(&faulted) == -EUCLEAN);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert_clean();
}

static void transfer_validation_and_errors(void)
{
  uint8_t tx[4] = { 1, 2, 3, 4 };
  uint8_t rx[4] = { 0 };
  struct i2c_msg_s messages[17];
  memset(messages, 0, sizeof(messages));
  messages[0] = (struct i2c_msg_s)
    { .addr = 0x50, .flags = 0, .buffer = tx, .length = 2 };
  messages[1] = (struct i2c_msg_s)
    { .addr = 0x50, .flags = I2C_M_READ, .buffer = rx, .length = 3 };
  struct i2c_transfer_s transfer = { messages, 2 };

  mock_reset_state(&g_master0);
  assert(i2c_register(&g_master0.master, 6) == 0);
  struct vfs_node *node = find_node("/dev/i2c6");
  struct file file = open_device(node);
  assert(node->ops->ioctl(&file, 0x1234, 0) == -ENOTTY);
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER, 0) == -EINVAL);
  assert(g_master0.transfer_calls == 0);

  transfer.msgc = 0;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -EINVAL);
  transfer.msgc = 17;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -E2BIG);
  transfer.msgc = 1;
  transfer.msgv = NULL;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -EINVAL);
  transfer.msgv = messages;

  struct i2c_msg_s saved = messages[0];
  messages[0].length = -1;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -EINVAL);
  messages[0] = saved;
  messages[0].length = 65536;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -EINVAL);
  messages[0] = saved;
  messages[0].buffer = NULL;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -EINVAL);
  messages[0] = saved;
  messages[0].flags = 0x0004;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -EINVAL);
  assert(g_master0.transfer_calls == 0);

  messages[0] = (struct i2c_msg_s)
    {
      .addr = 0x3ff,
      .flags = I2C_M_READ | I2C_M_TEN | I2C_M_NOSTOP | I2C_M_NOSTART,
      .buffer = NULL,
      .length = 0
    };
  transfer.msgc = 1;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == 0);
  assert(g_master0.transfer_calls == 1 && g_master0.seen_count == 1);

  for (unsigned int i = 0; i < 16; i++)
    {
      messages[i] = (struct i2c_msg_s)
        { .addr = 0x20, .buffer = tx, .length = 1 };
    }
  transfer.msgc = 16;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == 0);
  assert(g_master0.transfer_calls == 2 && g_master0.seen_count == 16);

  messages[0] = saved;
  messages[1] = (struct i2c_msg_s)
    { .addr = 0x50, .flags = I2C_M_READ, .buffer = rx, .length = 3 };
  transfer.msgc = 2;
  g_master0.transfer_result = 2;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == 0);
  g_master0.transfer_result = -ENXIO;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -ENXIO);
  g_master0.transfer_result = 0;

  unsigned int calls = g_master0.transfer_calls;
  g_fail_mutex_lock = 1;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -EIO);
  assert(g_master0.transfer_calls == calls);

  g_fail_mutex_unlock = 1;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -EUCLEAN);
  calls = g_master0.transfer_calls;
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == -EUCLEAN);
  assert(g_master0.transfer_calls == calls);
  close_device(node, &file);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert_clean();
}

struct ioctl_thread
{
  struct vfs_node *node;
  struct file *file;
  struct i2c_transfer_s *transfer;
  int result;
};

static void *ioctl_thread(void *arg)
{
  struct ioctl_thread *thread = arg;
  thread->result = thread->node->ops->ioctl(
    thread->file, I2CIOC_TRANSFER, (unsigned long)thread->transfer);
  return NULL;
}

static void transfer_serialization(void)
{
  mock_reset_state(&g_master0);
  assert(i2c_register(&g_master0.master, 7) == 0);
  struct vfs_node *node = find_node("/dev/i2c7");
  struct file file = open_device(node);
  struct i2c_msg_s message = { .addr = 0x50, .length = 0 };
  struct i2c_transfer_s transfer = { &message, 1 };
  g_master0.serialize = true;
  struct ioctl_thread first =
    { node, &file, &transfer, -1 };
  struct ioctl_thread second =
    { node, &file, &transfer, -1 };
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
  assert(i2c_unregister(&g_master0.master) == 0);
  assert_clean();
}

static void reset_ioctl(void)
{
  mock_reset_state(&g_master0);
  assert(i2c_register(&g_master0.master, 8) == 0);
  struct vfs_node *node = find_node("/dev/i2c8");
  struct file file = open_device(node);
#ifndef CONFIG_I2C_RESET
  assert(node->ops->ioctl(&file, I2CIOC_RESET, 0) == -ENOTTY);
  assert(g_master0.reset_calls == 0);
#else
  assert(node->ops->ioctl(&file, I2CIOC_RESET, 1) == -EINVAL);
  assert(node->ops->ioctl(&file, I2CIOC_RESET, 0) == 0);
  assert(g_master0.reset_calls == 1);
  g_master0.reset_result = 5;
  assert(node->ops->ioctl(&file, I2CIOC_RESET, 0) == -EIO);
  g_master0.reset_result = -EIO;
  assert(node->ops->ioctl(&file, I2CIOC_RESET, 0) == -EIO);
  g_master0.reset_result = 0;
  g_fail_mutex_lock = 1;
  assert(node->ops->ioctl(&file, I2CIOC_RESET, 0) == -EIO);

  g_master0.master.ops = &g_no_reset_ops;
  assert(node->ops->ioctl(&file, I2CIOC_RESET, 0) == -ENOTSUP);
  g_master0.master.ops = &g_ops;
  g_fail_mutex_unlock = 1;
  assert(node->ops->ioctl(&file, I2CIOC_RESET, 0) == -EUCLEAN);
  assert(node->ops->ioctl(&file, I2CIOC_RESET, 0) == -EUCLEAN);
#endif
  close_device(node, &file);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert_clean();
}

static void unregister_failures_and_recovery(void)
{
  assert(i2c_register(&g_master0.master, 10) == 0);
  struct vfs_node *node = find_node("/dev/i2c10");
  node->crefs = 1;
  assert(i2c_unregister(&g_master0.master) == 0);
  assert(node->inode.i_private == NULL);
  struct file stale = { .f_inode = &node->inode };
  assert(node->ops->open(&stale) == -ENODEV);
  node->crefs = 0;
  assert_clean();

  assert(i2c_register(&g_master0.master, 11) == 0);
  g_fail_mutex_lock = 1;
  assert(i2c_unregister(&g_master0.master) == -EIO);
  node = find_node("/dev/i2c11");
  struct file faulted = { .f_inode = &node->inode };
  assert(node->ops->open(&faulted) == -EUCLEAN);
  assert(i2c_unregister(&g_master0.master) == 0);
  assert_clean();

  assert(i2c_register(&g_master0.master, 12) == 0);
  node = find_node("/dev/i2c12");
  g_fail_mutex_unlock = 1;
  assert(i2c_unregister(&g_master0.master) == -EUCLEAN);
  assert(find_node("/dev/i2c12") == NULL);
  assert_clean();
}

static void vfs_failure_quarantine(void)
{
  assert(i2c_register(&g_master0.master, 13) == 0);
  g_unregister_error = -EIO;
  assert(i2c_unregister(&g_master0.master) == -EIO);
  struct vfs_node *node = find_node("/dev/i2c13");
  assert(node != NULL && node->inode.i_private != NULL);
  struct file rejected = { .f_inode = &node->inode };
  assert(node->ops->open(&rejected) == -ENODEV);
  assert(i2c_register(&g_master0.master, 14) == -EBUSY);
  assert(i2c_register(&g_master1.master, 13) == -EEXIST);
  assert(i2c_unregister(&g_master0.master) == -EUCLEAN);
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
  reset_ioctl();
  unregister_failures_and_recovery();
  vfs_failure_quarantine();

  assert(g_total_allocations == g_total_frees + 1);
  printf("i2c_dev: all checks passed%s\n",
#ifdef CONFIG_I2C_RESET
         " (reset enabled)"
#else
         " (reset disabled)"
#endif
  );
  return 0;
}
