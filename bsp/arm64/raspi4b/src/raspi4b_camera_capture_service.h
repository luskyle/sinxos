/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_capture_service.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2835_camera_buffers.h"
#include "drivers/media/bcm2835_camera_capture_dev.h"
#include "raspi4b_camera_capture_dev.h"
#include "raspi4b_camera_probe.h"
#include "raspi4b_unicam.h"

#define RASPI4B_CAMERA_CAPTURE_SERVICE_PARENT_MIN_HZ 250000000u
#define RASPI4B_CAMERA_CAPTURE_SERVICE_PARENT_MAX_HZ 500000000u
#define RASPI4B_CAMERA_CAPTURE_SERVICE_DEFAULT_FRAMES 2u
#define RASPI4B_CAMERA_CAPTURE_SERVICE_CSI_AUTO 0xffu

struct raspi4b_camera_capture_service_config_s
{
  uint32_t parent_minimum_hz;
  uint32_t parent_maximum_hz;
  unsigned int csi_index;
  unsigned int frame_count;
  const char *path;
};

struct raspi4b_camera_capture_service_s
{
  struct raspi4b_camera_capture_service_s *identity;
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct bcm2835_camera_buffer_pool_s pool;
  struct raspi4b_camera_capture_dev_s binding;
  struct bcm2835_camera_capture_dev_s device;
  void *workspace;
  uintptr_t dummy_cpu;
  uint32_t dummy_dma;
  char path[32];
  uint32_t workspace_size;
  uint32_t parent_minimum_hz;
  uint32_t parent_maximum_hz;
  unsigned int csi_index;
  unsigned int frame_count;
  int last_error;
  bool ready;
  bool fault;
};

/* Explicitly bring up one selected camera pipeline. Parsing and all
 * workspace checks precede probe power/I2C access; the fixed identity-mapped
 * CPU/DMA workspace owns frame_count user frames plus one internal dummy
 * frame. The first read starts continuous IRQ/double-buffer streaming and
 * later reads consume READY frames; close stops IRQ before sensor/core. No
 * boot call is made here. */
int raspi4b_camera_capture_service_start(
  struct raspi4b_camera_capture_service_s *service,
  const struct raspi4b_camera_capture_service_config_s *config);

/* Healthy close unregisters the node first, then closes capture, pool,
 * Unicam and the camera probe before freeing workspace. Any failure retains
 * the remaining objects for recover_close. */
int raspi4b_camera_capture_service_close(
  struct raspi4b_camera_capture_service_s *service);

/* Idempotent cleanup for partial start or retained FAULT. An open descriptor
 * or unconfirmed lower-layer ownership stops cleanup without freeing memory. */
int raspi4b_camera_capture_service_recover_close(
  struct raspi4b_camera_capture_service_s *service);
