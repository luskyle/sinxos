/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_capture_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_camera_capture_dev.h"

static bool capture_dev_linked(
  const struct raspi4b_camera_capture_dev_s *binding)
{
  return binding != NULL && binding->identity == binding && binding->ready &&
         binding->camera != NULL && binding->unicam != NULL &&
         binding->pool != NULL && binding->csi_index < 2u;
}

static bool capture_dev_available(
  const struct raspi4b_camera_capture_dev_s *binding)
{
  return capture_dev_linked(binding) && !binding->fault;
}

static int capture_dev_frame(void *context, unsigned int poll_limit,
                             struct bcm2835_camera_capture_dev_frame_s *frame)
{
  struct raspi4b_camera_capture_dev_s *binding = context;
  struct bcm2835_unicam_frame_s unicam_frame;
  unsigned int index;
  int ret;

  if (!capture_dev_available(binding) || frame == NULL || poll_limit == 0)
    {
      return -EINVAL;
    }
  if (binding->user_index >= 0 || binding->capture.active ||
      binding->pool->capturing >= 0)
    {
      return -EBUSY;
    }

  ret = raspi4b_camera_capture_start_pool(&binding->capture, binding->pool);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  ret = raspi4b_camera_capture_wait(&binding->capture, poll_limit,
                                    &unicam_frame);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  ret = bcm2835_camera_buffer_pool_take_ready(binding->pool, &index);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  binding->user_index = (int)index;
  ret = raspi4b_camera_capture_stop(&binding->capture);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }

  frame->cpu_address = binding->pool->buffers[index].cpu_address;
  frame->size_bytes = binding->pool->buffers[index].size;
  return 0;
}

static int capture_dev_release(void *context)
{
  struct raspi4b_camera_capture_dev_s *binding = context;
  int ret;

  if (!capture_dev_available(binding) || binding->user_index < 0 ||
      binding->capture.active)
    {
      return -EINVAL;
    }
  ret = bcm2835_camera_buffer_pool_release(binding->pool,
                                            (unsigned int)binding->user_index);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  binding->user_index = -1;
  return 0;
}

static int capture_dev_recover_capture(
  struct raspi4b_camera_capture_dev_s *binding)
{
  int ret;

  if (binding->capture.identity == NULL)
    {
      return 0;
    }
  if (binding->unicam->ready)
    {
      return raspi4b_camera_capture_recover_close(&binding->capture);
    }

  /* A prior recover_close can close Unicam and then fail to abort the pool.
   * Resume from that retained stage without calling recover_close on the
   * already-cleared Unicam session. */
  if (binding->camera->sensor.ready)
    {
      ret = bcm2835_camera_sensor_recover_stream_off(
        &binding->camera->sensor);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (binding->pool->capturing >= 0)
    {
      ret = bcm2835_camera_buffer_pool_abort_capture(binding->pool);
      if (ret < 0)
        {
          return ret;
        }
    }
  memset(&binding->capture, 0, sizeof(binding->capture));
  return 0;
}

static int capture_dev_recover(void *context)
{
  struct raspi4b_camera_capture_dev_s *binding = context;
  int ret;

  if (!capture_dev_linked(binding))
    {
      return -EINVAL;
    }

  if (binding->capture.identity == &binding->capture)
    {
      ret = capture_dev_recover_capture(binding);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  else if (binding->camera->sensor.ready &&
           (binding->camera->sensor.configured ||
            binding->camera->sensor.streaming ||
            binding->camera->sensor.fault))
    {
      ret = bcm2835_camera_sensor_recover_stream_off(
        &binding->camera->sensor);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }

  if (binding->user_index >= 0)
    {
      ret = bcm2835_camera_buffer_pool_release(
        binding->pool, (unsigned int)binding->user_index);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
      binding->user_index = -1;
    }

  if (!binding->unicam->ready)
    {
      ret = raspi4b_unicam_initialize(binding->unicam, binding->csi_index);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  if (!binding->camera->sensor.configured)
    {
      ret = raspi4b_camera_probe_configure(binding->camera, binding->mode);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  if (binding->capture.identity == NULL)
    {
      ret = raspi4b_camera_capture_initialize(
        &binding->capture, binding->camera, binding->unicam);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }

  binding->fault = false;
  return 0;
}

static const struct bcm2835_camera_capture_dev_ops_s
  g_raspi4b_camera_capture_dev_ops =
{
  .frame = capture_dev_frame,
  .release = capture_dev_release,
  .recover = capture_dev_recover
};

int raspi4b_camera_capture_dev_initialize(
  struct raspi4b_camera_capture_dev_s *binding,
  struct raspi4b_camera_probe_s *camera,
  struct raspi4b_unicam_s *unicam,
  struct bcm2835_camera_buffer_pool_s *pool)
{
  const struct bcm2835_camera_sensor_mode_s *mode;
  int ret;

  if (binding == NULL || camera == NULL || unicam == NULL || pool == NULL ||
      binding->identity != NULL || camera->identity != camera ||
      !camera->ready || !camera->identified || camera->fault ||
      !camera->sensor.configured || camera->sensor.fault ||
      camera->resources.type != camera->sensor.type ||
      unicam->identity != unicam || !unicam->ready ||
      unicam->device.fault || unicam->device.core.fault ||
      unicam->device.active || unicam->device.core.active ||
      unicam->device.core.owned || unicam->csi_index >= 2u ||
      pool->identity != pool || !pool->ready)
    {
      return -EINVAL;
    }
  ret = bcm2835_camera_sensor_mode(camera->sensor.type, &mode);
  if (ret < 0 || mode == NULL ||
      memcmp(mode, &pool->mode, sizeof(*mode)) != 0 ||
      camera->sensor.mode != mode->mode)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  memset(binding, 0, sizeof(*binding));
  binding->identity = binding;
  binding->camera = camera;
  binding->unicam = unicam;
  binding->pool = pool;
  binding->mode = mode->mode;
  binding->csi_index = unicam->csi_index;
  binding->user_index = -1;
  ret = raspi4b_camera_capture_initialize(&binding->capture, camera, unicam);
  if (ret < 0)
    {
      memset(binding, 0, sizeof(*binding));
      return ret;
    }
  binding->ready = true;
  return 0;
}

const struct bcm2835_camera_capture_dev_ops_s *
raspi4b_camera_capture_dev_ops(void)
{
  return &g_raspi4b_camera_capture_dev_ops;
}

int raspi4b_camera_capture_dev_uninitialize(
  struct raspi4b_camera_capture_dev_s *binding)
{
  if (!capture_dev_linked(binding))
    {
      return -ENODEV;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (binding->user_index >= 0 || binding->capture.active ||
      binding->pool->capturing >= 0)
    {
      return -EBUSY;
    }
  memset(binding, 0, sizeof(*binding));
  return 0;
}
