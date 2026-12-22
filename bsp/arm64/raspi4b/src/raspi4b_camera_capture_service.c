/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_capture_service.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/string.h"

#include "raspi4b_camera_capture_service.h"

#define CAMERA_WORKSPACE_ALIGNMENT 32u

static bool service_linked(
  const struct raspi4b_camera_capture_service_s *service)
{
  return service != NULL && service->identity == service;
}

static int service_fail(struct raspi4b_camera_capture_service_s *service,
                        int ret)
{
  service->fault = true;
  service->last_error = ret;
  return ret;
}

static int service_workspace(
  struct raspi4b_camera_capture_service_s *service,
  const struct bcm2835_camera_sensor_mode_s *mode)
{
  uint64_t frame_bytes = (uint64_t)mode->stride * mode->height;
  uint64_t pool_bytes = frame_bytes * service->frame_count;
  uint64_t size = pool_bytes + frame_bytes;
  uintptr_t address;
  void *memory;

  if (size == 0 || size > UINT32_MAX || size > SIZE_MAX)
    {
      return -ERANGE;
    }
  memory = kmm_memalign(CAMERA_WORKSPACE_ALIGNMENT, (size_t)size);
  if (memory == NULL)
    {
      return -ENOMEM;
    }
  address = (uintptr_t)memory;
  if ((address % CAMERA_WORKSPACE_ALIGNMENT) != 0 || address == 0 ||
      address > UINTPTR_MAX - (uintptr_t)size ||
      (uint64_t)address + size > UINT32_MAX)
    {
      kmm_free(memory);
      return -ERANGE;
    }
  service->workspace = memory;
  service->workspace_size = (uint32_t)size;
  service->dummy_cpu = address + (uintptr_t)pool_bytes;
  service->dummy_dma = (uint32_t)service->dummy_cpu;
  return 0;
}

int raspi4b_camera_capture_service_recover_close(
  struct raspi4b_camera_capture_service_s *service)
{
  int ret;

  if (!service_linked(service))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (service->device.registered)
    {
      if (service->device.opens != 0)
        {
          return service_fail(service, -EBUSY);
        }
      if (service->device.state == BCM2835_CAMERA_CAPTURE_DEV_FAULT)
        {
          ret = bcm2835_camera_capture_dev_recover(&service->device);
          if (ret < 0)
            {
              return service_fail(service, ret);
            }
        }
      ret = bcm2835_camera_capture_dev_unregister(&service->device);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }

  if (service->binding.identity != NULL)
    {
      if (service->binding.fault)
        {
          ret = raspi4b_camera_capture_dev_ops()->recover(&service->binding);
          if (ret < 0)
            {
              return service_fail(service, ret);
            }
        }
      ret = raspi4b_camera_capture_dev_close(&service->binding);
      if (ret < 0)
        {
          service->binding.fault = true;
          return service_fail(service, ret);
        }
      ret = raspi4b_camera_capture_dev_uninitialize(&service->binding);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }

  if (service->pool.identity != NULL)
    {
      ret = bcm2835_camera_buffer_pool_close(&service->pool);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->unicam.identity != NULL)
    {
      ret = raspi4b_unicam_recover_close(&service->unicam);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->camera.identity != NULL)
    {
      ret = raspi4b_camera_probe_recover_close(&service->camera);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }

  if (service->workspace != NULL)
    {
      kmm_free(service->workspace);
      service->workspace = NULL;
    }
  memset(service, 0, sizeof(*service));
  return 0;
}

int raspi4b_camera_capture_service_start(
  struct raspi4b_camera_capture_service_s *service,
  const struct raspi4b_camera_capture_service_config_s *config)
{
  const struct bcm2835_camera_sensor_mode_s *mode;
  struct bcm2835_camera_buffer_config_s pool_config;
  uint32_t pool_size;
  int cleanup;
  int ret;

  if (service == NULL || config == NULL || config->path == NULL ||
      config->path[0] != '/' || config->parent_minimum_hz == 0 ||
      config->parent_minimum_hz > config->parent_maximum_hz ||
      (config->csi_index >= 2u &&
       config->csi_index != RASPI4B_CAMERA_CAPTURE_SERVICE_CSI_AUTO) ||
      config->frame_count < 1u ||
      config->frame_count > BCM2835_CAMERA_BUFFER_MAX ||
      strlen(config->path) >= sizeof(service->path))
    {
      return -EINVAL;
    }
  if (service->identity != NULL)
    {
      return -EBUSY;
    }

  memset(service, 0, sizeof(*service));
  service->identity = service;
  service->parent_minimum_hz = config->parent_minimum_hz;
  service->parent_maximum_hz = config->parent_maximum_hz;
  service->csi_index = config->csi_index;
  service->frame_count = config->frame_count;
  strcpy(service->path, config->path);

  ret = raspi4b_camera_probe_initialize(
    &service->camera, service->parent_minimum_hz,
    service->parent_maximum_hz);
  if (ret < 0)
    {
      goto fail;
    }
  if (service->csi_index == RASPI4B_CAMERA_CAPTURE_SERVICE_CSI_AUTO)
    {
      if (service->camera.resources.csi_index >= 2u)
        {
          ret = -EINVAL;
          goto fail;
        }
      service->csi_index = service->camera.resources.csi_index;
    }
  else if (service->camera.resources.csi_index != service->csi_index)
    {
      ret = -EINVAL;
      goto fail;
    }
  ret = bcm2835_camera_sensor_mode(service->camera.resources.type, &mode);
  if (ret < 0 || mode == NULL)
    {
      ret = ret < 0 ? ret : -EINVAL;
      goto fail;
    }
  ret = raspi4b_unicam_initialize(&service->unicam, service->csi_index);
  if (ret < 0)
    {
      goto fail;
    }
  ret = service_workspace(service, mode);
  if (ret < 0)
    {
      goto fail;
    }

  pool_size = (uint32_t)((uint64_t)mode->stride * mode->height *
                         service->frame_count);

  memset(&pool_config, 0, sizeof(pool_config));
  pool_config.cpu_base = (uintptr_t)service->workspace;
  pool_config.dma_base = (uint32_t)(uintptr_t)service->workspace;
  pool_config.workspace_size = pool_size;
  pool_config.mode = mode;
  pool_config.count = service->frame_count;
  ret = bcm2835_camera_buffer_pool_initialize(&service->pool, &pool_config);
  if (ret < 0)
    {
      goto fail;
    }

  ret = raspi4b_camera_probe_identify(&service->camera);
  if (ret < 0)
    {
      goto fail;
    }
  ret = raspi4b_camera_probe_configure(&service->camera, mode->mode);
  if (ret < 0)
    {
      goto fail;
    }
  ret = raspi4b_camera_capture_dev_stream_initialize(
    &service->binding, &service->camera, &service->unicam,
    &service->pool, service->dummy_cpu, service->dummy_dma);
  if (ret < 0)
    {
      goto fail;
    }
  ret = bcm2835_camera_capture_dev_register(
    &service->device, service->path, raspi4b_camera_capture_dev_ops(),
    &service->binding);
  if (ret < 0)
    {
      goto fail;
    }

  service->ready = true;
  return 0;

fail:
  service_fail(service, ret);
  cleanup = raspi4b_camera_capture_service_recover_close(service);
  return cleanup < 0 ? cleanup : ret;
}

int raspi4b_camera_capture_service_close(
  struct raspi4b_camera_capture_service_s *service)
{
  int ret;

  if (!service_linked(service) || !service->ready)
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (service->fault)
    {
      return -EUCLEAN;
    }

  if (service->device.registered)
    {
      ret = bcm2835_camera_capture_dev_unregister(&service->device);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->binding.identity != NULL)
    {
      ret = raspi4b_camera_capture_dev_close(&service->binding);
      if (ret < 0)
        {
          service->binding.fault = true;
          return service_fail(service, ret);
        }
      ret = raspi4b_camera_capture_dev_uninitialize(&service->binding);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->pool.identity != NULL)
    {
      ret = bcm2835_camera_buffer_pool_close(&service->pool);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->unicam.identity != NULL)
    {
      ret = raspi4b_unicam_close(&service->unicam);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }
  if (service->camera.identity != NULL)
    {
      ret = raspi4b_camera_probe_close(&service->camera);
      if (ret < 0)
        {
          return service_fail(service, ret);
        }
    }

  if (service->workspace != NULL)
    {
      kmm_free(service->workspace);
      service->workspace = NULL;
    }
  memset(service, 0, sizeof(*service));
  return 0;
}
