/****************************************************************************
 * drivers/media/bcm2835_unicam_device.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2835_unicam_device.h"

static bool device_valid(const struct bcm2835_unicam_device_s *device)
{
  return device != NULL && device->identity == device && device->ready &&
         device->core_ops != NULL && device->platform_ops != NULL;
}

static void device_idle(struct bcm2835_unicam_device_s *device)
{
  device->prepared = false;
  device->core_initialized = false;
  device->active = false;
  device->pending_rearm = false;
  device->fault = false;
  device->active_bytes = 0;
  device->pending_bytes = 0;
  memset(&device->active_config, 0, sizeof(device->active_config));
  memset(&device->pending_config, 0, sizeof(device->pending_config));
}

static int device_rollback(struct bcm2835_unicam_device_s *device,
                           int original)
{
  int ret;

  if (device->core_initialized)
    {
      if (device->core.active || device->core.owned || device->core.fault)
        {
          ret = bcm2835_unicam_recover_close(&device->core);
        }
      else
        {
          ret = bcm2835_unicam_uninitialize(&device->core);
        }
      if (ret < 0)
        {
          device->fault = true;
          return original;
        }
      device->core_initialized = false;
    }
  if (device->prepared)
    {
      ret = device->platform_ops->release(device->platform_context, true);
      if (ret < 0)
        {
          device->fault = true;
          return original;
        }
      device->prepared = false;
    }
  device_idle(device);
  return original;
}

int bcm2835_unicam_device_initialize(
  struct bcm2835_unicam_device_s *device,
  const struct bcm2835_unicam_ops_s *core_ops, void *core_context,
  uintptr_t base, size_t size, uintptr_t control_base, size_t control_size,
  unsigned int maximum_lanes,
  const struct bcm2835_unicam_device_ops_s *platform_ops,
  void *platform_context)
{
  struct bcm2835_unicam_device_s local;

  if (device == NULL || core_ops == NULL || core_ops->read32 == NULL ||
      core_ops->write32 == NULL || core_ops->barrier == NULL ||
      core_ops->relax == NULL || base == 0 || size < 0x404u ||
      control_base == 0 || control_size < 4u || maximum_lanes < 1u ||
      maximum_lanes > BCM2835_UNICAM_MAX_LANES ||
      platform_ops == NULL || platform_ops->prepare == NULL ||
      platform_ops->release == NULL || platform_ops->before_dma == NULL ||
      platform_ops->after_dma == NULL)
    {
      return -EINVAL;
    }
  if (device->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.core_ops = core_ops;
  local.core_context = core_context;
  local.platform_ops = platform_ops;
  local.platform_context = platform_context;
  local.base = base;
  local.size = size;
  local.control_base = control_base;
  local.control_size = control_size;
  local.maximum_lanes = maximum_lanes;
  local.identity = device;
  local.ready = true;
  *device = local;
  return 0;
}

int bcm2835_unicam_device_start_capture(
  struct bcm2835_unicam_device_s *device,
  const struct bcm2835_unicam_capture_config_s *config)
{
  uint32_t bytes = 0;
  int ret;

  if (!device_valid(device) || config == NULL)
    {
      return -EINVAL;
    }
  ret = bcm2835_unicam_config_validate(device->maximum_lanes, config,
                                       &bytes);
  if (ret < 0)
    {
      return ret;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }
  if (device->prepared || device->core_initialized || device->active)
    {
      return -EBUSY;
    }

  device->prepared = true;
  ret = device->platform_ops->prepare(device->platform_context);
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }

  ret = device->platform_ops->before_dma(device->platform_context,
                                         config->cpu_address,
                                         config->dma_address, bytes);
  if (ret < 0)
    {
      return device_rollback(device, ret);
    }

  ret = bcm2835_unicam_initialize(&device->core, device->core_ops,
                                  device->core_context, device->base,
                                  device->size, device->control_base,
                                  device->control_size,
                                  device->maximum_lanes);
  if (ret < 0)
    {
      return device_rollback(device, ret);
    }
  device->core_initialized = true;

  ret = bcm2835_unicam_start_capture(&device->core, config);
  if (ret < 0)
    {
      return device_rollback(device, ret);
    }
  device->active_config = *config;
  device->active_bytes = bytes;
  device->pending_rearm = false;
  device->active = true;
  return 0;
}

int bcm2835_unicam_device_wait_frame(
  struct bcm2835_unicam_device_s *device, unsigned int poll_limit,
  struct bcm2835_unicam_frame_s *frame)
{
  struct bcm2835_unicam_frame_s local;
  int ret;

  if (!device_valid(device) || frame == NULL || poll_limit == 0 ||
      !device->active || !device->prepared || !device->core_initialized)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }

  ret = bcm2835_unicam_wait_frame(&device->core, poll_limit, &local);
  if (ret < 0)
    {
      if (device->core.fault)
        {
          device->fault = true;
        }
      return ret;
    }

  ret = device->platform_ops->after_dma(device->platform_context,
                                        device->active_config.cpu_address,
                                        device->active_config.dma_address,
                                        device->active_bytes);
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
  *frame = local;
  return 0;
}

int bcm2835_unicam_device_complete_frame(
  struct bcm2835_unicam_device_s *device,
  struct bcm2835_unicam_frame_s *frame)
{
  struct bcm2835_unicam_frame_s local;
  int ret;

  if (!device_valid(device) || frame == NULL || !device->active ||
      !device->prepared || !device->core_initialized)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }

  ret = bcm2835_unicam_complete_frame(&device->core, &local);
  if (ret < 0)
    {
      if (device->core.fault)
        {
          device->fault = true;
        }
      return ret;
    }

  ret = device->platform_ops->after_dma(device->platform_context,
                                        device->active_config.cpu_address,
                                        device->active_config.dma_address,
                                        device->active_bytes);
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
  *frame = local;
  return 0;
}

int bcm2835_unicam_device_program_next(
  struct bcm2835_unicam_device_s *device,
  const struct bcm2835_unicam_capture_config_s *config)
{
  uint32_t bytes = 0;
  int ret;

  if (!device_valid(device) || config == NULL || !device->active ||
      !device->prepared || !device->core_initialized)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }
  if (device->pending_rearm)
    {
      return -EBUSY;
    }
  if (config->width != device->active_config.width ||
      config->height != device->active_config.height ||
      config->stride != device->active_config.stride ||
      config->data_lanes != device->active_config.data_lanes ||
      config->data_type != device->active_config.data_type ||
      config->unpack != device->active_config.unpack ||
      config->pack != device->active_config.pack ||
      config->clock_continuous != device->active_config.clock_continuous)
    {
      return -EINVAL;
    }
  ret = bcm2835_unicam_config_validate(device->maximum_lanes, config,
                                       &bytes);
  if (ret < 0)
    {
      return ret;
    }
  ret = device->platform_ops->before_dma(device->platform_context,
                                        config->cpu_address,
                                        config->dma_address, bytes);
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
  ret = bcm2835_unicam_program_next(&device->core, config);
  if (ret < 0)
    {
      if (device->core.fault)
        {
          device->fault = true;
        }
      return ret;
    }
  device->pending_config = *config;
  device->pending_bytes = bytes;
  device->pending_rearm = true;
  return 0;
}

int bcm2835_unicam_device_promote_next(
  struct bcm2835_unicam_device_s *device)
{
  int ret;

  if (!device_valid(device) || !device->active || !device->prepared ||
      !device->core_initialized)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }
  if (!device->pending_rearm)
    {
      return -ENODATA;
    }
  ret = bcm2835_unicam_promote_next(&device->core);
  if (ret < 0)
    {
      if (device->core.fault)
        {
          device->fault = true;
        }
      return ret;
    }
  device->active_config = device->pending_config;
  device->active_bytes = device->pending_bytes;
  device->pending_rearm = false;
  return 0;
}

int bcm2835_unicam_device_stop_capture(
  struct bcm2835_unicam_device_s *device)
{
  int ret;

  if (!device_valid(device) || !device->active || !device->prepared ||
      !device->core_initialized)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }

  ret = bcm2835_unicam_stop_capture(&device->core);
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
  ret = device->platform_ops->release(device->platform_context, false);
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
  device->prepared = false;
  ret = bcm2835_unicam_uninitialize(&device->core);
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
  device_idle(device);
  return 0;
}

int bcm2835_unicam_device_close(struct bcm2835_unicam_device_s *device)
{
  int ret;

  if (!device_valid(device))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }
  if (device->active)
    {
      ret = bcm2835_unicam_device_stop_capture(device);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (device->prepared || device->core_initialized)
    {
      device->fault = true;
      return -EUCLEAN;
    }
  memset(device, 0, sizeof(*device));
  return 0;
}

int bcm2835_unicam_device_recover_close(
  struct bcm2835_unicam_device_s *device)
{
  int ret;

  if (!device_valid(device))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (device->core_initialized)
    {
      if (device->core.active || device->core.owned || device->core.fault)
        {
          ret = bcm2835_unicam_recover_close(&device->core);
        }
      else
        {
          ret = bcm2835_unicam_uninitialize(&device->core);
        }
      if (ret < 0)
        {
          device->fault = true;
          return ret;
        }
      device->core_initialized = false;
    }
  if (device->prepared)
    {
      ret = device->platform_ops->release(device->platform_context, true);
      if (ret < 0)
        {
          device->fault = true;
          return ret;
        }
      device->prepared = false;
    }
  memset(device, 0, sizeof(*device));
  return 0;
}
