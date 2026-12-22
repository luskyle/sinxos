// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2835_camera_buffers.h"

static unsigned int g_scenarios;

int bcm2835_camera_sensor_mode(
  enum bcm2835_camera_sensor_type_e type,
  const struct bcm2835_camera_sensor_mode_s **mode)
{
  static const struct bcm2835_camera_sensor_mode_s imx =
    {
      BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10,
      BCM2835_CAMERA_SENSOR_IMX219, 1640u, 1232u, 3296u, 2u, 0x2bu,
      BCM2835_UNICAM_UNPACK_10, BCM2835_UNICAM_PACK_16, true
    };
  static const struct bcm2835_camera_sensor_mode_s ov =
    {
      BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10,
      BCM2835_CAMERA_SENSOR_OV5647, 640u, 480u, 1280u, 2u, 0x2bu,
      BCM2835_UNICAM_UNPACK_10, BCM2835_UNICAM_PACK_16, true
    };

  if (type == BCM2835_CAMERA_SENSOR_IMX219)
    {
      *mode = &imx;
      return 0;
    }
  if (type == BCM2835_CAMERA_SENSOR_OV5647)
    {
      *mode = &ov;
      return 0;
    }
  return -ENODEV;
}

static struct bcm2835_camera_buffer_config_s config(void)
{
  static struct bcm2835_camera_sensor_mode_s mode;
  const struct bcm2835_camera_sensor_mode_s *known;

  assert(bcm2835_camera_sensor_mode(BCM2835_CAMERA_SENSOR_OV5647,
                                    &known) == 0);
  mode = *known;
  return (struct bcm2835_camera_buffer_config_s)
    {
      .cpu_base = 0x90000000u,
      .dma_base = 0x10000000u,
      .workspace_size = 2u * 1280u * 480u,
      .mode = &mode,
      .count = 2u
    };
}

static void initialize_ok(struct bcm2835_camera_buffer_pool_s *pool)
{
  struct bcm2835_camera_buffer_config_s c = config();

  memset(pool, 0, sizeof(*pool));
  assert(bcm2835_camera_buffer_pool_initialize(pool, &c) == 0);
  assert(pool->ready && pool->count == c.count && pool->capturing == -1);
}

static void test_initialize(void)
{
  struct bcm2835_camera_buffer_pool_s pool;
  struct bcm2835_camera_buffer_pool_s sentinel;
  struct bcm2835_camera_buffer_config_s c;

  memset(&pool, 0, sizeof(pool));
  assert(bcm2835_camera_buffer_pool_initialize(NULL, NULL) == -EINVAL);
  assert(bcm2835_camera_buffer_pool_initialize(&pool, NULL) == -EINVAL);
  c = config(); c.count = 0;
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -EINVAL);
  c = config(); c.count = BCM2835_CAMERA_BUFFER_MAX + 1u;
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -EINVAL);
  c = config(); c.cpu_base++;
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -EINVAL);
  c = config(); c.dma_base++;
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -EINVAL);
  c = config(); c.workspace_size--;
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -ERANGE);
  c = config(); c.dma_base = 0xfffff000u;
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -ERANGE);
  c = config(); c.mode = NULL;
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -EINVAL);

  memset(&sentinel, 0x5a, sizeof(sentinel));
  sentinel.identity = NULL;
  pool = sentinel;
  c = config(); c.workspace_size--;
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -ERANGE);
  assert(memcmp(&pool, &sentinel, sizeof(pool)) == 0);

  initialize_ok(&pool);
  assert(pool.buffers[0].cpu_address == 0x90000000u &&
         pool.buffers[0].dma_address == 0x10000000u &&
         pool.buffers[0].size == 1280u * 480u &&
         pool.buffers[1].cpu_address == 0x90000000u + 1280u * 480u &&
         pool.buffers[1].dma_address == 0x10000000u + 1280u * 480u);
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -EBUSY);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);
  assert(pool.identity == NULL);
  g_scenarios++;
}

static void test_fifo_and_lifecycle(void)
{
  struct bcm2835_camera_buffer_pool_s pool;
  unsigned int first;
  unsigned int second;
  unsigned int third;

  initialize_ok(&pool);
  assert(bcm2835_camera_buffer_pool_take_ready(&pool, &first) == -ENODATA);
  assert(bcm2835_camera_buffer_pool_acquire_capture(&pool, &first) == 0);
  assert(first == 0u &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_CAPTURE &&
         pool.buffers[0].generation == 1u);
  assert(bcm2835_camera_buffer_pool_acquire_capture(&pool, &second) == -EBUSY);
  assert(bcm2835_camera_buffer_pool_abort_capture(&pool) == 0);
  assert(pool.buffers[0].state == BCM2835_CAMERA_BUFFER_FREE);
  assert(bcm2835_camera_buffer_pool_abort_capture(&pool) == -EINVAL);

  assert(bcm2835_camera_buffer_pool_acquire_capture(&pool, &first) == 0);
  assert(first == 1u && pool.buffers[1].generation == 2u);
  assert(bcm2835_camera_buffer_pool_complete_capture(&pool, &first) == 0);
  assert(first == 1u &&
         pool.buffers[1].state == BCM2835_CAMERA_BUFFER_READY &&
         pool.ready_count == 1);
  assert(bcm2835_camera_buffer_pool_acquire_capture(&pool, &second) == 0);
  assert(second == 0u && pool.buffers[0].generation == 3u);
  assert(bcm2835_camera_buffer_pool_complete_capture(&pool, &second) == 0);
  assert(pool.ready_count == 2);
  assert(bcm2835_camera_buffer_pool_acquire_capture(&pool, &third) == -ENOSPC);
  assert(bcm2835_camera_buffer_pool_take_ready(&pool, &first) == 0 &&
         first == 1u &&
         pool.buffers[1].state == BCM2835_CAMERA_BUFFER_USER);
  assert(bcm2835_camera_buffer_pool_take_ready(&pool, &second) == 0 &&
         second == 0u);
  assert(bcm2835_camera_buffer_pool_release(&pool, 1) == 0 &&
         pool.buffers[1].state == BCM2835_CAMERA_BUFFER_FREE);
  assert(bcm2835_camera_buffer_pool_release(&pool, 1) == -EINVAL);
  assert(bcm2835_camera_buffer_pool_close(&pool) == -EBUSY);
  assert(bcm2835_camera_buffer_pool_release(&pool, 0) == 0);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);
  g_scenarios++;
}

static void test_wrap_and_overflow(void)
{
  struct bcm2835_camera_buffer_pool_s pool;
  struct bcm2835_camera_buffer_config_s c = config();
  struct bcm2835_camera_sensor_mode_s bad_mode;
  unsigned int index;

  initialize_ok(&pool);
  pool.next_generation = UINT32_MAX;
  assert(bcm2835_camera_buffer_pool_acquire_capture(&pool, &index) == 0 &&
         index == 0u && pool.buffers[0].generation == 1u);
  assert(bcm2835_camera_buffer_pool_complete_capture(&pool, &index) == 0);
  assert(bcm2835_camera_buffer_pool_take_ready(&pool, &index) == 0);
  assert(bcm2835_camera_buffer_pool_release(&pool, index) == 0);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);

  c.count = BCM2835_CAMERA_BUFFER_MAX;
  c.workspace_size = SIZE_MAX;
  c.cpu_base = UINTPTR_MAX - 31u;
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -ERANGE);
  c = config();
  bad_mode = *c.mode;
  bad_mode.stride = 1297u;
  c.mode = &bad_mode;
  assert(bcm2835_camera_buffer_pool_initialize(&pool, &c) == -EINVAL);
  g_scenarios++;
}

static void test_next_reservation(void)
{
  struct bcm2835_camera_buffer_pool_s pool;
  unsigned int current;
  unsigned int next;
  unsigned int first;
  unsigned int second;

  initialize_ok(&pool);
  assert(pool.queued == -1);
  assert(bcm2835_camera_buffer_pool_promote_next(&pool, &next) == -ENODATA);
  assert(bcm2835_camera_buffer_pool_abort_next(&pool) == -EINVAL);
  assert(bcm2835_camera_buffer_pool_acquire_capture(&pool, &current) == 0 &&
         current == 0u);
  assert(bcm2835_camera_buffer_pool_reserve_next(&pool, &next) == 0 &&
         next == 1u &&
         pool.buffers[1].state == BCM2835_CAMERA_BUFFER_QUEUED &&
         pool.queued == 1 &&
         pool.buffers[1].generation == 0u);
  assert(bcm2835_camera_buffer_pool_reserve_next(&pool, &next) == -EBUSY);
  assert(bcm2835_camera_buffer_pool_acquire_capture(&pool, &next) == -EBUSY);
  assert(bcm2835_camera_buffer_pool_complete_capture(&pool, &current) == 0 &&
         current == 0u && pool.capturing == -1 && pool.queued == 1 &&
         pool.ready_count == 1u);
  assert(bcm2835_camera_buffer_pool_close(&pool) == -EBUSY);
  assert(bcm2835_camera_buffer_pool_promote_next(&pool, &next) == 0 &&
         next == 1u && pool.capturing == 1 && pool.queued == -1 &&
         pool.buffers[1].generation == 2u &&
         pool.buffers[1].state == BCM2835_CAMERA_BUFFER_CAPTURE);
  assert(bcm2835_camera_buffer_pool_promote_next(&pool, &next) == -EBUSY);
  assert(bcm2835_camera_buffer_pool_complete_capture(&pool, &next) == 0 &&
         next == 1u);
  assert(bcm2835_camera_buffer_pool_take_ready(&pool, &first) == 0 &&
         first == 0u);
  assert(bcm2835_camera_buffer_pool_take_ready(&pool, &second) == 0 &&
         second == 1u);
  assert(bcm2835_camera_buffer_pool_release(&pool, first) == 0);
  assert(bcm2835_camera_buffer_pool_release(&pool, second) == 0);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);

  initialize_ok(&pool);
  assert(bcm2835_camera_buffer_pool_acquire_capture(&pool, &current) == 0);
  assert(bcm2835_camera_buffer_pool_reserve_next(&pool, &next) == 0);
  assert(bcm2835_camera_buffer_pool_abort_next(&pool) == 0 &&
         pool.queued == -1 &&
         pool.buffers[next].state == BCM2835_CAMERA_BUFFER_FREE &&
         pool.buffers[current].state == BCM2835_CAMERA_BUFFER_CAPTURE);
  assert(bcm2835_camera_buffer_pool_close(&pool) == -EBUSY);
  assert(bcm2835_camera_buffer_pool_abort_capture(&pool) == 0);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);
  g_scenarios++;
}

int main(void)
{
  test_initialize();
  test_fifo_and_lifecycle();
  test_wrap_and_overflow();
  test_next_reservation();

  printf("BCM2835 camera buffer pool tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
