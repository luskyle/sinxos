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
#include "bsp/arm64/raspi4b/src/raspi4b_spi_node.h"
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
static unsigned int g_board_init_calls;
static unsigned int g_board_close_calls;
static unsigned int g_board_recover_calls;
static unsigned int g_board_transfer_calls;
static unsigned int g_board_seen_bus;
static uint32_t g_board_seen_ids[2];
static uint32_t g_board_seen_minimum;
static uint32_t g_board_seen_maximum;
static int g_board_init_result;
static int g_board_close_result;
static int g_board_recover_result;
static int g_board_transfer_result;
static bool g_board_retain_on_init;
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

static const struct spi_sequence_s *g_board_seen_sequence;

static void append_board_log(char value)
{
  if (g_board_log_size + 1 < sizeof(g_board_log))
    {
      g_board_log[g_board_log_size++] = value;
      g_board_log[g_board_log_size] = 0;
    }
}

int raspi4b_spi_board_initialize_board(
  struct raspi4b_spi_board_s *board, unsigned int bus,
  const uint32_t device_ids[2], uint32_t parent_minimum_hz,
  uint32_t parent_maximum_hz)
{
  assert(board != NULL && device_ids != NULL &&
         (bus == 0u || (bus >= 3u && bus <= 6u)));
  g_board_init_calls++;
  g_board_seen_bus = bus;
  g_board_seen_ids[0] = device_ids[0];
  g_board_seen_ids[1] = device_ids[1];
  g_board_seen_minimum = parent_minimum_hz;
  g_board_seen_maximum = parent_maximum_hz;
  memset(board, 0, sizeof(*board));
  if (g_board_init_result != 0)
    {
      if (g_board_retain_on_init)
        {
          board->identity = board;
          board->ready = true;
          board->fault = true;
          board->bus_number = bus;
        }
      return g_board_init_result;
    }
  board->identity = board;
  board->ready = true;
  board->bus_number = bus;
  board->clock.minimum_hz = parent_minimum_hz;
  board->clock.maximum_hz = parent_maximum_hz;
  board->bus.identity = &board->bus;
  board->bus.ready = true;
  return 0;
}

int raspi4b_spi_board_close(struct raspi4b_spi_board_s *board)
{
  append_board_log('B');
  g_board_close_calls++;
  if (board == NULL || board->identity != board)
    {
      return -ENODEV;
    }
  if (g_board_close_result != 0)
    {
      board->last_error = g_board_close_result;
      board->fault = g_board_close_result < 0;
      return g_board_close_result;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int raspi4b_spi_board_recover_close(struct raspi4b_spi_board_s *board)
{
  append_board_log('R');
  g_board_recover_calls++;
  if (board == NULL || board->identity != board)
    {
      return -ENODEV;
    }
  if (g_board_recover_result != 0)
    {
      board->last_error = g_board_recover_result;
      board->fault = g_board_recover_result < 0;
      return g_board_recover_result;
    }
  memset(board, 0, sizeof(*board));
  return 0;
}

int raspi4b_spi_board_status(
  const struct raspi4b_spi_board_s *board,
  struct raspi4b_spi_board_status_s *status)
{
  if (status == NULL)
    {
      return -EINVAL;
    }
  if (board == NULL || board->identity != board)
    {
      return -ENODEV;
    }
  memset(status, 0, sizeof(*status));
  status->bus = board->bus_number;
  status->parent_minimum_hz = board->clock.minimum_hz;
  status->parent_maximum_hz = board->clock.maximum_hz;
  status->last_error = board->last_error;
  status->open = true;
  status->ready = board->ready;
  status->fault = board->fault;
  return 0;
}

int raspi4b_spi_bus_transfer(struct raspi4b_spi_bus_s *bus,
                             const struct spi_sequence_s *sequence)
{
  assert(bus != NULL && bus->identity == bus && bus->ready &&
         sequence != NULL);
  g_board_transfer_calls++;
  g_board_seen_sequence = sequence;
  return g_board_transfer_result;
}

static void reset_model(void)
{
  assert(named_nodes() == 0 && g_live_allocations == 0 &&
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
  g_board_init_calls = 0;
  g_board_close_calls = 0;
  g_board_recover_calls = 0;
  g_board_transfer_calls = 0;
  g_board_seen_bus = 0;
  memset(g_board_seen_ids, 0, sizeof(g_board_seen_ids));
  g_board_seen_minimum = 0;
  g_board_seen_maximum = 0;
  g_board_init_result = 0;
  g_board_close_result = 0;
  g_board_recover_result = 0;
  g_board_transfer_result = 0;
  g_board_retain_on_init = false;
  g_board_seen_sequence = NULL;
  memset(g_board_log, 0, sizeof(g_board_log));
  g_board_log_size = 0;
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

static void node_lifecycle(void)
{
  reset_model();
  struct raspi4b_spi_node_s node;
  struct raspi4b_spi_board_status_s status;
  bool registered = false;
  memset(&node, 0, sizeof(node));

  assert(raspi4b_spi_node_initialize(NULL, 3u, 250000000u,
                                     500000000u) == -EINVAL);
  assert(raspi4b_spi_node_initialize(&node, 2u, 250000000u,
                                     500000000u) == -EINVAL);
  assert(raspi4b_spi_node_initialize(&node, 7u, 250000000u,
                                     500000000u) == -EINVAL);
  assert(raspi4b_spi_node_initialize(&node, 3u, 0u,
                                     500000000u) == -EINVAL);
  assert(raspi4b_spi_node_initialize(&node, 3u, 500000001u,
                                     500000000u) == -EINVAL);
  assert(g_board_init_calls == 0 && g_register_calls == 0);

  assert(raspi4b_spi_node_initialize(&node, 3u, 250000000u,
                                     500000000u) == 0);
  assert(node.identity == &node && node.ready && node.registered &&
         node.master.ops != NULL &&
         g_board_seen_bus == 3u && g_board_init_calls == 1 &&
         g_board_seen_ids[0] == RASPI4B_SPI_NODE_DEVICE_ID(3u, 0u) &&
         g_board_seen_ids[1] == RASPI4B_SPI_NODE_DEVICE_ID(3u, 1u) &&
         g_board_seen_minimum == 250000000u &&
         g_board_seen_maximum == 500000000u);
  assert(raspi4b_spi_node_status(&node, &status, &registered) == 0 &&
         status.bus == 3u && status.parent_minimum_hz == 250000000u &&
         status.parent_maximum_hz == 500000000u && registered &&
         status.ready && !status.fault);
  assert(raspi4b_spi_node_initialize(&node, 3u, 250000000u,
                                     500000000u) == -EBUSY);

  struct vfs_node *vfs = find_node("/dev/spi3");
  assert(vfs != NULL);
  struct file file = open_device(vfs);
  struct spi_trans_s transfer =
    { .nwords = 1, .txbuffer = &(uint8_t){ 0x5a }, .deselect = true };
  struct spi_sequence_s sequence =
    {
      .dev = RASPI4B_SPI_NODE_DEVICE_ID(3u, 0u),
      .nbits = 8,
      .ntrans = 1,
      .frequency = 1000000u,
      .trans = &transfer
    };
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == 0 &&
         g_board_transfer_calls == 1 &&
         g_board_seen_sequence == &sequence);
  assert(raspi4b_spi_node_close(&node) == -EBUSY && node.registered &&
         g_board_close_calls == 0);
  close_device(vfs, &file);
  assert(raspi4b_spi_node_close(&node) == 0 && node.identity == NULL &&
         g_board_close_calls == 1 && g_unregister_calls == 1 &&
         strcmp(g_board_log, "UB") == 0 &&
         find_node("/dev/spi3") == NULL);
  assert(raspi4b_spi_node_close(&node) == -ENODEV);
  assert_clean();
}

static void node_failures(void)
{
  reset_model();
  struct raspi4b_spi_node_s node;
  memset(&node, 0, sizeof(node));
  g_board_init_result = -ERANGE;
  assert(raspi4b_spi_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -ERANGE);
  assert(node.identity == NULL && g_register_calls == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_board_init_result = -EUCLEAN;
  g_board_retain_on_init = true;
  assert(raspi4b_spi_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -EUCLEAN);
  assert(node.ready && node.fault && node.board.identity == &node.board);
  assert(raspi4b_spi_node_recover_close(&node) == 0 &&
         node.identity == NULL && strcmp(g_board_log, "R") == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_register_error = -ENOMEM;
  assert(raspi4b_spi_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -ENOMEM);
  assert(node.identity == NULL && g_board_close_calls == 1 &&
         strcmp(g_board_log, "B") == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_register_error = 1;
  assert(raspi4b_spi_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -EIO);
  assert(node.identity == NULL && g_board_close_calls == 1);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_register_error = -ENOMEM;
  g_board_close_result = -EIO;
  assert(raspi4b_spi_node_initialize(&node, 4u, 250000000u,
                                     500000000u) == -EUCLEAN);
  assert(node.ready && node.fault && node.board.identity == &node.board);
  assert(raspi4b_spi_node_recover_close(&node) == 0 &&
         node.identity == NULL && strcmp(g_board_log, "BR") == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  g_board_close_result = -EIO;
  assert(raspi4b_spi_node_initialize(&node, 5u, 250000000u,
                                     500000000u) == 0);
  assert(raspi4b_spi_node_close(&node) == -EIO && node.ready &&
         node.fault && !node.registered && strcmp(g_board_log, "UB") == 0);
  g_board_recover_result = -ENOMEM;
  assert(raspi4b_spi_node_recover_close(&node) == -ENOMEM &&
         node.identity == &node && node.fault);
  g_board_recover_result = 0;
  assert(raspi4b_spi_node_recover_close(&node) == 0 &&
         node.identity == NULL && strcmp(g_board_log, "UBRR") == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  assert(raspi4b_spi_node_initialize(&node, 6u, 250000000u,
                                     500000000u) == 0);
  node.board.fault = true;
  assert(raspi4b_spi_node_recover_close(&node) == 0 &&
         node.identity == NULL && g_unregister_calls == 1 &&
         g_board_recover_calls == 1 && strcmp(g_board_log, "UR") == 0);

  reset_model();
  memset(&node, 0, sizeof(node));
  assert(raspi4b_spi_node_status(&node, NULL, NULL) == -EINVAL);
  assert(raspi4b_spi_node_status(NULL, NULL, NULL) == -EINVAL);
  struct raspi4b_spi_board_status_s status;
  bool registered;
  assert(raspi4b_spi_node_status(NULL, &status, &registered) == -ENODEV);
  assert(raspi4b_spi_node_status(&node, &status, &registered) == -ENODEV);
  assert_clean();
}

int main(void)
{
  node_lifecycle();
  node_failures();
  puts("Pi 4B SPI node lifecycle tests passed.");
  return 0;
}

