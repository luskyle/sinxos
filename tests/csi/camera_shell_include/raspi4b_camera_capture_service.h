#pragma once

#include <stdbool.h>
#include <stdint.h>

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
  int last_error;
  bool ready;
  bool fault;
};

int raspi4b_camera_capture_service_start(
  struct raspi4b_camera_capture_service_s *service,
  const struct raspi4b_camera_capture_service_config_s *config);
int raspi4b_camera_capture_service_close(
  struct raspi4b_camera_capture_service_s *service);
int raspi4b_camera_capture_service_recover_close(
  struct raspi4b_camera_capture_service_s *service);
