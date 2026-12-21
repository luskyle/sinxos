/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_device.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/i2c/i2c_master.h"
#include "sinxos/string.h"

#include "raspi4b_i2c_device.h"

static bool wraps(const void *pointer, size_t size)
{
  return (uintptr_t)pointer > UINTPTR_MAX - size;
}

static bool overlaps(const void *left, size_t left_size,
                     const void *right, size_t right_size)
{
  return (uintptr_t)left < (uintptr_t)right + right_size &&
         (uintptr_t)right < (uintptr_t)left + left_size;
}

int raspi4b_i2c_device_initialize(
  struct raspi4b_i2c_device_s *device,
  const struct raspi4b_i2c_bus_config_s *config)
{
  int ret;
  int cleanup;

  if (device == NULL || config == NULL ||
      wraps(config, sizeof(*config)) ||
      overlaps(config, sizeof(*config), device, sizeof(*device)) ||
      config->bus > 99u)
    {
      return -EINVAL;
    }
  if (device->ready || device->registered || device->bus.identity != NULL)
    {
      return -EBUSY;
    }
  memset(device, 0, sizeof(*device));
  ret = raspi4b_i2c_bus_initialize(&device->bus, config);
  if (ret < 0)
    {
      if (device->bus.identity != NULL)
        {
          device->ready = true;
        }
      return ret;
    }

  device->bus_number = config->bus;
  device->registered = true;
  device->ready = true;
  ret = i2c_register(&device->bus.device, (int)device->bus_number);
  if (ret == 0)
    {
      return 0;
    }

  device->registered = false;
  cleanup = raspi4b_i2c_bus_close(&device->bus);
  if (cleanup < 0)
    {
      return -EUCLEAN;
    }
  memset(device, 0, sizeof(*device));
  return ret;
}

static int close_device(struct raspi4b_i2c_device_s *device, bool recover)
{
  int ret;

  if (device == NULL || !device->ready)
    {
      return -ENODEV;
    }
  if (device->registered)
    {
      ret = i2c_unregister(&device->bus.device);
      if (ret != 0 && ret != -ENOENT)
        {
          return ret;
        }
      device->registered = false;
    }
  ret = recover ? raspi4b_i2c_bus_recover_close(&device->bus) :
                  raspi4b_i2c_bus_close(&device->bus);
  if (ret < 0)
    {
      return ret;
    }
  memset(device, 0, sizeof(*device));
  return 0;
}

int raspi4b_i2c_device_close(struct raspi4b_i2c_device_s *device)
{
  return close_device(device, false);
}

int raspi4b_i2c_device_recover_close(struct raspi4b_i2c_device_s *device)
{
  return close_device(device, true);
}
