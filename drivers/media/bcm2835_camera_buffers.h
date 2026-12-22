/****************************************************************************
 * drivers/media/bcm2835_camera_buffers.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2835_camera_sensor.h"

#define BCM2835_CAMERA_BUFFER_MAX 8u

enum bcm2835_camera_buffer_state_e
{
  BCM2835_CAMERA_BUFFER_FREE = 0,
  BCM2835_CAMERA_BUFFER_CAPTURE,
  BCM2835_CAMERA_BUFFER_READY,
  BCM2835_CAMERA_BUFFER_USER,
  BCM2835_CAMERA_BUFFER_QUEUED
};

struct bcm2835_camera_buffer_config_s
{
  uintptr_t cpu_base;
  uint32_t dma_base;
  size_t workspace_size;
  const struct bcm2835_camera_sensor_mode_s *mode;
  unsigned int count;
};

struct bcm2835_camera_buffer_s
{
  uintptr_t cpu_address;
  uint32_t dma_address;
  uint32_t size;
  uint32_t generation;
  enum bcm2835_camera_buffer_state_e state;
};

struct bcm2835_camera_buffer_pool_s
{
  struct bcm2835_camera_buffer_pool_s *identity;
  struct bcm2835_camera_sensor_mode_s mode;
  struct bcm2835_camera_buffer_s buffers[BCM2835_CAMERA_BUFFER_MAX];
  uint8_t ready_queue[BCM2835_CAMERA_BUFFER_MAX];
  uint8_t ready_head;
  uint8_t ready_tail;
  unsigned int ready_count;
  unsigned int count;
  unsigned int next;
  int capturing;
  int queued;
  uint32_t next_generation;
  bool ready;
};

/* Partition caller-owned, 32-byte-aligned identity-mapped memory into 1..8
 * fixed frames for one official camera mode. Initialization performs no
 * allocation, mapping, cache operation or bus transfer. */
int bcm2835_camera_buffer_pool_initialize(
  struct bcm2835_camera_buffer_pool_s *pool,
  const struct bcm2835_camera_buffer_config_s *config);

/* Reserve one frame for the sole active capture. Only FREE buffers are
 * selected, and a second capture is rejected until complete or abort. */
int bcm2835_camera_buffer_pool_acquire_capture(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int *index);

/* Move the active capture to the FIFO ready queue. */
int bcm2835_camera_buffer_pool_complete_capture(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int *index);

/* Explicit cleanup after hardware stop/recovery. It never clears USER or
 * READY frames. */
int bcm2835_camera_buffer_pool_abort_capture(
  struct bcm2835_camera_buffer_pool_s *pool);

/* Reserve one FREE buffer as the DMA target for the following frame while a
 * current capture may remain active. At most one next frame is queued. */
int bcm2835_camera_buffer_pool_reserve_next(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int *index);

/* After the current frame is completed/aborted, promote the queued target to
 * CAPTURE and assign its generation. */
int bcm2835_camera_buffer_pool_promote_next(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int *index);

/* Return an unused next-frame reservation to FREE. */
int bcm2835_camera_buffer_pool_abort_next(
  struct bcm2835_camera_buffer_pool_s *pool);

/* Move the oldest ready frame to USER ownership. */
int bcm2835_camera_buffer_pool_take_ready(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int *index);
int bcm2835_camera_buffer_pool_release(
  struct bcm2835_camera_buffer_pool_s *pool, unsigned int index);

/* Healthy close requires no capture and every buffer FREE. */
int bcm2835_camera_buffer_pool_close(
  struct bcm2835_camera_buffer_pool_s *pool);
