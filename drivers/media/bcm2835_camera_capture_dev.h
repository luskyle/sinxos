/****************************************************************************
 * drivers/media/bcm2835_camera_capture_dev.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/fs/ioctl.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/poll.h"
#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

/* The bounded polling budget is deliberately owned by the device layer so a
 * synchronous read cannot wait forever for a missing sensor frame. */
#define BCM2835_CAMERA_CAPTURE_DEV_DEFAULT_POLL_LIMIT 100000u

/* Private V4L2-number-space extensions used until the full video streaming
 * ABI is available. STATUS is read-only. RECOVER is idempotent on a healthy
 * device and performs one explicit backend recovery transaction on FAULT. */
#define BCM2835_CAMERA_CAPTURE_IOCTL_STATUS _VIDIOC(0x00e0)
#define BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER _VIDIOC(0x00e1)

#define BCM2835_CAMERA_CAPTURE_DEV_EVENT_READY (1u << 0)
#define BCM2835_CAMERA_CAPTURE_DEV_EVENT_FAULT (1u << 1)

enum bcm2835_camera_capture_dev_state_e
{
  BCM2835_CAMERA_CAPTURE_DEV_IDLE = 0,
  BCM2835_CAMERA_CAPTURE_DEV_READING = 1,
  BCM2835_CAMERA_CAPTURE_DEV_DRAINED = 2,
  BCM2835_CAMERA_CAPTURE_DEV_FAULT = 3,
  BCM2835_CAMERA_CAPTURE_DEV_MAPPED = 4
};

/* One completed, hardware-stopped frame owned by the device until release().
 * cpu_address names the first byte of the full fixed-size frame. */
struct bcm2835_camera_capture_dev_frame_s
{
  uintptr_t cpu_address;
  uint32_t size_bytes;
};

struct bcm2835_camera_capture_dev_status_s
{
  uint32_t state;
  uint32_t size_bytes;
  uint32_t offset;
  int32_t last_error;
  uint32_t opens;
};

struct bcm2835_camera_capture_dev_ops_s
{
  /* Capture at most one frame with bounded polling, stop the camera pipeline
   * before returning, and transfer a completed frame to USER ownership. */
  int (*frame)(void *context, unsigned int poll_limit,
               struct bcm2835_camera_capture_dev_frame_s *frame);

  /* Release the USER frame previously returned by frame() to the backend. */
  int (*release)(void *context);

  /* Recover retained hardware and pending USER ownership, then leave the
   * backend ready for another frame() call. */
  int (*recover)(void *context);

  /* Optional nonblocking readiness query for poll(). Positive means one
   * frame is queued, zero means none and negative reports a backend error. */
  int (*ready)(void *context);

  /* Optional notification hook. The device supplies a callback that may run
   * from ISR context; the backend must not call it under a lock that blocks
   * the device. */
  void (*set_notify)(void *context,
                     void (*notify)(void *context, uint32_t events),
                     void *notify_context);
};

struct bcm2835_camera_capture_dev_s
{
  struct bcm2835_camera_capture_dev_s *identity;
  mutex_t lock;
  const struct bcm2835_camera_capture_dev_ops_s *ops;
  void *context;
  char path[32];
  struct bcm2835_camera_capture_dev_frame_s frame;
  uintptr_t map_address;
  size_t map_length;
  uint32_t offset;
  uint32_t opens;
  int32_t last_error;
  struct pollfd *poll;
  enum bcm2835_camera_capture_dev_state_e state;
  bool notified;
  bool registered;
};

/* Register one read-only 0444 node. The backend is not called until read()
 * or explicit RECOVER. On failure the device object is cleared. */
int bcm2835_camera_capture_dev_register(
  struct bcm2835_camera_capture_dev_s *dev, const char *path,
  const struct bcm2835_camera_capture_dev_ops_s *ops, void *context);

/* Unregister only a healthy idle device with no open files. Open files return
 * -EBUSY; retained FAULT returns -EUCLEAN; a VFS unregister failure preserves
 * the registered object so the caller can inspect or retry it. */
int bcm2835_camera_capture_dev_unregister(
  struct bcm2835_camera_capture_dev_s *dev);

/* Recover without requiring a file descriptor after a retained FAULT.
 * Healthy devices return 0 without calling the backend. */
int bcm2835_camera_capture_dev_recover(
  struct bcm2835_camera_capture_dev_s *dev);

/* Backend-to-device readiness/fault notification. Safe from ISR context. */
void bcm2835_camera_capture_dev_signal(
  struct bcm2835_camera_capture_dev_s *dev, uint32_t events);
