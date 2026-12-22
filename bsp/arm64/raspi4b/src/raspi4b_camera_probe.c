/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_probe.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_camera_probe.h"
#include "raspi4b_mailbox.h"

#define CAMERA_I2C_HZ 100000u
#define FIRMWARE_GPIO_OUTPUT_DIRECTION 1u
#define FIRMWARE_GPIO_ACTIVE_HIGH 0u

static bool probe_valid(const struct raspi4b_camera_probe_s *probe)
{
  return probe != NULL && probe->identity == probe && probe->ready;
}

static void probe_delay(void *context, unsigned int microseconds)
{
  (void)context;
  up_udelay(microseconds);
}

int raspi4b_camera_probe_initialize(struct raspi4b_camera_probe_s *probe,
                                    uint32_t parent_minimum_hz,
                                    uint32_t parent_maximum_hz)
{
  struct raspi4b_camera_probe_s local;
  uintptr_t mailbox_base;
  uint32_t mailbox_bus;
  int ret;

  if (probe == NULL || parent_minimum_hz == 0 ||
      parent_minimum_hz > parent_maximum_hz)
    {
      return -EINVAL;
    }
  if (probe->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&local, 0, sizeof(local));
  ret = raspi4b_camera_sensor_resources_parse(fdt_get(), fdt_get_size(),
                                               &local.resources);
  if (ret < 0)
    {
      return ret;
    }
  if (!local.resources.active)
    {
      return -ENODEV;
    }
  ret = raspi4b_mailbox_initialize(&mailbox_base, &mailbox_bus);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2835_firmware_gpio_initialize(&local.gpio, mailbox_base,
                                         mailbox_bus);
  if (ret < 0)
    {
      return ret;
    }
  local.parent_minimum_hz = parent_minimum_hz;
  local.parent_maximum_hz = parent_maximum_hz;
  local.identity = probe;
  local.ready = true;
  *probe = local;
  return 0;
}

int raspi4b_camera_probe_identify(struct raspi4b_camera_probe_s *probe)
{
  struct bcm2835_firmware_gpio_config_s config;
  bool state;
  bool desired;
  int ret;

  if (!probe_valid(probe))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (probe->fault)
    {
      return -EUCLEAN;
    }
  if (probe->identified)
    {
      return 0;
    }

  ret = bcm2835_firmware_gpio_get_state(
    &probe->gpio, probe->resources.power_gpio_line, &state);
  if (ret == 0)
    {
      ret = bcm2835_firmware_gpio_get_config(
        &probe->gpio, probe->resources.power_gpio_line, &config);
    }
  if (ret < 0)
    {
      return ret;
    }
  if (config.direction != FIRMWARE_GPIO_OUTPUT_DIRECTION ||
      config.polarity != FIRMWARE_GPIO_ACTIVE_HIGH)
    {
      return -EPERM;
    }
  probe->power_original = state;
  probe->power_current = state;
  probe->power_config_verified = true;

  desired = probe->resources.power_active_high;
  if (state != desired)
    {
      probe->power_changed = true;
      ret = bcm2835_firmware_gpio_set_state(
        &probe->gpio, probe->resources.power_gpio_line, desired);
      if (ret == 0)
        {
          ret = bcm2835_firmware_gpio_get_state(
            &probe->gpio, probe->resources.power_gpio_line, &state);
        }
      if (ret == 0 && state != desired)
        {
          ret = -EUCLEAN;
        }
      if (ret < 0)
        {
          probe->fault = true;
          return ret;
        }
      probe->power_current = desired;
    }

  probe->board_initialized = true;
  ret = raspi4b_i2c_board_initialize_mux(
    &probe->board, probe->resources.i2c_channel,
    probe->parent_minimum_hz, probe->parent_maximum_hz);
  if (ret < 0)
    {
      probe->fault = true;
      return ret;
    }

  probe->sensor_initialized = true;
  ret = bcm2835_camera_sensor_initialize(
    &probe->sensor, &probe->board.bus.device, probe->resources.type,
    CAMERA_I2C_HZ);
  if (ret == 0)
    {
      ret = bcm2835_camera_sensor_set_delay(
        &probe->sensor, probe_delay, NULL);
    }
  if (ret < 0)
    {
      probe->fault = true;
      return ret;
    }
  ret = bcm2835_camera_sensor_identify(&probe->sensor);
  if (ret < 0)
    {
      probe->fault = true;
      return ret;
    }
  probe->identified = true;
  return 0;
}

int raspi4b_camera_probe_configure(
  struct raspi4b_camera_probe_s *probe,
  enum bcm2835_camera_sensor_mode_e mode)
{
  int ret;

  if (!probe_valid(probe) || !probe->identified || !probe->sensor_initialized)
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (probe->fault)
    {
      return -EUCLEAN;
    }
  ret = bcm2835_camera_sensor_configure(&probe->sensor, mode);
  if (probe->sensor.fault)
    {
      probe->fault = true;
    }
  return ret;
}

static int camera_power_restore(struct raspi4b_camera_probe_s *probe,
                                bool recover)
{
  bool state = !probe->power_original;
  int ret;

  if (!probe->power_config_verified)
    {
      return 0;
    }
  ret = bcm2835_firmware_gpio_get_state(
    &probe->gpio, probe->resources.power_gpio_line, &state);
  if (ret < 0)
    {
      probe->fault = true;
      return ret;
    }
  if (!recover && state != probe->power_current)
    {
      probe->fault = true;
      return -EUCLEAN;
    }
  if (state == probe->power_original)
    {
      probe->power_current = state;
      return 0;
    }

  probe->power_changed = true;
  ret = bcm2835_firmware_gpio_set_state(
    &probe->gpio, probe->resources.power_gpio_line,
    probe->power_original);
  if (ret == 0)
    {
      ret = bcm2835_firmware_gpio_get_state(
        &probe->gpio, probe->resources.power_gpio_line, &state);
    }
  if (ret == 0 && state != probe->power_original)
    {
      ret = -EUCLEAN;
    }
  if (ret < 0)
    {
      probe->fault = true;
      return ret;
    }
  probe->power_current = state;
  return 0;
}

int raspi4b_camera_probe_close(struct raspi4b_camera_probe_s *probe)
{
  int ret;

  if (!probe_valid(probe))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (probe->fault)
    {
      return -EUCLEAN;
    }
  if (probe->sensor_initialized)
    {
      ret = bcm2835_camera_sensor_close(&probe->sensor);
      if (ret < 0)
        {
          probe->fault = true;
          return ret;
        }
      probe->sensor_initialized = false;
    }
  if (probe->board_initialized)
    {
      ret = raspi4b_i2c_board_close(&probe->board);
      if (ret < 0)
        {
          probe->fault = true;
          return ret;
        }
      probe->board_initialized = false;
    }
  ret = camera_power_restore(probe, false);
  if (ret < 0)
    {
      return ret;
    }
  memset(probe, 0, sizeof(*probe));
  return 0;
}

int raspi4b_camera_probe_recover_close(
  struct raspi4b_camera_probe_s *probe)
{
  int ret;

  if (!probe_valid(probe))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (probe->sensor_initialized)
    {
      if (probe->sensor.ready)
        {
          ret = bcm2835_camera_sensor_recover_stream_off(&probe->sensor);
          if (ret < 0)
            {
              probe->fault = true;
              return ret;
            }
        }
      memset(&probe->sensor, 0, sizeof(probe->sensor));
      probe->sensor_initialized = false;
    }
  if (probe->board_initialized)
    {
      ret = raspi4b_i2c_board_recover_close(&probe->board);
      if (ret < 0)
        {
          probe->fault = true;
          return ret;
        }
      probe->board_initialized = false;
    }
  ret = camera_power_restore(probe, true);
  if (ret < 0)
    {
      return ret;
    }
  memset(probe, 0, sizeof(*probe));
  return 0;
}
