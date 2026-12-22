/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_probe.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpio/bcm2835_firmware_gpio.h"
#include "drivers/media/bcm2835_camera_sensor.h"
#include "raspi4b_camera_sensor_resources.h"
#include "raspi4b_i2c_board.h"

struct raspi4b_camera_probe_s
{
  struct raspi4b_camera_probe_s *identity;
  struct raspi4b_camera_sensor_resources_s resources;
  struct bcm2835_firmware_gpio_s gpio;
  struct raspi4b_i2c_board_s board;
  struct bcm2835_camera_sensor_s sensor;
  uint32_t parent_minimum_hz;
  uint32_t parent_maximum_hz;
  bool power_original;
  bool power_current;
  bool power_config_verified;
  bool power_changed;
  bool board_initialized;
  bool sensor_initialized;
  bool identified;
  bool ready;
  bool fault;
};

/* Bind the current runtime overlay through the read-only camera resource
 * parser and firmware mailbox/expgpio provider. No GPIO, I2C, sensor or clock
 * operation occurs here. parent_minimum/maximum are the caller's continuous
 * VPU parent-clock contract for the I2C0mux session. */
int raspi4b_camera_probe_initialize(struct raspi4b_camera_probe_s *probe,
                                    uint32_t parent_minimum_hz,
                                    uint32_t parent_maximum_hz);

/* Explicit detection transaction: snapshot/configure the expgpio main
 * camera supply, initialize I2C0mux channel, construct the sensor transport,
 * and read its chip identity. Partial/uncertain failures retain resources
 * and FAULT for recover_close. */
int raspi4b_camera_probe_identify(struct raspi4b_camera_probe_s *probe);

/* Program the sensor's fixed 2-lane RAW10 mode while on the active I2C0mux
 * session. Transfer/readback failures roll back inside the sensor transport;
 * if rollback cannot be verified, the probe retains FAULT for recovery. */
int raspi4b_camera_probe_configure(
  struct raspi4b_camera_probe_s *probe,
  enum bcm2835_camera_sensor_mode_e mode);

/* Healthy close requires identified, no fault, then closes the sensor
 * transport, releases I2C/pins/clock, verifies no power drift and restores the
 * original camera supply state. */
int raspi4b_camera_probe_close(struct raspi4b_camera_probe_s *probe);

/* Explicit recovery ensures sensor standby where identified, recovers the
 * I2C/pin/clock lifecycle, then writes and verifies the original supply level
 * without trusting prior state. Failure retains the object for another try. */
int raspi4b_camera_probe_recover_close(
  struct raspi4b_camera_probe_s *probe);
