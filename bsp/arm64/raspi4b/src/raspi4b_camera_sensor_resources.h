/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_sensor_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2835_camera_sensor.h"
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_camera_sensor_resources_s
{
  bool present;
  bool active;
  enum bcm2835_camera_sensor_type_e type;
  uint8_t address;
  uint8_t csi_index;
  uint8_t i2c_channel;
  uint8_t power_gpio_line;
  bool power_active_high;
  uint32_t xclk_hz;
  int node;
  int clock_node;
  int regulator_node;
  int gpio_node;
};

/* Read the runtime overlay DTB and accept exactly one active IMX219 or OV5647
 * below validated i2c0mux channel0/1, linked to an active CSI0/1 endpoint.
 * Verify fixed address, exact XCLK, fixed regulators and the firmware-expgpio
 * camera supply control. Disabled or unlinked sensors are absent. This is a
 * read-only resource description: it performs no GPIO, clock, regulator, I2C,
 * MMIO or power operation and cannot publish an active result without the
 * complete graph. */
int raspi4b_camera_sensor_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_camera_sensor_resources_s *resources);
