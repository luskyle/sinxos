/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_capture_dev.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2835_camera_capture_dev.h"
#include "raspi4b_camera_capture.h"
#ifdef CONFIG_BCM2835_UNICAM_STREAM
#  include "sinxos/libs/clock.h"
#  include "drivers/media/bcm2835_unicam_stream.h"
#  include "raspi4b_unicam_irq.h"
#  include "sinxos/libs/semaphore.h"
#  include "sinxos/libs/wqueue.h"
#endif

struct raspi4b_camera_capture_dev_s
{
  struct raspi4b_camera_capture_dev_s *identity;
  struct raspi4b_camera_capture_s capture;
  struct raspi4b_camera_probe_s *camera;
  struct raspi4b_unicam_s *unicam;
  struct bcm2835_camera_buffer_pool_s *pool;
  enum bcm2835_camera_sensor_mode_e mode;
  unsigned int csi_index;
  int user_index;
  bool ready;
  bool fault;
#ifdef CONFIG_BCM2835_UNICAM_STREAM
  struct raspi4b_unicam_irq_s irq;
  struct bcm2835_unicam_stream_s stream;
  uintptr_t dummy_cpu;
  uint32_t dummy_dma;
  bool continuous;
  bool stream_started;
  volatile bool work_queued;
  bool wait_initialized;
  struct work_s stream_work;
  sem_t stream_wait;
  volatile uint32_t stream_waiters;
  int stream_error;
  void (*notify)(void *context, uint32_t events);
  void *notify_context;
#endif
};

/* Bind an identified/configured camera, idle Unicam, matching official-mode
 * fixed pool and the generic capture device ops. No hardware operation or
 * node registration occurs during initialization. */
int raspi4b_camera_capture_dev_initialize(
  struct raspi4b_camera_capture_dev_s *binding,
  struct raspi4b_camera_probe_s *camera,
  struct raspi4b_unicam_s *unicam,
  struct bcm2835_camera_buffer_pool_s *pool);

/* The returned table is stateless; binding is the callback context and must
 * outlive the registered character device. */
const struct bcm2835_camera_capture_dev_ops_s *
raspi4b_camera_capture_dev_ops(void);

/* Healthy teardown clears only the binding wrapper. It requires an idle
 * capture, no pending USER buffer, a healthy fixed pool and no retained fault. */
int raspi4b_camera_capture_dev_uninitialize(
  struct raspi4b_camera_capture_dev_s *binding);

/* Stop an active continuous stream before uninitialize. In legacy mode this
 * is equivalent to raspi4b_camera_capture_close(). */
int raspi4b_camera_capture_dev_close(
  struct raspi4b_camera_capture_dev_s *binding);

#ifdef CONFIG_BCM2835_UNICAM_STREAM
/* Enable persistent FRAME_START/FRAME_END streaming driven by IRQ134/135.
 * The dummy window is one frame and is never exposed as USER data. */
int raspi4b_camera_capture_dev_stream_initialize(
  struct raspi4b_camera_capture_dev_s *binding,
  struct raspi4b_camera_probe_s *camera,
  struct raspi4b_unicam_s *unicam,
  struct bcm2835_camera_buffer_pool_s *pool,
  uintptr_t dummy_cpu, uint32_t dummy_dma);
#endif
