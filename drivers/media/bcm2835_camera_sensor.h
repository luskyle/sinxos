/****************************************************************************
 * drivers/media/bcm2835_camera_sensor.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/i2c/i2c_master.h"
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "bcm2835_unicam.h"

enum bcm2835_camera_sensor_type_e
{
  BCM2835_CAMERA_SENSOR_IMX219 = 1,
  BCM2835_CAMERA_SENSOR_OV5647 = 2
};

enum bcm2835_camera_sensor_mode_e
{
  BCM2835_CAMERA_SENSOR_MODE_NONE = 0,
  BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10,
  BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10
};

struct bcm2835_camera_sensor_mode_s
{
  enum bcm2835_camera_sensor_mode_e mode;
  enum bcm2835_camera_sensor_type_e sensor;
  uint32_t width;
  uint32_t height;
  uint32_t stride;
  uint8_t data_lanes;
  uint8_t data_type;
  enum bcm2835_unicam_unpack_e unpack;
  enum bcm2835_unicam_pack_e pack;
  bool clock_noncontinuous;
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
  bool configured;
  bool streaming;
  bool fault;
  enum bcm2835_camera_sensor_mode_e mode;
  void (*delay_us)(void *context, unsigned int microseconds);
  void *delay_context;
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

/* Optional delay provider used after OV5647 software reset during mode
 * configuration. No callback is required for identity or mode-select-only
 * operations. */
int bcm2835_camera_sensor_set_delay(
  struct bcm2835_camera_sensor_s *sensor,
  void (*delay_us)(void *context, unsigned int microseconds),
  void *context);

/* Return the fixed 2-lane RAW10 mode descriptor for the selected sensor. */
int bcm2835_camera_sensor_mode(
  enum bcm2835_camera_sensor_type_e type,
  const struct bcm2835_camera_sensor_mode_s **mode);

/* Snapshot every table target before writes, apply the complete common/lane/
 * mode/format sequence while standby, then read back key format/lane/window
 * registers. Any failure restores the snapshot in reverse order; if rollback
 * cannot be verified, FAULT is retained for recover_stream_off. */
int bcm2835_camera_sensor_configure(
  struct bcm2835_camera_sensor_s *sensor,
  enum bcm2835_camera_sensor_mode_e mode);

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
