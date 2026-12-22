/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_capture.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_camera_capture.h"

static bool capture_valid(const struct raspi4b_camera_capture_s *capture)
{
  return capture != NULL && capture->identity == capture && capture->ready &&
         capture->camera != NULL && capture->unicam != NULL;
}

int raspi4b_camera_capture_initialize(
  struct raspi4b_camera_capture_s *capture,
  struct raspi4b_camera_probe_s *camera,
  struct raspi4b_unicam_s *unicam)
{
  struct raspi4b_camera_capture_s local;

  if (capture == NULL || camera == NULL || unicam == NULL ||
      camera->identity != camera || !camera->ready || !camera->identified ||
      camera->fault || !camera->sensor.configured ||
      camera->sensor.streaming || camera->sensor.fault ||
      unicam->identity != unicam || !unicam->ready ||
      unicam->device.fault || unicam->device.core.fault ||
      unicam->device.active || unicam->device.core.active ||
      unicam->device.core.owned)
    {
      return -EINVAL;
    }
  if (capture->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.identity = capture;
  local.camera = camera;
  local.unicam = unicam;
  local.ready = true;
  *capture = local;
  return 0;
}

int raspi4b_camera_capture_start(
  struct raspi4b_camera_capture_s *capture,
  const struct raspi4b_camera_capture_buffer_s *buffer)
{
  const struct bcm2835_camera_sensor_mode_s *mode;
  struct bcm2835_unicam_capture_config_s config;
  int ret;

  if (!capture_valid(capture) || buffer == NULL)
    {
      return -EINVAL;
    }
  if (capture->fault)
    {
      return -EUCLEAN;
    }
  if (capture->active || capture->camera->sensor.streaming ||
      capture->unicam->device.active)
    {
      return -EBUSY;
    }
  if (!capture->camera->sensor.configured ||
      capture->camera->resources.type != capture->camera->sensor.type)
    {
      return -ENODEV;
    }
  ret = bcm2835_camera_sensor_mode(capture->camera->sensor.type, &mode);
  if (ret < 0 || mode == NULL || mode->mode != capture->camera->sensor.mode)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  memset(&config, 0, sizeof(config));
  config.width = mode->width;
  config.height = mode->height;
  config.stride = mode->stride;
  config.dma_address = buffer->dma_address;
  config.cpu_address = buffer->cpu_address;
  config.data_lanes = mode->data_lanes;
  config.data_type = mode->data_type;
  config.unpack = mode->unpack;
  config.pack = mode->pack;
  config.clock_continuous = !mode->clock_noncontinuous;

  ret = raspi4b_unicam_start(capture->unicam, &config);
  if (ret < 0)
    {
      capture->fault = true;
      return ret;
    }
  ret = bcm2835_camera_sensor_set_stream(&capture->camera->sensor, true);
  if (ret < 0)
    {
      int stop = raspi4b_unicam_stop(capture->unicam);

      capture->fault = true;
      return ret < 0 ? ret : stop;
    }
  capture->active = true;
  return 0;
}

int raspi4b_camera_capture_wait(
  struct raspi4b_camera_capture_s *capture, unsigned int poll_limit,
  struct bcm2835_unicam_frame_s *frame)
{
  int ret;

  if (!capture_valid(capture) || frame == NULL)
    {
      return -EINVAL;
    }
  if (capture->fault)
    {
      return -EUCLEAN;
    }
  if (!capture->active)
    {
      return -ENODATA;
    }
  ret = raspi4b_unicam_wait(capture->unicam, poll_limit, frame);
  if (capture->unicam->device.fault ||
      capture->unicam->device.core.fault)
    {
      capture->fault = true;
    }
  return ret;
}

int raspi4b_camera_capture_stop(
  struct raspi4b_camera_capture_s *capture)
{
  int ret;

  if (!capture_valid(capture) || !capture->active)
    {
      return -EINVAL;
    }
  if (capture->fault)
    {
      return -EUCLEAN;
    }
  ret = bcm2835_camera_sensor_set_stream(&capture->camera->sensor, false);
  if (ret < 0)
    {
      capture->fault = true;
      return ret;
    }
  ret = raspi4b_unicam_stop(capture->unicam);
  if (ret < 0)
    {
      capture->fault = true;
      return ret;
    }
  capture->active = false;
  return 0;
}

int raspi4b_camera_capture_close(
  struct raspi4b_camera_capture_s *capture)
{
  if (!capture_valid(capture))
    {
      return -ENODEV;
    }
  if (capture->fault)
    {
      return -EUCLEAN;
    }
  if (capture->active)
    {
      int ret = raspi4b_camera_capture_stop(capture);

      if (ret < 0)
        {
          return ret;
        }
    }
  memset(capture, 0, sizeof(*capture));
  return 0;
}

int raspi4b_camera_capture_recover_close(
  struct raspi4b_camera_capture_s *capture)
{
  int ret;

  if (!capture_valid(capture))
    {
      return -ENODEV;
    }
  if (capture->camera->sensor.ready)
    {
      ret = bcm2835_camera_sensor_recover_stream_off(
        &capture->camera->sensor);
      if (ret < 0)
        {
          capture->fault = true;
          return ret;
        }
    }
  ret = raspi4b_unicam_recover_close(capture->unicam);
  if (ret < 0)
    {
      capture->fault = true;
      return ret;
    }
  memset(capture, 0, sizeof(*capture));
  return 0;
}
