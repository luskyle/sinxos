/****************************************************************************
 * drivers/media/bcm2835_camera_sensor.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/i2c/i2c_master.h"
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

enum bcm2835_camera_sensor_type_e
{
  BCM2835_CAMERA_SENSOR_IMX219 = 1,
  BCM2835_CAMERA_SENSOR_OV5647 = 2
};

struct bcm2835_camera_sensor_s
{
  struct bcm2835_camera_sensor_s *identity;
  struct i2c_master_s *i2c;
  uint32_t frequency;
  uint16_t address;
  enum bcm2835_camera_sensor_type_e type;
  bool ready;
  bool identified;
  bool streaming;
  bool fault;
};

/* Select the fixed IMX219(0x10) or OV5647(0x36) address and 16-bit big-endian
 * register transport. Initialization performs no I2C access. The caller owns
 * sensor power, reset/clock pins and the I2C controller/pins. */
int bcm2835_camera_sensor_initialize(
  struct bcm2835_camera_sensor_s *sensor,
  struct i2c_master_s *i2c,
  enum bcm2835_camera_sensor_type_e type, uint32_t frequency);

/* Read-only identity: IMX219 id0x0219 at 0x0000, OV5647 high/low0x56/0x47 at
 * 0x300a/0x300b. Success is the only point that marks the sensor ready for
 * stream control. No reset register is written by identification. */
int bcm2835_camera_sensor_identify(struct bcm2835_camera_sensor_s *sensor);

/* Toggle mode-select register 0x0100 only after identification and caller
 * register configuration. Read-before/after synchronization makes an
 * idempotent healthy transition. Any transfer or readback failure latches
 * FAULT for recover_stream_off; no mode configuration is supplied here. */
int bcm2835_camera_sensor_set_stream(struct bcm2835_camera_sensor_s *sensor,
                                     bool enabled);

/* Explicit recovery writes standby and verifies it without trusting prior
 * state. Failure retains FAULT for another owner-confirmed attempt. */
int bcm2835_camera_sensor_recover_stream_off(
  struct bcm2835_camera_sensor_s *sensor);

/* Healthy close requires identified, standby and no fault. */
int bcm2835_camera_sensor_close(struct bcm2835_camera_sensor_s *sensor);
