/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_bus.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "drivers/i2c/bcm2711_bsc_internal.h"
#include "raspi4b_i2c_bus.h"

static bool valid(struct raspi4b_i2c_bus_s *bus)
{
  return bus != NULL && bus->identity == bus;
}

static int bus_transfer(struct i2c_master_s *device,
                         struct i2c_msg_s *messages, int count)
{
  struct raspi4b_i2c_bus_s *bus = (struct raspi4b_i2c_bus_s *)device;
  int i;
  if (!valid(bus))
    {
      return -ENODEV;
    }
  if (bus->fault)
    {
      return -EUCLEAN;
    }
  if (!bus->ready)
    {
      return -ENODEV;
    }
  if (messages == NULL || count <= 0 ||
      (unsigned int)count > BCM2711_BSC_MAX_MESSAGES)
    {
      return count > (int)BCM2711_BSC_MAX_MESSAGES ? -E2BIG : -EINVAL;
    }
  for (i = 0; i < count; i++)
    {
      if (messages[i].frequency > bus->resources.frequency)
        {
          return -ERANGE;
        }
    }
  return I2C_TRANSFER(&bus->master.device, messages, count);
}

static int bus_setup(struct i2c_master_s *device)
{
  struct raspi4b_i2c_bus_s *bus = (struct raspi4b_i2c_bus_s *)device;
  if (!valid(bus))
    {
      return -ENODEV;
    }
  return bus->fault ? -EUCLEAN : !bus->ready ? -ENODEV :
         I2C_SETUP(&bus->master.device);
}

static int bus_shutdown(struct i2c_master_s *device)
{
  return valid((struct raspi4b_i2c_bus_s *)device) ? -EPERM : -ENODEV;
}

#ifdef CONFIG_I2C_RESET
static int bus_reset(struct i2c_master_s *device)
{
  return valid((struct raspi4b_i2c_bus_s *)device) ? -ENOTSUP : -ENODEV;
}
#endif

static const struct i2c_ops_s g_bus_ops =
{
  .transfer = bus_transfer,
  .setup = bus_setup,
  .shutdown = bus_shutdown,
#ifdef CONFIG_I2C_RESET
  .reset = bus_reset,
#endif
};

static int close_resources(struct raspi4b_i2c_bus_s *bus, bool recover)
{
  int ret;
  bus->ready = false;
  if (bus->master.identity != NULL)
    {
      if (bus->master.lock_fault)
        {
          return -EUCLEAN;
        }
      if (bus->master.core.fault)
        {
          if (!recover)
            {
              return -EUCLEAN;
            }
          ret = bcm2711_bsc_master_recover(&bus->master);
          if (ret < 0)
            {
              return ret;
            }
        }
      ret = bcm2711_bsc_master_uninitialize(&bus->master);
      if (ret < 0)
        {
          return ret;
        }
    }
  /* BSC must be confirmed stopped and detached before touching its pins.
   * Never release the clock/controller guarantee on an uncertain BSC stop.
   */
  if (bus->pins.active)
    {
      if (!recover)
        {
          ret = bcm2711_pinctrl_check(&bus->pins);
          if (ret < 0)
            {
              return ret;
            }
        }
      ret = bcm2711_pinctrl_restore(&bus->pins);
      if (ret < 0)
        {
          return ret;
        }
      ret = bcm2711_pinctrl_release(&bus->pins);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (bus->platform_started)
    {
      ret = bus->platform.release(bus->platform.context);
      if (ret != 0)
        {
          return ret < 0 ? ret : -EIO;
        }
      bus->platform_started = false;
    }
  return 0;
}

static int close_bus(struct raspi4b_i2c_bus_s *bus, bool recover)
{
  int ret;
  if (!valid(bus))
    {
      return -ENODEV;
    }
  if (bus->fault && !recover)
    {
      return -EUCLEAN;
    }
  ret = close_resources(bus, recover);
  if (ret < 0)
    {
      bus->fault = true;
      bus->cleanup_error = ret;
      return -EUCLEAN;
    }
  memset(bus, 0, sizeof(*bus));
  return 0;
}

int raspi4b_i2c_bus_close(struct raspi4b_i2c_bus_s *bus)
{
  return close_bus(bus, false);
}

int raspi4b_i2c_bus_recover_close(struct raspi4b_i2c_bus_s *bus)
{
  return close_bus(bus, true);
}

int raspi4b_i2c_bus_initialize(struct raspi4b_i2c_bus_s *bus,
                               const struct raspi4b_i2c_bus_config_s *config)
{
  struct raspi4b_i2c_resources_s resources;
  struct bcm2711_bsc_master_config_s master;
  struct bcm2711_pin_config_s desired[2];
  struct bcm2711_bsc_message_s probe;
  uint32_t divider;
  uint8_t unused;
  unsigned int i;
  int cleanup;
  int ret;

  if (bus == NULL || config == NULL || config->platform.acquire == NULL ||
      config->platform.release == NULL || config->pinctrl == NULL ||
      config->pinctrl->gpio == NULL ||
      config->pinctrl->gpio->pinctrl != config->pinctrl ||
      config->io.read == NULL || config->io.write == NULL ||
      config->io.barrier == NULL || config->io.now_us == NULL ||
      config->io.relax == NULL ||
      ((config->io.enter_transition == NULL) !=
       (config->io.leave_transition == NULL)) ||
      config->poll_limit == 0 || config->poll_limit > 10000000 ||
      config->timeout_us == 0 || config->timeout_us > 1000000 ||
      config->mutex_timeout_ms == 0 || config->mutex_timeout_ms > 1000)
    {
      return -EINVAL;
    }
  if (bus->identity != NULL)
    {
      return -EBUSY;
    }
  ret = raspi4b_i2c_resources(config->fdt, config->fdt_size, config->bus,
                              &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (config->mmio_base != resources.base ||
      config->mmio_size != resources.size ||
      (uintptr_t)config->pinctrl->gpio->base != resources.gpio_base ||
      config->pinctrl->gpio->size < resources.gpio_size ||
      config->pinctrl->gpio->size < BCM2711_PINCTRL_SIZE)
    {
      return -EINVAL;
    }
  for (i = 0; i < 2; i++)
    {
      const struct bcm2711_pin_config_s *original = &config->original[i];
      if (original->pin != resources.pins[i].pin ||
          original->state.function > BCM2711_PIN_ALT3 ||
          original->state.pull > BCM2711_PIN_PULL_DOWN ||
          (original->state.function == BCM2711_PIN_OUTPUT &&
           !original->state.latch_known))
        {
          return -EINVAL;
        }
      desired[i] = *original;
      desired[i].state.function = resources.pins[i].function;
      if (resources.pins[i].pull_present)
        {
          desired[i].state.pull = resources.pins[i].pull;
        }
    }

  bus->identity = bus;
  bus->resources = resources;
  bus->platform = config->platform;
  bus->platform_started = true; /* Includes partial acquisition failures. */
  ret = bus->platform.acquire(bus->platform.context, &bus->resources,
                               &bus->range);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0 && (bus->range.minimum_hz == 0 ||
                  bus->range.minimum_hz > bus->range.maximum_hz))
    {
      ret = -ERANGE;
    }
  master = (struct bcm2711_bsc_master_config_s)
  {
    .ops = config->io,
    .parent_hz = bus->range.maximum_hz,
    .poll_limit = config->poll_limit,
    .timeout_us = config->timeout_us,
    .mutex_timeout_ms = config->mutex_timeout_ms
  };
  if (ret == 0)
    {
      ret = bus->range.minimum_hz == bus->range.maximum_hz ?
            bcm2711_bsc_master_initialize(&bus->master, &master) :
            bcm2711_bsc_master_initialize_ceiling(&bus->master, &master);
    }
  if (ret == 0)
    {
      /* Pure arithmetic after stopped-controller observation, before pins.
       * This dummy descriptor is never sent or used for address scanning.
       */
      probe = (struct bcm2711_bsc_message_s)
      {
        .address = 8, .buffer = &unused, .length = 1,
        .frequency = resources.frequency
      };
      ret = bcm2711_bsc_validate(&bus->master.core, &probe, 1, &divider);
    }
  if (ret == 0)
    {
      ret = bcm2711_pinctrl_acquire(config->pinctrl, &bus->pins,
                                    config->original, 2);
    }
  if (ret == 0)
    {
      ret = bcm2711_pinctrl_apply(&bus->pins, desired, 2);
    }
  if (ret == 0)
    {
      bus->ready = true;
      bus->device.ops = &g_bus_ops;
      return 0;
    }

  bus->error = ret;
  cleanup = close_resources(bus, false);
  if (cleanup < 0)
    {
      bus->cleanup_error = cleanup;
      bus->fault = true;
      return -EUCLEAN;
    }
  memset(bus, 0, sizeof(*bus));
  return ret;
}
