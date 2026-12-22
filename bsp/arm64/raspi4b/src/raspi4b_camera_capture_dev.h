/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_capture_dev.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2835_camera_capture_dev.h"
#include "raspi4b_camera_capture.h"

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
