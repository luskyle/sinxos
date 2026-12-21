/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_device.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_gpio.h"
#include "raspi4b_pinctrl.h"
#include "raspi4b_pwm_device.h"

static bool valid(struct raspi4b_pwm_device_s *device)
{
  return device != NULL && device->identity == device;
}

int raspi4b_pwm_device_initialize(struct raspi4b_pwm_device_s *device,
                                  unsigned int instance,
                                  const struct raspi4b_pwm_device_config_s *config)
{
  struct raspi4b_pwm_resources_s resources;
  struct raspi4b_pwm_bus_config_s bus = { 0 };
  struct bcm2711_pinctrl_s *pinctrl;
  struct bcm2711_gpio_s *gpio;
  int ret;
  if (device == NULL || config == NULL || instance > 1u ||
      config->cprman == NULL || config->max_clock_hz == 0 ||
      config->io.read == NULL || config->io.write == NULL ||
      config->io.barrier == NULL)
    {
      return -EINVAL;
    }
  if (device->identity != NULL)
    {
      return -EBUSY;
    }
  memset(device, 0, sizeof(*device));
  device->identity = device;
  device->instance = instance;

  ret = raspi4b_pinctrl_enable_writes();
  if (ret < 0)
    {
      memset(device, 0, sizeof(*device));
      return ret;
    }
  ret = raspi4b_pinctrl_controller(&pinctrl);
  if (ret < 0 || pinctrl == NULL)
    {
      memset(device, 0, sizeof(*device));
      return ret < 0 ? ret : -ENODEV;
    }
  gpio = raspi4b_gpio_controller();
  ret = raspi4b_pwm_resources(fdt_get(), fdt_get_size(), instance,
                              &resources);
  if (ret < 0)
    {
      memset(device, 0, sizeof(*device));
      return ret;
    }
  if (config->mmio_base != resources.base ||
      config->mmio_size != resources.size || gpio == NULL ||
      (uintptr_t)gpio->base != resources.gpio_base ||
      gpio->size < resources.gpio_size ||
      gpio->size < BCM2711_PINCTRL_SIZE)
    {
      memset(device, 0, sizeof(*device));
      return -EINVAL;
    }
  for (unsigned int channel = 0; channel < RASPI4B_PWM_CHANNELS; channel++)
    {
      if ((resources.channel_mask & (1u << channel)) == 0)
        {
          continue;
        }
      bus.original[channel].pin = resources.pins[channel].pin;
      ret = bcm2711_pinctrl_read(pinctrl, resources.pins[channel].pin,
                                 &bus.original[channel].state);
      if (ret < 0)
        {
          memset(device, 0, sizeof(*device));
          return ret;
        }
    }
  ret = raspi4b_pwm_clock_initialize(&device->clock, config->cprman,
                                     config->max_clock_hz);
  if (ret < 0)
    {
      memset(device, 0, sizeof(*device));
      return ret;
    }
  bus.fdt = fdt_get();
  bus.fdt_size = fdt_get_size();
  bus.instance = instance;
  bus.mmio_base = config->mmio_base;
  bus.mmio_size = config->mmio_size;
  bus.io = config->io;
  bus.pinctrl = pinctrl;
  bus.platform = device->clock.platform;
  ret = raspi4b_pwm_bus_initialize(&device->bus, &bus);
  if (ret < 0)
    {
      if (device->bus.identity != NULL)
        {
          device->fault = true;
          return ret;
        }
      memset(device, 0, sizeof(*device));
      return ret;
    }
  device->ready = true;
  return 0;
}

int raspi4b_pwm_device_apply(struct raspi4b_pwm_device_s *device,
                             const struct bcm2711_pwm_config_s *config)
{
  if (!valid(device) || !device->ready)
    {
      return -ENODEV;
    }
  return device->fault ? -EUCLEAN :
         raspi4b_pwm_bus_apply(&device->bus, config);
}

int raspi4b_pwm_device_restore(struct raspi4b_pwm_device_s *device)
{
  if (!valid(device) || !device->ready)
    {
      return -ENODEV;
    }
  return device->fault ? -EUCLEAN : raspi4b_pwm_bus_restore(&device->bus);
}

static int close_device(struct raspi4b_pwm_device_s *device, bool recover)
{
  if (!valid(device) ||
      (!device->ready && !(recover && device->bus.identity != NULL)))
    {
      return -ENODEV;
    }
  int ret = recover ? raspi4b_pwm_bus_recover_close(&device->bus) :
                      raspi4b_pwm_bus_close(&device->bus);
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
  memset(device, 0, sizeof(*device));
  return 0;
}

int raspi4b_pwm_device_close(struct raspi4b_pwm_device_s *device)
{
  if (valid(device) && device->fault)
    {
      return -EUCLEAN;
    }
  return close_device(device, false);
}

int raspi4b_pwm_device_recover_close(struct raspi4b_pwm_device_s *device)
{
  return close_device(device, true);
}
