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
#include "bsp/arm64/raspi4b/src/raspi4b_i2c_node.h"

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
static unsigned int g_board_init_calls;
static unsigned int g_board_close_calls;
static unsigned int g_board_recover_calls;
static int g_board_init_result;
static int g_board_close_result;
static int g_board_recover_result;
static bool g_board_retain_on_init;
static unsigned int g_board_last_bus;
static unsigned int g_board_last_channel;
static bool g_board_last_muxed;
static char g_board_log[16];
static size_t g_board_log_size;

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
  if (g_board_log_size + 1 < sizeof(g_board_log))
    {
      g_board_log[g_board_log_size++] = 'U';
      g_board_log[g_board_log_size] = 0;
    }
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

static int board_initialize_common(
  struct raspi4b_i2c_board_s *board, unsigned int bus, bool muxed,
  unsigned int channel, uint32_t parent_minimum_hz,
  uint32_t parent_maximum_hz)
{
  assert(parent_minimum_hz == 250000000u &&
         parent_maximum_hz == 500000000u);
  g_board_init_calls++;
  g_board_last_bus = bus;
  g_board_last_channel = channel;
  g_board_last_muxed = muxed;
  memset(board, 0, sizeof(*board));
  if (g_board_init_result != 0)
    {
      if (g_board_retain_on_init)
        {
          board->identity = board;
          board->fault = true;
        }
      return g_board_init_result;
    }
  board->identity = board;
  board->ready = true;
  board->bus_number = bus;
  board->resources.bus = bus;
  board->resources.mux_node = muxed ? 0x55 : -1;
  board->resources.mux_channel = channel;
  board->resources.frequency = 400000u;
  board->clock.minimum_hz = parent_minimum_hz;
  board->clock.maximum_hz = parent_maximum_hz;
  board->bus.identity = &board->bus;
  board->bus.ready = true;
  board->bus.device.ops = &g_fake_ops;
  return 0;
}

int raspi4b_i2c_board_initialize_board(
  struct raspi4b_i2c_board_s *board, unsigned int bus,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz)
{
  assert(board != NULL && bus <= 6u);
  return board_initialize_common(board, bus, false, 0, parent_minimum_hz,
                                 parent_maximum_hz);
}

int raspi4b_i2c_board_initialize_mux(
  struct raspi4b_i2c_board_s *board, unsigned int channel,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz)
{
  assert(board != NULL && channel <= 1u);
  return board_initialize_common(board, 0u, true, channel,
                                 parent_minimum_hz, parent_maximum_hz);
}

int raspi4b_i2c_board_close(struct raspi4b_i2c_board_s *board)
{
  if (g_board_log_size + 1 < sizeof(g_board_log))
    {
      g_board_log[g_board_log_size++] = 'B';
      g_board_log[g_board_log_size] = 0;
    }
  g_board_close_calls++;
  if (board == NULL || board->identity != board) return -ENODEV;
  if (g_board_close_result != 0)
    {
      board->last_error = g_board_close_result;
      board->fault = g_board_close_result < 0;
      return g_board_close_result;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int raspi4b_i2c_board_recover_close(struct raspi4b_i2c_board_s *board)
{
  if (g_board_log_size + 1 < sizeof(g_board_log))
    {
      g_board_log[g_board_log_size++] = 'R';
      g_board_log[g_board_log_size] = 0;
    }
  g_board_recover_calls++;
  if (board == NULL || board->identity != board) return -ENODEV;
  if (g_board_recover_result != 0)
    {
      board->last_error = g_board_recover_result;
      board->fault = g_board_recover_result < 0;
      return g_board_recover_result;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int raspi4b_i2c_board_status(
  const struct raspi4b_i2c_board_s *board,
  struct raspi4b_i2c_board_status_s *status)
{
  if (status == NULL) return -EINVAL;
  if (board == NULL || board->identity != board) return -ENODEV;
  memset(status, 0, sizeof(*status));
  status->bus = board->bus_number;
  status->parent_minimum_hz = board->clock.minimum_hz;
  status->parent_maximum_hz = board->clock.maximum_hz;
  status->ready = board->ready;
  status->open = true;
  status->fault = board->fault;
  status->last_error = board->last_error;
  status->muxed = board->resources.mux_node >= 0;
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
  g_board_init_calls = 0;
  g_board_close_calls = 0;
  g_board_recover_calls = 0;
  g_board_init_result = 0;
  g_board_close_result = 0;
  g_board_recover_result = 0;
  g_board_retain_on_init = false;
  g_board_last_bus = 0;
  g_board_last_channel = 0;
  g_board_last_muxed = false;
  memset(g_board_log, 0, sizeof(g_board_log));
  g_board_log_size = 0;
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

static void node_lifecycle(void)
{
  reset_model();
  struct raspi4b_i2c_node_s node;
  struct raspi4b_i2c_board_status_s status;
  bool registered = false;
  memset(&node, 0, sizeof(node));

  assert(raspi4b_i2c_node_initialize(NULL, 3u, 250000000u,
                                     500000000u) == -EINVAL);
  assert(raspi4b_i2c_node_initialize(&node, 7u, 250000000u,
                                     500000000u) == -EINVAL);
  assert(raspi4b_i2c_node_initialize(&node, 3u, 0u,
                                     500000000u) == -EINVAL);
  assert(raspi4b_i2c_node_initialize(&node, 3u, 500000001u,
                                     500000000u) == -EINVAL);
  assert(raspi4b_i2c_node_status(NULL, &status, &registered) == -ENODEV);
  assert(raspi4b_i2c_node_status(&node, NULL, &registered) == -EINVAL);
  assert(raspi4b_i2c_node_status(&node, &status, NULL) == -EINVAL);
  assert(g_board_init_calls == 0 && g_register_calls == 0);
  assert(raspi4b_i2c_node_initialize(&node, 3u, 250000000u,
                                     500000000u) == 0);
  assert(node.ready && node.registered && node.board.identity == &node.board);
  assert(raspi4b_i2c_node_status(&node, &status, &registered) == 0 &&
         status.bus == 3u && registered && status.parent_minimum_hz ==
           250000000u && status.parent_maximum_hz == 500000000u);
  assert(raspi4b_i2c_node_initialize(&node, 3u, 250000000u,
                                     500000000u) == -EBUSY);
  struct vfs_node *vfs = find_node("/dev/i2c3");
  assert(vfs != NULL && vfs->priv != NULL);
  struct file file = open_node(vfs);
  uint8_t value = 0x5a;
  struct i2c_msg_s message =
    { .addr = 0x50, .buffer = &value, .length = 1 };
  struct i2c_transfer_s transfer = { &message, 1 };
  assert(vfs->ops->ioctl(&file, I2CIOC_TRANSFER,
                         (unsigned long)&transfer) == 0 &&
         g_transfer_calls == 1);
  assert(raspi4b_i2c_node_close(&node) == -EBUSY && node.registered &&
         g_board_close_calls == 0);
  close_node(vfs, &file);
  assert(raspi4b_i2c_node_close(&node) == 0 && node.identity == NULL);
  assert(g_unregister_calls == 1 && g_board_close_calls == 1 &&
         strcmp(g_board_log, "UB") == 0 && find_node("/dev/i2c3") == NULL);
  assert(raspi4b_i2c_node_close(&node) == -ENODEV);
}

static void node_failures(void)
{
  reset_model();
  struct raspi4b_i2c_node_s node;
  memset(&node, 0, sizeof(node));
  g_board_init_result = -ERANGE;
  assert(raspi4b_i2c_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -ERANGE);
  assert(node.identity == NULL && g_register_calls == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_board_init_result = 1;
  assert(raspi4b_i2c_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -EIO);
  assert(node.identity == NULL && g_register_calls == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_board_init_result = -EUCLEAN;
  g_board_retain_on_init = true;
  assert(raspi4b_i2c_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -EUCLEAN);
  assert(node.identity == &node && node.ready && node.fault &&
         !node.registered);
  assert(raspi4b_i2c_node_recover_close(&node) == 0 &&
         node.identity == NULL && g_board_recover_calls == 1 &&
         strcmp(g_board_log, "R") == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_register_error = -ENOMEM;
  assert(raspi4b_i2c_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -ENOMEM);
  assert(node.identity == NULL && g_board_close_calls == 1 &&
         strcmp(g_board_log, "B") == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_register_error = 1;
  assert(raspi4b_i2c_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -EIO);
  assert(node.identity == NULL && g_board_close_calls == 1);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_register_error = -ENOMEM;
  g_board_close_result = -EIO;
  assert(raspi4b_i2c_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -EUCLEAN);
  assert(node.ready && node.fault && node.board.identity == &node.board);
  assert(raspi4b_i2c_node_recover_close(&node) == 0 &&
         node.identity == NULL && g_board_recover_calls == 1);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_board_close_result = -EIO;
  assert(raspi4b_i2c_node_initialize(&node, 5u, 250000000u,
                                     500000000u) == 0);
  assert(raspi4b_i2c_node_close(&node) == -EIO && node.ready &&
         node.fault && !node.registered);
  assert(strcmp(g_board_log, "UB") == 0);
  assert(raspi4b_i2c_node_recover_close(&node) == 0 &&
         node.identity == NULL && g_board_recover_calls == 1 &&
         strcmp(g_board_log, "UBR") == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_board_close_result = -EIO;
  assert(raspi4b_i2c_node_initialize(&node, 6u, 250000000u,
                                     500000000u) == 0);
  assert(raspi4b_i2c_node_close(&node) == -EIO);
  g_board_recover_result = -ENOMEM;
  assert(raspi4b_i2c_node_recover_close(&node) == -ENOMEM &&
         node.identity == &node && node.fault);
  g_board_recover_result = 0;
  assert(raspi4b_i2c_node_recover_close(&node) == 0 &&
         node.identity == NULL && g_board_recover_calls == 2);

  reset_model();
  memset(&node, 0, sizeof(node));
  assert(raspi4b_i2c_node_initialize(&node, 6u, 250000000u,
                                     500000000u) == 0);
  node.board.fault = true;
  assert(raspi4b_i2c_node_recover_close(&node) == 0 &&
         node.identity == NULL && g_unregister_calls == 1 &&
         g_board_recover_calls == 1 && strcmp(g_board_log, "UR") == 0);
}

static void node_mux_lifecycle(void)
{
  reset_model();
  struct raspi4b_i2c_node_s node;
  struct raspi4b_i2c_board_status_s status;
  bool registered = false;
  memset(&node, 0, sizeof(node));
  assert(raspi4b_i2c_node_initialize_mux(NULL, 0u, 250000000u,
                                         500000000u) == -EINVAL);
  assert(raspi4b_i2c_node_initialize_mux(&node, 2u, 250000000u,
                                         500000000u) == -EINVAL);
  assert(raspi4b_i2c_node_initialize_mux(&node, 0u, 0u,
                                         500000000u) == -EINVAL);
  assert(g_board_init_calls == 0 && g_register_calls == 0);

  assert(raspi4b_i2c_node_initialize_mux(&node, 0u, 250000000u,
                                         500000000u) == 0);
  assert(node.bus == 0 && node.muxed && node.mux_channel == 0 &&
         node.registered && g_board_last_bus == 0 &&
         g_board_last_channel == 0 && g_board_last_muxed &&
         find_node("/dev/i2c0") != NULL);
  assert(raspi4b_i2c_node_status(&node, &status, &registered) == 0 &&
         status.bus == 0 && status.muxed && registered);
  assert(raspi4b_i2c_node_close(&node) == 0 && node.identity == NULL &&
         strcmp(g_board_log, "UB") == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  assert(raspi4b_i2c_node_initialize_mux(&node, 1u, 250000000u,
                                         500000000u) == 0);
  assert(node.bus == 0 && node.muxed && node.mux_channel == 1 &&
         g_board_last_channel == 1 && g_board_last_muxed &&
         find_node("/dev/i2c0") != NULL);
  assert(raspi4b_i2c_node_close(&node) == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_board_init_result = -EUCLEAN;
  g_board_retain_on_init = true;
  assert(raspi4b_i2c_node_initialize_mux(&node, 1u, 250000000u,
                                         500000000u) == -EUCLEAN);
  assert(node.ready && node.fault && node.muxed && node.mux_channel == 1);
  assert(raspi4b_i2c_node_recover_close(&node) == 0 &&
         node.identity == NULL && strcmp(g_board_log, "R") == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_register_error = -ENOMEM;
  assert(raspi4b_i2c_node_initialize_mux(&node, 0u, 250000000u,
                                         500000000u) == -ENOMEM);
  assert(node.identity == NULL && g_board_close_calls == 1 &&
         strcmp(g_board_log, "B") == 0);
}

int main(void)
{
  validation_and_normal_lifecycle();
  initialization_failures();
  close_failures_and_recovery();
  node_lifecycle();
  node_failures();
  node_mux_lifecycle();
  assert(g_total_allocations == g_total_frees);
  puts("Raspberry Pi I2C BSP device wrapper tests passed.");
  return 0;
}
