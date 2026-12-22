/****************************************************************************
 * drivers/media/bcm2835_camera_sensor.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2835_camera_sensor.h"

#define SENSOR_REG_CHIP_ID      0x0000u
#define SENSOR_REG_MODE_SELECT  0x0100u
#define SENSOR_MODE_STANDBY     0x00u
#define SENSOR_MODE_STREAMING   0x01u
#define IMX219_CHIP_ID          0x0219u
#define OV5647_CHIP_ID_HIGH     0x56u
#define OV5647_CHIP_ID_LOW      0x47u
#define OV5647_CHIP_ID_HIGH_REG 0x300au
#define OV5647_CHIP_ID_LOW_REG  0x300bu
#define SENSOR_I2C_MIN_HZ       100000u
#define SENSOR_I2C_MAX_HZ       400000u

static bool sensor_valid(const struct bcm2835_camera_sensor_s *sensor)
{
  return sensor != NULL && sensor->identity == sensor && sensor->i2c != NULL &&
         sensor->i2c->ops != NULL && sensor->i2c->ops->transfer != NULL;
}

static int sensor_transfer(struct bcm2835_camera_sensor_s *sensor,
                           struct i2c_msg_s *messages, int count)
{
  int ret = I2C_TRANSFER(sensor->i2c, messages, count);

  if (ret > 0)
    {
      return -EIO;
    }
  return ret;
}

static int sensor_read(struct bcm2835_camera_sensor_s *sensor, uint16_t reg,
                       uint8_t *data, size_t count)
{
  struct i2c_msg_s messages[2];
  uint8_t address[2];

  if (data == NULL || count == 0 || count > 0xffffu)
    {
      return -EINVAL;
    }
  address[0] = (uint8_t)(reg >> 8);
  address[1] = (uint8_t)reg;
  memset(messages, 0, sizeof(messages));
  messages[0].frequency = sensor->frequency;
  messages[0].addr = sensor->address;
  messages[0].flags = I2C_M_NOSTOP;
  messages[0].buffer = address;
  messages[0].length = 2;
  messages[1].frequency = sensor->frequency;
  messages[1].addr = sensor->address;
  messages[1].flags = I2C_M_READ;
  messages[1].buffer = data;
  messages[1].length = (ssize_t)count;
  return sensor_transfer(sensor, messages, 2);
}

static int sensor_write(struct bcm2835_camera_sensor_s *sensor,
                        uint16_t reg, uint8_t value)
{
  struct i2c_msg_s message;
  uint8_t data[3];

  data[0] = (uint8_t)(reg >> 8);
  data[1] = (uint8_t)reg;
  data[2] = value;
  memset(&message, 0, sizeof(message));
  message.frequency = sensor->frequency;
  message.addr = sensor->address;
  message.flags = 0;
  message.buffer = data;
  message.length = sizeof(data);
  return sensor_transfer(sensor, &message, 1);
}

int bcm2835_camera_sensor_initialize(
  struct bcm2835_camera_sensor_s *sensor,
  struct i2c_master_s *i2c,
  enum bcm2835_camera_sensor_type_e type, uint32_t frequency)
{
  struct bcm2835_camera_sensor_s local;

  if (sensor == NULL || i2c == NULL || i2c->ops == NULL ||
      i2c->ops->transfer == NULL ||
      (type != BCM2835_CAMERA_SENSOR_IMX219 &&
       type != BCM2835_CAMERA_SENSOR_OV5647) ||
      frequency < SENSOR_I2C_MIN_HZ || frequency > SENSOR_I2C_MAX_HZ)
    {
      return -EINVAL;
    }
  if (sensor->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&local, 0, sizeof(local));
  local.i2c = i2c;
  local.frequency = frequency;
  local.type = type;
  local.address = type == BCM2835_CAMERA_SENSOR_IMX219 ? 0x10u : 0x36u;
  local.identity = sensor;
  *sensor = local;
  return 0;
}

int bcm2835_camera_sensor_identify(struct bcm2835_camera_sensor_s *sensor)
{
  uint8_t id[2];
  int ret;

  if (!sensor_valid(sensor))
    {
      return -ENODEV;
    }
  if (sensor->fault)
    {
      return -EUCLEAN;
    }
  if (sensor->identified)
    {
      return 0;
    }

  if (sensor->type == BCM2835_CAMERA_SENSOR_IMX219)
    {
      ret = sensor_read(sensor, SENSOR_REG_CHIP_ID, id, 2);
      if (ret == 0 && (((uint16_t)id[0] << 8) | id[1]) != IMX219_CHIP_ID)
        {
          return -ENODEV;
        }
    }
  else
    {
      ret = sensor_read(sensor, OV5647_CHIP_ID_HIGH_REG, &id[0], 1);
      if (ret == 0 && id[0] != OV5647_CHIP_ID_HIGH)
        {
          return -ENODEV;
        }
      if (ret == 0)
        {
          ret = sensor_read(sensor, OV5647_CHIP_ID_LOW_REG, &id[1], 1);
        }
      if (ret == 0 && id[1] != OV5647_CHIP_ID_LOW)
        {
          return -ENODEV;
        }
    }
  if (ret < 0)
    {
      return ret;
    }
  sensor->identified = true;
  sensor->ready = true;
  return 0;
}

int bcm2835_camera_sensor_set_stream(struct bcm2835_camera_sensor_s *sensor,
                                     bool enabled)
{
  uint8_t current;
  uint8_t readback;
  uint8_t target = enabled ? SENSOR_MODE_STREAMING : SENSOR_MODE_STANDBY;
  int ret;

  if (!sensor_valid(sensor) || !sensor->identified || !sensor->ready)
    {
      return -ENODEV;
    }
  if (sensor->fault)
    {
      return -EUCLEAN;
    }
  if (sensor->streaming == enabled)
    {
      return 0;
    }

  ret = sensor_read(sensor, SENSOR_REG_MODE_SELECT, &current, 1);
  if (ret == 0 && current != SENSOR_MODE_STANDBY &&
      current != SENSOR_MODE_STREAMING)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0 && current == target)
    {
      sensor->streaming = enabled;
      return 0;
    }
  if (ret == 0)
    {
      ret = sensor_write(sensor, SENSOR_REG_MODE_SELECT, target);
    }
  if (ret == 0)
    {
      ret = sensor_read(sensor, SENSOR_REG_MODE_SELECT, &readback, 1);
    }
  if (ret == 0 && readback != target)
    {
      ret = -EUCLEAN;
    }
  if (ret < 0)
    {
      sensor->fault = true;
      return ret;
    }
  sensor->streaming = enabled;
  return 0;
}

int bcm2835_camera_sensor_recover_stream_off(
  struct bcm2835_camera_sensor_s *sensor)
{
  uint8_t readback;
  int ret;

  if (!sensor_valid(sensor) || !sensor->ready)
    {
      return -ENODEV;
    }
  ret = sensor_write(sensor, SENSOR_REG_MODE_SELECT, SENSOR_MODE_STANDBY);
  if (ret == 0)
    {
      ret = sensor_read(sensor, SENSOR_REG_MODE_SELECT, &readback, 1);
    }
  if (ret == 0 && readback != SENSOR_MODE_STANDBY)
    {
      ret = -EUCLEAN;
    }
  if (ret < 0)
    {
      sensor->fault = true;
      return ret;
    }
  sensor->streaming = false;
  sensor->fault = false;
  return 0;
}

int bcm2835_camera_sensor_close(struct bcm2835_camera_sensor_s *sensor)
{
  if (!sensor_valid(sensor))
    {
      return -ENODEV;
    }
  if (!sensor->identified || sensor->streaming || sensor->fault)
    {
      return sensor->fault ? -EUCLEAN : -EBUSY;
    }
  memset(sensor, 0, sizeof(*sensor));
  return 0;
}
