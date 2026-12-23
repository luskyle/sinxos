#pragma once

#include <stdint.h>
#include <sinxos/fs/fs.h>

#define BCM2835_CAMERA_CAPTURE_IOCTL_STATUS (0x3700u + 0x00e0u)
#define BCM2835_CAMERA_CAPTURE_IOCTL_RECOVER (0x3700u + 0x00e1u)

#define BCM2835_CAMERA_CAPTURE_DEV_IDLE 0u
#define BCM2835_CAMERA_CAPTURE_DEV_FAULT 3u

struct bcm2835_camera_capture_dev_s
{
  int reserved;
};

struct bcm2835_camera_capture_dev_status_s
{
  uint32_t state;
  uint32_t size_bytes;
  uint32_t offset;
  int32_t last_error;
  uint32_t opens;
};
