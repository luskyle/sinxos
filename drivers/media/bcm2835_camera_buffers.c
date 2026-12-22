/****************************************************************************
 * drivers/media/bcm2835_camera_buffers.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2835_camera_buffers.h"

#define CAMERA_BUFFER_ALIGNMENT 32u

static bool pool_valid(const struct bcm2835_camera_buffer_pool_s *pool)
{
  return pool != NULL && pool->identity == pool && pool->ready;
}

int bcm2835_camera_buffer_pool_initialize(
  struct bcm2835_camera_buffer_pool_s *pool,
  const struct bcm2835_camera_buffer_config_s *config)
{
  const struct bcm2835_camera_sensor_mode_s *known;
  struct bcm2835_camera_buffer_pool_s local;
  uint64_t frame_size;
  uint64_t total;
  uint64_t dma_end;

  if (pool == NULL || config == NULL || config->mode == NULL ||
      config->count < 1u || config->count > BCM2835_CAMERA_BUFFER_MAX ||
      config->cpu_base == 0 || config->dma_base == 0 ||
      (config->cpu_base % CAMERA_BUFFER_ALIGNMENT) != 0 ||
      (config->dma_base % CAMERA_BUFFER_ALIGNMENT) != 0 ||
      config->mode->width == 0 || config->mode->height == 0 ||
      config->mode->stride < config->mode->width ||
      config->mode->stride > 65504u ||
      (config->mode->stride % CAMERA_BUFFER_ALIGNMENT) != 0)
    {
      return -EINVAL;
    }
  if (pool->identity != NULL)
    {
      return -EBUSY;
    }
  if (bcm2835_camera_sensor_mode(config->mode->sensor, &known) < 0 ||
      memcmp(known, config->mode, sizeof(*known)) != 0)
    {
      return -EINVAL;
    }

  frame_size = (uint64_t)config->mode->stride * config->mode->height;
  total = frame_size * config->count;
  dma_end = (uint64_t)config->dma_base + total;
  if (frame_size == 0 || frame_size > UINT32_MAX || total > SIZE_MAX ||
      total > config->workspace_size ||
      config->cpu_base > UINTPTR_MAX - (size_t)total ||
      dma_end > UINT32_MAX)
    {
      return -ERANGE;
    }

  memset(&local, 0, sizeof(local));
  local.mode = *config->mode;
  local.count = config->count;
  local.capturing = -1;
  local.queued = -1;
  for (unsigned int index = 0; index < local.count; index++)
    {
      local.buffers[index].cpu_address =
        config->cpu_base + (uintptr_t)(frame_size * index);
      local.buffers[index].dma_address =
        config->dma_base + (uint32_t)(frame_size * index);
      local.buffers[index].size = (uint32_t)frame_size;
      local.buffers[index].state = BCM2835_CAMERA_BUFFER_FREE;
    }
  local.identity = pool;
  local.ready = true;
  *pool = local;
  return 0;
}

int bcm2835_camera_buffer_pool_acquire_capture(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int *index)
{
  unsigned int candidate;
  unsigned int selected = 0;

  if (!pool_valid(pool) || index == NULL)
    {
      return -EINVAL;
    }
  if (pool->capturing >= 0 || pool->queued >= 0)
    {
      return -EBUSY;
    }
  for (candidate = 0; candidate < pool->count; candidate++)
    {
      unsigned int current = (pool->next + candidate) % pool->count;

      if (pool->buffers[current].state == BCM2835_CAMERA_BUFFER_FREE)
        {
          selected = current;
          break;
        }
    }
  if (candidate == pool->count)
    {
      return -ENOSPC;
    }

  if (pool->next_generation == UINT32_MAX)
    {
      pool->next_generation = 0;
    }
  pool->buffers[selected].generation = ++pool->next_generation;
  pool->buffers[selected].state = BCM2835_CAMERA_BUFFER_CAPTURE;
  pool->capturing = (int)selected;
  pool->next = (selected + 1u) % pool->count;
  *index = selected;
  return 0;
}

int bcm2835_camera_buffer_pool_complete_capture(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int *index)
{
  unsigned int current;

  if (!pool_valid(pool) || pool->capturing < 0 ||
      pool->ready_count >= pool->count)
    {
      return -EINVAL;
    }
  current = (unsigned int)pool->capturing;
  pool->buffers[current].state = BCM2835_CAMERA_BUFFER_READY;
  pool->ready_queue[pool->ready_tail] = (uint8_t)current;
  pool->ready_tail = (uint8_t)((pool->ready_tail + 1u) % pool->count);
  pool->ready_count++;
  pool->capturing = -1;
  if (index != NULL)
    {
      *index = current;
    }
  return 0;
}

int bcm2835_camera_buffer_pool_abort_capture(
  struct bcm2835_camera_buffer_pool_s *pool)
{
  unsigned int current;

  if (!pool_valid(pool) || pool->capturing < 0)
    {
      return -EINVAL;
    }
  current = (unsigned int)pool->capturing;
  pool->buffers[current].state = BCM2835_CAMERA_BUFFER_FREE;
  pool->capturing = -1;
  return 0;
}

int bcm2835_camera_buffer_pool_reserve_next(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int *index)
{
  unsigned int candidate;
  unsigned int selected = 0;

  if (!pool_valid(pool) || index == NULL)
    {
      return -EINVAL;
    }
  if (pool->queued >= 0)
    {
      return -EBUSY;
    }
  for (candidate = 0; candidate < pool->count; candidate++)
    {
      unsigned int current = (pool->next + candidate) % pool->count;

      if (pool->buffers[current].state == BCM2835_CAMERA_BUFFER_FREE)
        {
          selected = current;
          break;
        }
    }
  if (candidate == pool->count)
    {
      return -ENOSPC;
    }

  pool->buffers[selected].state = BCM2835_CAMERA_BUFFER_QUEUED;
  pool->queued = (int)selected;
  pool->next = (selected + 1u) % pool->count;
  *index = selected;
  return 0;
}

int bcm2835_camera_buffer_pool_promote_next(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int *index)
{
  unsigned int selected;

  if (!pool_valid(pool) || pool->capturing >= 0)
    {
      return -EBUSY;
    }
  if (pool->queued < 0)
    {
      return -ENODATA;
    }
  selected = (unsigned int)pool->queued;
  if (selected >= pool->count ||
      pool->buffers[selected].state != BCM2835_CAMERA_BUFFER_QUEUED)
    {
      return -EUCLEAN;
    }
  if (pool->next_generation == UINT32_MAX)
    {
      pool->next_generation = 0;
    }
  pool->buffers[selected].generation = ++pool->next_generation;
  pool->buffers[selected].state = BCM2835_CAMERA_BUFFER_CAPTURE;
  pool->capturing = (int)selected;
  pool->queued = -1;
  if (index != NULL)
    {
      *index = selected;
    }
  return 0;
}

int bcm2835_camera_buffer_pool_abort_next(
  struct bcm2835_camera_buffer_pool_s *pool)
{
  unsigned int selected;

  if (!pool_valid(pool) || pool->queued < 0)
    {
      return -EINVAL;
    }
  selected = (unsigned int)pool->queued;
  if (selected >= pool->count ||
      pool->buffers[selected].state != BCM2835_CAMERA_BUFFER_QUEUED)
    {
      return -EUCLEAN;
    }
  pool->buffers[selected].state = BCM2835_CAMERA_BUFFER_FREE;
  pool->queued = -1;
  return 0;
}

int bcm2835_camera_buffer_pool_take_ready(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int *index)
{
  unsigned int selected;

  if (!pool_valid(pool) || index == NULL)
    {
      return -EINVAL;
    }
  if (pool->ready_count == 0)
    {
      return -ENODATA;
    }
  selected = pool->ready_queue[pool->ready_head];
  if (pool->buffers[selected].state != BCM2835_CAMERA_BUFFER_READY)
    {
      return -EUCLEAN;
    }
  pool->buffers[selected].state = BCM2835_CAMERA_BUFFER_USER;
  pool->ready_head = (uint8_t)((pool->ready_head + 1u) % pool->count);
  pool->ready_count--;
  *index = selected;
  return 0;
}

int bcm2835_camera_buffer_pool_release(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int index)
{
  if (!pool_valid(pool) || index >= pool->count ||
      pool->buffers[index].state != BCM2835_CAMERA_BUFFER_USER)
    {
      return -EINVAL;
    }
  pool->buffers[index].state = BCM2835_CAMERA_BUFFER_FREE;
  return 0;
}

int bcm2835_camera_buffer_pool_close(
  struct bcm2835_camera_buffer_pool_s *pool)
{
  if (!pool_valid(pool))
    {
      return -ENODEV;
    }
  if (pool->capturing >= 0 || pool->queued >= 0 || pool->ready_count != 0)
    {
      return -EBUSY;
    }
  for (unsigned int index = 0; index < pool->count; index++)
    {
      if (pool->buffers[index].state != BCM2835_CAMERA_BUFFER_FREE)
        {
          return -EBUSY;
        }
    }
  memset(pool, 0, sizeof(*pool));
  return 0;
}
