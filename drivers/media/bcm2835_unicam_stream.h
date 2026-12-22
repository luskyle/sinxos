/****************************************************************************
 * drivers/media/bcm2835_unicam_stream.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcm2835_camera_buffers.h"
#include "bcm2835_unicam_device.h"
#include "bcm2835_unicam_irq.h"

#define BCM2835_UNICAM_STREAM_EVENTS \
  (BCM2835_UNICAM_IRQ_FS | BCM2835_UNICAM_IRQ_FE | \
   BCM2835_UNICAM_IRQ_IBOB)

struct bcm2835_unicam_stream_config_s
{
  struct bcm2835_unicam_device_s *device;
  struct bcm2835_unicam_irq_s *irq;
  struct bcm2835_camera_buffer_pool_s *pool;
  uintptr_t dummy_cpu;
  uint32_t dummy_dma;
};

/* Continuous FRAME_START/FRAME_END scheduler mirroring the BCM2835 Unicam
 * double-buffer contract: the current buffer is already programmed, FS writes
 * the following IBSA0/IBEA0 target, and FE validates/retires the current
 * frame before promoting that next target. When no FREE user buffer exists,
 * FS programs the caller-owned dummy window. Service processes FE before FS
 * when both arrive together. */
struct bcm2835_unicam_stream_s
{
  struct bcm2835_unicam_stream_s *identity;
  struct bcm2835_unicam_device_s *device;
  struct bcm2835_unicam_irq_s *irq;
  struct bcm2835_camera_buffer_pool_s *pool;
  uintptr_t dummy_cpu;
  uint32_t dummy_dma;
  uint32_t frame_bytes;
  uint64_t start_events;
  uint64_t end_events;
  uint64_t real_frames;
  uint64_t dummy_frames;
  uint64_t dummy_targets;
  int last_error;
  bool ready;
  bool active;
  bool current_real;
  bool pending_real;
  bool fault;
};

/* Caller starts the Unicam device with the first pool CAPTURE buffer already
 * programmed, but leaves sensor streaming off and IRQ ownership stopped.
 * initialize performs no hardware or IRQ action. */
int bcm2835_unicam_stream_initialize(
  struct bcm2835_unicam_stream_s *stream,
  const struct bcm2835_unicam_stream_config_s *config);

/* Start IRQ ownership and arm FS/FE/IBOB before enabling the sensor stream. */
int bcm2835_unicam_stream_start(struct bcm2835_unicam_stream_s *stream);

/* Handle accumulated IRQ events in task context. FE is processed before FS. */
int bcm2835_unicam_stream_service(
  struct bcm2835_unicam_stream_s *stream, uint32_t events);

/* Disable/detach IRQ so the caller can stop the Unicam core and sensor in
 * their required order. A mid-frame queued target remains reserved until
 * abort() after hardware stop. */
int bcm2835_unicam_stream_stop_irq(struct bcm2835_unicam_stream_s *stream);
int bcm2835_unicam_stream_recover_irq(struct bcm2835_unicam_stream_s *stream);

/* Requires IRQ stopped and the Unicam device inactive/closed. Returns only
 * current/queued reservations to FREE; READY frames remain for the user. */
int bcm2835_unicam_stream_abort(struct bcm2835_unicam_stream_s *stream);
