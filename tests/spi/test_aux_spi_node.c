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
#include "bsp/arm64/raspi4b/src/raspi4b_aux_spi_node.h"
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

struct capture_s
{
  size_t length;
  unsigned int chip_select;
  unsigned int mode;
  uint32_t frequency;
  unsigned int timeout_us;
  uint8_t first_tx;
};

static struct capture_s g_captures[16];
static unsigned int g_capture_count;
static uint32_t g_seen_known_mask;
static uint32_t g_seen_value_mask;
static int (*g_seen_timing)(void *, unsigned int, bool);
static void *g_seen_timing_context;
static uint64_t g_now_us;
static int g_time_delta;
static uint8_t g_fill_next;
static uint8_t g_fail_prefix;
static unsigned int g_fail_on_call;
static const uint8_t *g_mutate_source;
static size_t g_mutate_size;
static bool g_mutated;

static void append_board_log(char value)
{
  if (g_board_log_size + 1 < sizeof(g_board_log))
    {
      g_board_log[g_board_log_size++] = value;
      g_board_log[g_board_log_size] = 0;
    }
}

static uint64_t mock_now_us(void *context)
{
  assert(context == &g_now_us);
  return g_now_us;
}

static int timing_callback(void *context, unsigned int chip_select,
                           bool asserted)
{
  (void)context;
  (void)chip_select;
  (void)asserted;
  return 0;
}

int raspi4b_aux_spi_board_initialize_board(
  struct raspi4b_aux_spi_board_s *board,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz,
  uint32_t cs_latch_known_mask, uint32_t cs_latch_value_mask,
  int (*select_timing)(void *context, unsigned int chip_select,
                       bool asserted),
  void *timing_context)
{
  assert(board != NULL && select_timing != NULL);
  g_board_init_calls++;
  g_board_seen_minimum = parent_minimum_hz;
  g_board_seen_maximum = parent_maximum_hz;
  g_seen_known_mask = cs_latch_known_mask;
  g_seen_value_mask = cs_latch_value_mask;
  g_seen_timing = select_timing;
  g_seen_timing_context = timing_context;
  memset(board, 0, sizeof(*board));
  if (g_board_init_result != 0)
    {
      if (g_board_retain_on_init)
        {
          board->identity = board;
          board->ready = true;
          board->fault = true;
          board->bus_number = 1u;
        }
      return g_board_init_result;
    }
  board->identity = board;
  board->ready = true;
  board->bus_number = 1u;
  board->parent_minimum_hz = parent_minimum_hz;
  board->parent_maximum_hz = parent_maximum_hz;
  board->cs_latch_known_mask = cs_latch_known_mask;
  board->cs_latch_value_mask = cs_latch_value_mask;
  board->select_timing = select_timing;
  board->timing_context = timing_context;
  board->resources.chip_select_mask = 3u;
  board->resources.device_mask = 3u;
  board->resources.num_cs = 2u;
  board->resources.devices[0] =
    (struct raspi4b_aux_spi_device_s)
      { -1, 1000000u, 7u, 0u };
  board->resources.devices[1] =
    (struct raspi4b_aux_spi_device_s)
      { -1, 2000000u, 8u, 2u };
  board->bus.identity = &board->bus;
  board->bus.ready = true;
  board->bus.io.now_us = mock_now_us;
  board->bus.io.context = &g_now_us;
  return 0;
}

int raspi4b_aux_spi_board_close(struct raspi4b_aux_spi_board_s *board)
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

int raspi4b_aux_spi_board_recover_close(struct raspi4b_aux_spi_board_s *board)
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

int raspi4b_aux_spi_board_status(
  const struct raspi4b_aux_spi_board_s *board,
  struct raspi4b_aux_spi_board_status_s *status)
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
  status->parent_minimum_hz = board->parent_minimum_hz;
  status->parent_maximum_hz = board->parent_maximum_hz;
  status->last_error = board->last_error;
  status->open = true;
  status->ready = board->ready;
  status->fault = board->fault;
  return 0;
}

int raspi4b_aux_spi_bus_transfer(
  struct raspi4b_aux_spi_bus_s *bus,
  const struct bcm2711_aux_spi_transfer_s *transfer,
  unsigned int timeout_us, struct bcm2711_aux_spi_result_s *result)
{
  assert(bus != NULL && bus->identity == bus && bus->ready &&
         transfer != NULL && transfer->tx != NULL && transfer->rx != NULL &&
         transfer->length > 0 && transfer->length <= 65535u && result != NULL);
  g_board_transfer_calls++;
  assert(g_capture_count < ARRAY_SIZE(g_captures));
  struct capture_s *capture = &g_captures[g_capture_count++];
  *capture = (struct capture_s)
    {
      transfer->length, transfer->chip_select, transfer->mode,
      transfer->frequency, timeout_us, transfer->tx[0]
    };
  memset(result, 0, sizeof(*result));
  if (g_board_transfer_result != 0 &&
      g_board_transfer_calls == g_fail_on_call)
    {
      for (size_t i = 0; i < g_fail_prefix; i++)
        {
          transfer->rx[i] = (uint8_t)(0x50u + i);
        }
      result->rx_bytes = g_fail_prefix;
      result->error = g_board_transfer_result;
      g_now_us = (uint64_t)((int64_t)g_now_us + g_time_delta);
      return g_board_transfer_result;
    }
  for (size_t i = 0; i < transfer->length; i++)
    {
      transfer->rx[i] = (uint8_t)(g_fill_next + i);
    }
  result->rx_bytes = transfer->length;
  result->restored = true;
  g_fill_next += 0x10u;
  if (g_mutate_source != NULL && !g_mutated)
    {
      for (size_t i = 0; i < g_mutate_size; i++)
        {
          ((uint8_t *)g_mutate_source)[i] = 0;
        }
      g_mutated = true;
    }
  g_now_us = (uint64_t)((int64_t)g_now_us + g_time_delta);
  return 0;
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
  g_board_seen_minimum = 0;
  g_board_seen_maximum = 0;
  g_board_init_result = 0;
  g_board_close_result = 0;
  g_board_recover_result = 0;
  g_board_transfer_result = 0;
  g_board_retain_on_init = false;
  memset(g_board_log, 0, sizeof(g_board_log));
  g_board_log_size = 0;
  memset(g_captures, 0, sizeof(g_captures));
  g_capture_count = 0;
  g_seen_known_mask = 0;
  g_seen_value_mask = 0;
  g_seen_timing = NULL;
  g_seen_timing_context = NULL;
  g_now_us = 1000u;
  g_time_delta = 0;
  g_fill_next = 0xa0u;
  g_fail_prefix = 0;
  g_fail_on_call = 0;
  g_mutate_source = NULL;
  g_mutate_size = 0;
  g_mutated = false;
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

static int initialize_node(struct raspi4b_aux_spi_node_s *node)
{
  return raspi4b_aux_spi_node_initialize(
    node, RASPI4B_AUX_SPI_NODE_BUS, 250000000u, 500000000u,
    3u, 1u, timing_callback, (void *)0x1234u);
}

static void node_lifecycle_and_adapter(void)
{
  reset_model();
  struct raspi4b_aux_spi_node_s node;
  struct raspi4b_aux_spi_board_status_s status;
  bool registered = false;
  memset(&node, 0, sizeof(node));
  assert(raspi4b_aux_spi_node_initialize(NULL, 1u, 250000000u,
          500000000u, 3u, 1u, timing_callback, NULL) == -EINVAL);
  assert(raspi4b_aux_spi_node_initialize(&node, 0u, 250000000u,
          500000000u, 3u, 1u, timing_callback, NULL) == -EINVAL);
  assert(raspi4b_aux_spi_node_initialize(&node, 1u, 250000000u,
          500000000u, 3u, 1u, NULL, NULL) == -EINVAL);
  assert(g_board_init_calls == 0);
  assert(initialize_node(&node) == 0);
  assert(node.identity == &node && node.ready && node.registered &&
         node.master.ops != NULL && g_board_init_calls == 1 &&
         g_board_seen_minimum == 250000000u &&
         g_board_seen_maximum == 500000000u &&
         g_seen_known_mask == 3u && g_seen_value_mask == 1u &&
         g_seen_timing == timing_callback &&
         g_seen_timing_context == (void *)0x1234u);
  assert(raspi4b_aux_spi_node_status(&node, &status, &registered) == 0 &&
         status.bus == 1u && status.parent_minimum_hz == 250000000u &&
         status.parent_maximum_hz == 500000000u && registered &&
         status.ready && !status.fault);
  assert(initialize_node(&node) == -EBUSY);

  struct vfs_node *vfs = find_node("/dev/spi1");
  assert(vfs != NULL);
  struct file file = open_device(vfs);
  uint8_t tx[2] = { 0x11, 0x22 };
  uint8_t rx[2] = { 0 };
  struct spi_trans_s transfer =
    { .nwords = 2, .txbuffer = tx, .rxbuffer = rx, .deselect = true };
  struct spi_sequence_s sequence =
    {
      .dev = RASPI4B_AUX_SPI_NODE_DEVICE_ID(1u, 0u),
      .mode = 0,
      .nbits = 8,
      .ntrans = 1,
      .frequency = 1000000u,
      .trans = &transfer
    };
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == 0);
  assert(g_board_transfer_calls == 1 && g_capture_count == 1 &&
         g_captures[0].length == 2 && g_captures[0].chip_select == 0 &&
         g_captures[0].mode == 0 && g_captures[0].frequency == 1000000u &&
         g_captures[0].timeout_us == RASPI4B_AUX_SPI_NODE_TIMEOUT_US &&
         g_captures[0].first_tx == 0x11 && rx[0] == 0xa0 && rx[1] == 0xa1);

  uint8_t group_tx1[2] = { 0x31, 0x32 };
  uint8_t group_tx2[1] = { 0x77 };
  uint8_t group_rx0[2] = { 0 };
  uint8_t group_rx1[1] = { 0 };
  uint8_t group_rx3[1] = { 0 };
  struct spi_trans_s grouped[4] =
    {
      { .nwords = 2, .txbuffer = group_tx1, .rxbuffer = group_rx0 },
      { .nwords = 1, .rxbuffer = group_rx1 },
      { .nwords = 2, .txbuffer = tx, .deselect = true },
      { .nwords = 1, .txbuffer = group_tx2, .rxbuffer = group_rx3,
        .deselect = true }
    };
  sequence.ntrans = 4;
  sequence.trans = grouped;
  sequence.frequency = 500000u;
  g_capture_count = 0;
  g_fill_next = 0xa0u;
  g_mutate_source = group_tx2;
  g_mutate_size = sizeof(group_tx2);
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == 0);
  assert(g_board_transfer_calls == 3 && g_capture_count == 2 &&
         g_captures[0].length == 5 && g_captures[1].length == 1 &&
         g_captures[1].first_tx == 0x77 && group_rx0[0] == 0xa0 &&
         group_rx0[1] == 0xa1 && group_rx1[0] == 0xa2 &&
         group_rx3[0] == 0xb0);

  uint8_t cs1_rx[1] = { 0 };
  struct spi_trans_s cs1 =
    { .nwords = 1, .txbuffer = group_tx2, .rxbuffer = cs1_rx,
      .deselect = true };
  sequence.dev = RASPI4B_AUX_SPI_NODE_DEVICE_ID(1u, 1u);
  sequence.mode = 2;
  sequence.ntrans = 1;
  sequence.trans = &cs1;
  sequence.frequency = 2000000u;
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == 0);
  assert(g_capture_count == 3 && g_captures[2].chip_select == 1 &&
         g_captures[2].mode == 2 && g_captures[2].frequency == 2000000u);

  unsigned int calls = g_board_transfer_calls;
  sequence.mode = 0;
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == -ENOTSUP);
  sequence.mode = 2;
  sequence.frequency = 2000001u;
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == -ERANGE);
  sequence.dev = 0xdeadbeefu;
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == -ENODEV);
  sequence.dev = RASPI4B_AUX_SPI_NODE_DEVICE_ID(1u, 0u);
  sequence.mode = 0;
  sequence.frequency = 500000u;
  sequence.trans = &transfer;
  transfer.nwords = 1;
  transfer.txbuffer = &node;
  transfer.rxbuffer = NULL;
  transfer.deselect = true;
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == -EINVAL);
  assert(g_board_transfer_calls == calls);

  uint8_t partial[4] = { 0xee, 0xee, 0xee, 0xee };
  uint8_t partial_tx[4] = { 1, 2, 3, 4 };
  transfer = (struct spi_trans_s)
    { .nwords = sizeof(partial), .txbuffer = partial_tx,
      .rxbuffer = partial,
      .deselect = true };
  sequence.ntrans = 1;
  g_board_transfer_result = -EIO;
  g_fail_on_call = calls + 1;
  g_fail_prefix = 3;
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == -EIO);
  assert(partial[0] == 0x50 && partial[1] == 0x51 &&
         partial[2] == 0x52 && partial[3] == 0xee &&
         g_board_transfer_calls == calls + 1);
  g_board_transfer_result = 0;
  g_fail_on_call = 0;
  g_fail_prefix = 0;

  calls = g_board_transfer_calls;
  g_fail_allocation = 1;
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == -ENOMEM);
  assert(g_board_transfer_calls == calls);

  uint8_t timed_tx = 0x42;
  uint8_t timed_rx[2] = { 0 };
  struct spi_trans_s timed_group[2] =
    {
      { .nwords = 1, .txbuffer = &timed_tx, .rxbuffer = &timed_rx[0],
        .deselect = true },
      { .nwords = 1, .txbuffer = &timed_tx, .rxbuffer = &timed_rx[1],
        .deselect = true }
    };
  sequence.ntrans = 2;
  sequence.trans = timed_group;
  calls = g_board_transfer_calls;
  g_time_delta = RASPI4B_AUX_SPI_NODE_TIMEOUT_US;
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == -ETIMEDOUT);
  assert(g_board_transfer_calls == calls + 1);
  g_time_delta = -1;
  calls = g_board_transfer_calls;
  assert(vfs->ops->ioctl(&file, SPIIOC_TRANSFER,
                         (unsigned long)&sequence) == -EIO);
  assert(g_board_transfer_calls == calls + 1);
  g_time_delta = 0;

  assert(raspi4b_aux_spi_node_close(&node) == -EBUSY && node.registered);
  close_device(vfs, &file);
  assert(raspi4b_aux_spi_node_close(&node) == 0 && node.identity == NULL &&
         strcmp(g_board_log, "UB") == 0);
  assert_clean();
}

static void node_failures(void)
{
  reset_model();
  struct raspi4b_aux_spi_node_s node;
  memset(&node, 0, sizeof(node));
  g_board_init_result = -ERANGE;
  assert(initialize_node(&node) == -ERANGE && node.identity == NULL);
  reset_model();
  g_board_init_result = -EUCLEAN;
  g_board_retain_on_init = true;
  assert(initialize_node(&node) == -EUCLEAN && node.ready && node.fault);
  assert(raspi4b_aux_spi_node_recover_close(&node) == 0 &&
         strcmp(g_board_log, "R") == 0);
  reset_model();
  memset(&node, 0, sizeof(node));
  g_register_error = -ENOMEM;
  assert(initialize_node(&node) == -ENOMEM && node.identity == NULL &&
         strcmp(g_board_log, "B") == 0);
  reset_model();
  g_register_error = -ENOMEM;
  g_board_close_result = -EIO;
  assert(initialize_node(&node) == -EUCLEAN && node.ready && node.fault);
  assert(raspi4b_aux_spi_node_recover_close(&node) == 0 &&
         strcmp(g_board_log, "BR") == 0);
  reset_model();
  memset(&node, 0, sizeof(node));
  g_board_close_result = -EIO;
  assert(initialize_node(&node) == 0);
  assert(raspi4b_aux_spi_node_close(&node) == -EIO && node.ready &&
         node.fault && !node.registered && strcmp(g_board_log, "UB") == 0);
  g_board_recover_result = -ENOMEM;
  assert(raspi4b_aux_spi_node_recover_close(&node) == -ENOMEM &&
         node.identity == &node && node.fault);
  g_board_recover_result = 0;
  assert(raspi4b_aux_spi_node_recover_close(&node) == 0 &&
         node.identity == NULL && strcmp(g_board_log, "UBRR") == 0);
  reset_model();
  memset(&node, 0, sizeof(node));
  assert(initialize_node(&node) == 0);
  node.board.fault = true;
  assert(raspi4b_aux_spi_node_recover_close(&node) == 0 &&
         strcmp(g_board_log, "UR") == 0);
  reset_model();
  memset(&node, 0, sizeof(node));
  struct raspi4b_aux_spi_board_status_s status;
  bool registered;
  assert(raspi4b_aux_spi_node_status(NULL, &status, &registered) == -ENODEV);
  assert(raspi4b_aux_spi_node_status(&node, NULL, NULL) == -EINVAL);
  assert_clean();
}

int main(void)
{
  node_lifecycle_and_adapter();
  node_failures();
  puts("Pi 4B AUX SPI node and sequence adapter tests passed.");
  return 0;
}

