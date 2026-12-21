/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/libs/spinlock.h"
#include "bsp/arm64/raspi4b/src/raspi4b_i2c_device.h"

struct vfs_node
{
  bool named;
  char path[32];
  const struct file_operations *ops;
  void *priv;
  struct inode inode;
};

static struct vfs_node g_nodes[8];
static unsigned int g_node_count;
static int g_register_error;
static int g_unregister_error;
static unsigned int g_register_calls;
static unsigned int g_unregister_calls;
static unsigned int g_live_allocations;
static unsigned int g_total_allocations;
static unsigned int g_total_frees;
static int g_fail_mutex_unlock;
static unsigned int g_bus_init_calls;
static unsigned int g_bus_close_calls;
static unsigned int g_bus_recover_calls;
static unsigned int g_transfer_calls;
static int g_bus_init_result;
static int g_bus_close_result;
static int g_bus_recover_result;
static int g_transfer_result;
static bool g_bus_retain_on_init;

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

int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv)
{
  assert(mode == 0666 && path != NULL && ops != NULL);
  g_register_calls++;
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
  assert(g_node_count < sizeof(g_nodes) / sizeof(g_nodes[0]));
  struct vfs_node *node = &g_nodes[g_node_count++];
  memset(node, 0, sizeof(*node));
  node->named = true;
  strcpy(node->path, path);
  node->ops = ops;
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
  if (node->ops->unlink != NULL)
    {
      assert(node->ops->unlink(&node->inode) == 0);
    }
  node->named = false;
  return 0;
}

irqstate_t spin_lock_irqsave(volatile spinlock_t *lock)
{
  assert(pthread_mutex_lock((spinlock_t *)lock) == 0);
  return 0;
}

void spin_unlock_irqrestore(volatile spinlock_t *lock, irqstate_t flags)
{
  (void)flags;
  assert(pthread_mutex_unlock((spinlock_t *)lock) == 0);
}

int nxmutex_init(mutex_t *mutex)
{
  assert(pthread_mutex_init(&mutex->mutex, NULL) == 0);
  mutex->initialized = true;
  return 0;
}

int nxmutex_lock(mutex_t *mutex)
{
  assert(mutex->initialized);
  assert(pthread_mutex_lock(&mutex->mutex) == 0);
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
  assert(pthread_mutex_unlock(&mutex->mutex) == 0);
  return 0;
}

int nxmutex_destroy(mutex_t *mutex)
{
  assert(mutex->initialized);
  int ret = pthread_mutex_destroy(&mutex->mutex);
  if (ret == EBUSY)
    {
      assert(pthread_mutex_unlock(&mutex->mutex) == 0);
      ret = pthread_mutex_destroy(&mutex->mutex);
    }
  assert(ret == 0);
  mutex->initialized = false;
  return 0;
}

void *kmm_zalloc(size_t size)
{
  assert(size > 0 && size <= 65535);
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

static int fake_transfer(struct i2c_master_s *master,
                         struct i2c_msg_s *messages, int count)
{
  struct raspi4b_i2c_bus_s *bus = (struct raspi4b_i2c_bus_s *)master;
  assert(bus->identity == bus && bus->ready && messages != NULL && count == 1);
  g_transfer_calls++;
  return g_transfer_result;
}

static const struct i2c_ops_s g_fake_ops =
{
  .transfer = fake_transfer,
};

int raspi4b_i2c_bus_initialize(struct raspi4b_i2c_bus_s *bus,
                               const struct raspi4b_i2c_bus_config_s *config)
{
  assert(bus != NULL && config != NULL);
  g_bus_init_calls++;
  memset(bus, 0, sizeof(*bus));
  if (g_bus_init_result != 0)
    {
      if (g_bus_retain_on_init)
        {
          bus->identity = bus;
          bus->fault = true;
        }
      return g_bus_init_result;
    }
  bus->identity = bus;
  bus->resources.bus = config->bus;
  bus->resources.frequency = 400000u;
  bus->device.ops = &g_fake_ops;
  bus->ready = true;
  return 0;
}

int raspi4b_i2c_bus_close(struct raspi4b_i2c_bus_s *bus)
{
  g_bus_close_calls++;
  if (bus == NULL || bus->identity != bus)
    {
      return -ENODEV;
    }
  if (g_bus_close_result != 0)
    {
      bus->fault = true;
      return g_bus_close_result;
    }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

int raspi4b_i2c_bus_recover_close(struct raspi4b_i2c_bus_s *bus)
{
  g_bus_recover_calls++;
  if (bus == NULL || bus->identity != bus)
    {
      return -ENODEV;
    }
  if (g_bus_recover_result != 0)
    {
      bus->fault = true;
      return g_bus_recover_result;
    }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

static void reset_model(void)
{
  assert(g_live_allocations == 0);
  assert(find_node("/dev/i2c3") == NULL && find_node("/dev/i2c4") == NULL &&
         find_node("/dev/i2c5") == NULL);
  g_node_count = 0;
  g_register_error = 0;
  g_unregister_error = 0;
  g_register_calls = 0;
  g_unregister_calls = 0;
  g_fail_mutex_unlock = 0;
  g_bus_init_calls = 0;
  g_bus_close_calls = 0;
  g_bus_recover_calls = 0;
  g_transfer_calls = 0;
  g_bus_init_result = 0;
  g_bus_close_result = 0;
  g_bus_recover_result = 0;
  g_transfer_result = 0;
  g_bus_retain_on_init = false;
}

static struct file open_node(struct vfs_node *node)
{
  struct file file = { .f_oflags = O_RDWR, .f_inode = &node->inode };
  assert(node->ops->open(&file) == 0);
  return file;
}

static void close_node(struct vfs_node *node, struct file *file)
{
  assert(node->ops->close(file) == 0);
}

static void validation_and_normal_lifecycle(void)
{
  reset_model();
  struct raspi4b_i2c_device_s device;
  struct raspi4b_i2c_bus_config_s config;
  memset(&device, 0, sizeof(device));
  memset(&config, 0, sizeof(config));
  config.bus = 3;

  assert(raspi4b_i2c_device_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_i2c_device_initialize(&device, NULL) == -EINVAL);
  config.bus = 100;
  assert(raspi4b_i2c_device_initialize(&device, &config) == -EINVAL);
  assert(g_bus_init_calls == 0 && g_register_calls == 0);
  config.bus = 3;
  assert(raspi4b_i2c_device_initialize(&device, &config) == 0);
  assert(device.ready && device.registered && device.bus_number == 3);
  assert(g_bus_init_calls == 1 && g_register_calls == 1);
  struct vfs_node *node = find_node("/dev/i2c3");
  assert(node != NULL && node->inode.i_private == node->priv);
  assert(raspi4b_i2c_device_initialize(&device, &config) == -EBUSY);
  assert(g_bus_init_calls == 1);

  struct file file = open_node(node);
  uint8_t byte = 0x5a;
  struct i2c_msg_s message =
    { .addr = 0x50, .buffer = &byte, .length = 1 };
  struct i2c_transfer_s transfer = { &message, 1 };
  assert(node->ops->ioctl(&file, I2CIOC_TRANSFER,
                          (unsigned long)&transfer) == 0);
  assert(g_transfer_calls == 1);
  assert(raspi4b_i2c_device_close(&device) == -EBUSY);
  assert(device.ready && device.registered && g_bus_close_calls == 0);
  close_node(node, &file);
  assert(raspi4b_i2c_device_close(&device) == 0);
  assert(!device.ready && !device.registered && device.bus.identity == NULL);
  assert(g_bus_close_calls == 1 && find_node("/dev/i2c3") == NULL);
  assert(raspi4b_i2c_device_close(&device) == -ENODEV);
  assert(g_live_allocations == 0);
}

static void initialization_failures(void)
{
  reset_model();
  struct raspi4b_i2c_device_s device;
  struct raspi4b_i2c_bus_config_s config;
  memset(&device, 0, sizeof(device));
  memset(&config, 0, sizeof(config));
  config.bus = 4;

  g_bus_init_result = -ERANGE;
  assert(raspi4b_i2c_device_initialize(&device, &config) == -ERANGE);
  assert(!device.ready && device.bus.identity == NULL && g_register_calls == 0);
  assert(g_bus_close_calls == 0);

  reset_model();
  g_bus_init_result = -EUCLEAN;
  g_bus_retain_on_init = true;
  assert(raspi4b_i2c_device_initialize(&device, &config) == -EUCLEAN);
  assert(device.ready && !device.registered && device.bus.identity != NULL);
  assert(raspi4b_i2c_device_recover_close(&device) == 0);
  assert(!device.ready && g_bus_recover_calls == 1);

  reset_model();
  g_register_error = -ENOMEM;
  assert(raspi4b_i2c_device_initialize(&device, &config) == -ENOMEM);
  assert(!device.ready && device.bus.identity == NULL);
  assert(g_bus_close_calls == 1 && g_live_allocations == 0);

  reset_model();
  g_register_error = -EIO;
  g_bus_close_result = -EUCLEAN;
  assert(raspi4b_i2c_device_initialize(&device, &config) == -EUCLEAN);
  assert(device.ready && !device.registered && device.bus.identity != NULL);
  assert(raspi4b_i2c_device_recover_close(&device) == 0);
  assert(g_bus_recover_calls == 1 && g_live_allocations == 0);
}

static void close_failures_and_recovery(void)
{
  reset_model();
  struct raspi4b_i2c_device_s device;
  struct raspi4b_i2c_bus_config_s config;
  memset(&device, 0, sizeof(device));
  memset(&config, 0, sizeof(config));
  config.bus = 5;
  g_bus_close_result = -EUCLEAN;
  assert(raspi4b_i2c_device_initialize(&device, &config) == 0);
  assert(raspi4b_i2c_device_close(&device) == -EUCLEAN);
  assert(device.ready && !device.registered && device.bus.identity != NULL);
  assert(find_node("/dev/i2c5") == NULL && g_bus_close_calls == 1);
  assert(raspi4b_i2c_device_recover_close(&device) == 0);
  assert(g_bus_recover_calls == 1 && !device.ready);

  reset_model();
  assert(raspi4b_i2c_device_initialize(&device, &config) == 0);
  struct vfs_node *node = find_node("/dev/i2c5");
  struct file file = open_node(node);
  assert(raspi4b_i2c_device_recover_close(&device) == -EBUSY);
  assert(device.registered && g_bus_recover_calls == 0);
  close_node(node, &file);
  assert(raspi4b_i2c_device_recover_close(&device) == 0);
  assert(find_node("/dev/i2c5") == NULL && g_bus_recover_calls == 1);
  assert(g_live_allocations == 0);

  reset_model();
  assert(raspi4b_i2c_device_initialize(&device, &config) == 0);
  g_fail_mutex_unlock = 1;
  assert(raspi4b_i2c_device_close(&device) == -EUCLEAN);
  assert(device.ready && device.registered && device.bus.identity != NULL);
  assert(find_node("/dev/i2c5") == NULL && g_bus_close_calls == 0);
  assert(raspi4b_i2c_device_close(&device) == 0);
  assert(!device.ready && device.bus.identity == NULL);
  assert(g_bus_close_calls == 1 && g_live_allocations == 0);
}

int main(void)
{
  validation_and_normal_lifecycle();
  initialization_failures();
  close_failures_and_recovery();
  assert(g_total_allocations == g_total_frees);
  puts("Raspberry Pi I2C BSP device wrapper tests passed.");
  return 0;
}
