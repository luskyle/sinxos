/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_capture.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2835_camera_buffers.h"
#include "drivers/media/bcm2835_unicam_device.h"
#include "raspi4b_camera_probe.h"
#include "raspi4b_unicam.h"

struct raspi4b_camera_capture_buffer_s
{
  uintptr_t cpu_address;
  uint32_t dma_address;
};

struct raspi4b_camera_capture_s
{
  struct raspi4b_camera_capture_s *identity;
  struct raspi4b_camera_probe_s *camera;
  struct raspi4b_unicam_s *unicam;
  struct bcm2835_camera_buffer_pool_s *pool;
  int buffer_index;
  bool ready;
  bool active;
  bool sensor_streaming;
  bool fault;
};

/* Bind already initialized, powered/identified/configured camera and idle
 * Unicam controller objects. No hardware operation is performed. */
int raspi4b_camera_capture_initialize(
  struct raspi4b_camera_capture_s *capture,
  struct raspi4b_camera_probe_s *camera,
  struct raspi4b_unicam_s *unicam);

/* Derive the exact Unicam mode from the configured sensor mode, start the
 * receiver first, then enable sensor streaming. Sensor-start failure stops the
 * receiver and retains FAULT for explicit recovery. */
int raspi4b_camera_capture_start(
  struct raspi4b_camera_capture_s *capture,
  const struct raspi4b_camera_capture_buffer_s *buffer);

/* Split start used by the continuous stream: power/program Unicam first,
 * establish IRQ/double-buffer state, then enable the sensor stream. */
int raspi4b_camera_capture_start_receiver(
  struct raspi4b_camera_capture_s *capture,
  const struct raspi4b_camera_capture_buffer_s *buffer);
int raspi4b_camera_capture_start_sensor(
  struct raspi4b_camera_capture_s *capture);

/* Reserve the next FREE frame from an official-mode fixed pool, start it, and
 * move a completed frame to the pool's FIFO ready queue. Acquisition/start
 * failures retain capture ownership until recover_close closes the hardware
 * and aborts the frame. */
int raspi4b_camera_capture_start_pool(
  struct raspi4b_camera_capture_s *capture,
  struct bcm2835_camera_buffer_pool_s *pool);

int raspi4b_camera_capture_wait(
  struct raspi4b_camera_capture_s *capture, unsigned int poll_limit,
  struct bcm2835_unicam_frame_s *frame);

/* Disable sensor streaming before stopping the receiver. Either failure keeps
 * the transaction active/faulted until recover_close. */
int raspi4b_camera_capture_stop(
  struct raspi4b_camera_capture_s *capture);

int raspi4b_camera_capture_close(
  struct raspi4b_camera_capture_s *capture);

/* Explicit sensor standby followed by Unicam recover/close. Success clears the
 * capture wrapper; the caller owns and may reinitialize the closed components. */
int raspi4b_camera_capture_recover_close(
  struct raspi4b_camera_capture_s *capture);
