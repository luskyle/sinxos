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
#define SENSOR_SEQUENCE_MAX     96u
#define SENSOR_OV5647_RESET_US  5000u

struct sensor_reg_s
{
  uint16_t address;
  uint16_t value;
  uint8_t wide;
};

struct sensor_sequence_s
{
  uint16_t address;
  uint16_t value;
  uint16_t original;
  uint8_t wide;
};

/* Register values are independently encoded hardware facts derived from the
 * public IMX219 and OV5647 programming tables referenced by Raspberry Pi
 * Linux rpi-6.6.y (GPL-2.0). No GPL code or control structure is copied. */
static const struct sensor_reg_s g_imx219_common[] =
{
  { 0x0100u, 0x00u, 0 }, { 0x30ebu, 0x05u, 0 }, { 0x30ebu, 0x0cu, 0 },
  { 0x300au, 0xffu, 0 }, { 0x300bu, 0xffu, 0 }, { 0x30ebu, 0x05u, 0 },
  { 0x30ebu, 0x09u, 0 }, { 0x455eu, 0x00u, 0 }, { 0x471eu, 0x4bu, 0 },
  { 0x4767u, 0x0fu, 0 }, { 0x4750u, 0x14u, 0 }, { 0x4540u, 0x00u, 0 },
  { 0x47b4u, 0x14u, 0 }, { 0x4713u, 0x30u, 0 }, { 0x478bu, 0x10u, 0 },
  { 0x478fu, 0x10u, 0 }, { 0x4793u, 0x10u, 0 }, { 0x4797u, 0x0eu, 0 },
  { 0x479bu, 0x0eu, 0 }, { 0x0162u, 3448u, 1 }, { 0x0170u, 1u, 0 },
  { 0x0171u, 1u, 0 }, { 0x0128u, 0u, 0 }, { 0x012au, 24u * 256u, 1 }
};

static const struct sensor_reg_s g_imx219_lanes2[] =
{
  { 0x0301u, 5u, 0 }, { 0x0303u, 1u, 0 }, { 0x0304u, 3u, 0 },
  { 0x0305u, 3u, 0 }, { 0x0306u, 57u, 1 }, { 0x030bu, 1u, 0 },
  { 0x030cu, 114u, 1 }, { 0x0114u, 1u, 0 }
};

static const struct sensor_reg_s g_imx219_1640x1232[] =
{
  { 0x0164u, 0u, 1 }, { 0x0166u, 3279u, 1 }, { 0x0168u, 0u, 1 },
  { 0x016au, 2463u, 1 }, { 0x016cu, 1640u, 1 },
  { 0x016eu, 1232u, 1 }, { 0x0624u, 1640u, 1 },
  { 0x0626u, 1232u, 1 }
};

static const struct sensor_reg_s g_imx219_raw10[] =
{
  { 0x018cu, 0x0a0au, 1 }, { 0x0309u, 10u, 0 }
};

static const struct sensor_reg_s g_imx219_binning_2x2[] =
{
  { 0x0174u, 0x0101u, 1 }
};

static const struct sensor_reg_s g_ov5647_common[] =
{
  { 0x0100u, 0x00u, 0 }, { 0x0103u, 0x01u, 0 }, { 0x3034u, 0x1au, 0 },
  { 0x3035u, 0x21u, 0 }, { 0x303cu, 0x11u, 0 }, { 0x3106u, 0xf5u, 0 },
  { 0x3827u, 0xecu, 0 }, { 0x370cu, 0x03u, 0 }, { 0x5000u, 0x06u, 0 },
  { 0x5003u, 0x08u, 0 }, { 0x5a00u, 0x08u, 0 }, { 0x3000u, 0x00u, 0 },
  { 0x3001u, 0x00u, 0 }, { 0x3002u, 0x00u, 0 }, { 0x3016u, 0x08u, 0 },
  { 0x3017u, 0xe0u, 0 }, { 0x3018u, 0x44u, 0 }, { 0x301cu, 0xf8u, 0 },
  { 0x301du, 0xf0u, 0 }, { 0x3a18u, 0x00u, 0 }, { 0x3a19u, 0xf8u, 0 },
  { 0x3c01u, 0x80u, 0 }, { 0x3b07u, 0x0cu, 0 }, { 0x3630u, 0x2eu, 0 },
  { 0x3632u, 0xe2u, 0 }, { 0x3633u, 0x23u, 0 }, { 0x3634u, 0x44u, 0 },
  { 0x3636u, 0x06u, 0 }, { 0x3620u, 0x64u, 0 }, { 0x3621u, 0xe0u, 0 },
  { 0x3600u, 0x37u, 0 }, { 0x3704u, 0xa0u, 0 }, { 0x3703u, 0x5au, 0 },
  { 0x3715u, 0x78u, 0 }, { 0x3717u, 0x01u, 0 }, { 0x3731u, 0x02u, 0 },
  { 0x370bu, 0x60u, 0 }, { 0x3705u, 0x1au, 0 }, { 0x3f05u, 0x02u, 0 },
  { 0x3f06u, 0x10u, 0 }, { 0x3f01u, 0x0au, 0 }, { 0x3a08u, 0x01u, 0 },
  { 0x3a0fu, 0x58u, 0 }, { 0x3a10u, 0x50u, 0 }, { 0x3a1bu, 0x58u, 0 },
  { 0x3a1eu, 0x50u, 0 }, { 0x3a11u, 0x60u, 0 }, { 0x3a1fu, 0x28u, 0 },
  { 0x4001u, 0x02u, 0 }, { 0x4000u, 0x09u, 0 }, { 0x3503u, 0x03u, 0 }
};

static const struct sensor_reg_s g_ov5647_640x480[] =
{
  { 0x3036u, 0x46u, 0 }, { 0x3821u, 0x01u, 0 }, { 0x3820u, 0x41u, 0 },
  { 0x3612u, 0x59u, 0 }, { 0x3618u, 0x00u, 0 }, { 0x3814u, 0x35u, 0 },
  { 0x3815u, 0x35u, 0 }, { 0x3708u, 0x64u, 0 }, { 0x3709u, 0x52u, 0 },
  { 0x3800u, 0x00u, 0 }, { 0x3801u, 0x10u, 0 }, { 0x3802u, 0x00u, 0 },
  { 0x3803u, 0x00u, 0 }, { 0x3804u, 0x0au, 0 }, { 0x3805u, 0x2fu, 0 },
  { 0x3806u, 0x07u, 0 }, { 0x3807u, 0x9fu, 0 }, { 0x3808u, 0x02u, 0 },
  { 0x3809u, 0x80u, 0 }, { 0x380au, 0x01u, 0 }, { 0x380bu, 0xe0u, 0 },
  { 0x3a09u, 0x2eu, 0 }, { 0x3a0au, 0x00u, 0 }, { 0x3a0bu, 0xfbu, 0 },
  { 0x3a0du, 0x02u, 0 }, { 0x3a0eu, 0x01u, 0 }, { 0x4004u, 0x02u, 0 },
  { 0x4800u, 0x34u, 0 }
};

static const struct bcm2835_camera_sensor_mode_s g_sensor_modes[] =
{
  {
    BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10,
    BCM2835_CAMERA_SENSOR_IMX219, 1640u, 1232u, 3296u, 2u, 0x2bu,
    BCM2835_UNICAM_UNPACK_10, BCM2835_UNICAM_PACK_16, false
  },
  {
    BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10,
    BCM2835_CAMERA_SENSOR_OV5647, 640u, 480u, 1280u, 2u, 0x2bu,
    BCM2835_UNICAM_UNPACK_10, BCM2835_UNICAM_PACK_16, false
  }
};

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

static int sensor_write16(struct bcm2835_camera_sensor_s *sensor,
                          uint16_t reg, uint16_t value)
{
  struct i2c_msg_s message;
  uint8_t data[4];

  data[0] = (uint8_t)(reg >> 8);
  data[1] = (uint8_t)reg;
  data[2] = (uint8_t)(value >> 8);
  data[3] = (uint8_t)value;
  memset(&message, 0, sizeof(message));
  message.frequency = sensor->frequency;
  message.addr = sensor->address;
  message.buffer = data;
  message.length = sizeof(data);
  return sensor_transfer(sensor, &message, 1);
}

static int sensor_read_value(struct bcm2835_camera_sensor_s *sensor,
                             uint16_t reg, uint8_t wide, uint16_t *value)
{
  uint8_t data[2];
  int ret;

  ret = sensor_read(sensor, reg, data, wide ? 2u : 1u);
  if (ret == 0)
    {
      *value = wide ? (((uint16_t)data[0] << 8) | data[1]) : data[0];
    }
  return ret;
}

static int sensor_write_value(struct bcm2835_camera_sensor_s *sensor,
                              uint16_t reg, uint8_t wide, uint16_t value)
{
  return wide ? sensor_write16(sensor, reg, value) :
                sensor_write(sensor, reg, (uint8_t)value);
}

static int sensor_append(struct sensor_sequence_s *sequence,
                         unsigned int *count,
                         const struct sensor_reg_s *table,
                         unsigned int table_count)
{
  for (unsigned int index = 0; index < table_count; index++)
    {
      if (*count >= SENSOR_SEQUENCE_MAX)
        {
          return -E2BIG;
        }
      sequence[*count].address = table[index].address;
      sequence[*count].value = table[index].value;
      sequence[*count].wide = table[index].wide;
      (*count)++;
    }
  return 0;
}

static int sensor_rollback(struct bcm2835_camera_sensor_s *sensor,
                           const struct sensor_sequence_s *sequence,
                           unsigned int count)
{
  int ret;

  for (unsigned int index = count; index > 0; index--)
    {
      ret = sensor_write_value(sensor, sequence[index - 1].address,
                               sequence[index - 1].wide,
                               sequence[index - 1].original);
      if (ret < 0)
        {
          return ret;
        }
    }
  for (unsigned int index = 0; index < count; index++)
    {
      uint16_t value;

      ret = sensor_read_value(sensor, sequence[index].address,
                              sequence[index].wide, &value);
      if (ret < 0)
        {
          return ret;
        }
      if (value != sequence[index].original)
        {
          return -EUCLEAN;
        }
    }
  return 0;
}

int bcm2835_camera_sensor_set_delay(
  struct bcm2835_camera_sensor_s *sensor,
  void (*delay_us)(void *context, unsigned int microseconds),
  void *context)
{
  if (!sensor_valid(sensor))
    {
      return -ENODEV;
    }
  sensor->delay_us = delay_us;
  sensor->delay_context = context;
  return 0;
}

int bcm2835_camera_sensor_mode(
  enum bcm2835_camera_sensor_type_e type,
  const struct bcm2835_camera_sensor_mode_s **mode)
{
  if (mode == NULL ||
      (type != BCM2835_CAMERA_SENSOR_IMX219 &&
       type != BCM2835_CAMERA_SENSOR_OV5647))
    {
      return -EINVAL;
    }
  *mode = type == BCM2835_CAMERA_SENSOR_IMX219 ? &g_sensor_modes[0] :
                                                   &g_sensor_modes[1];
  return 0;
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

static int sensor_verify(struct bcm2835_camera_sensor_s *sensor,
                         uint16_t reg, uint8_t wide, uint16_t expected)
{
  uint16_t value;
  int ret = sensor_read_value(sensor, reg, wide, &value);

  if (ret < 0)
    {
      return ret;
    }
  return value == expected ? 0 : -EUCLEAN;
}

int bcm2835_camera_sensor_configure(
  struct bcm2835_camera_sensor_s *sensor,
  enum bcm2835_camera_sensor_mode_e mode)
{
  struct sensor_sequence_s sequence[SENSOR_SEQUENCE_MAX];
  unsigned int count = 0;
  int ret;

  if (!sensor_valid(sensor) || !sensor->identified || !sensor->ready)
    {
      return -ENODEV;
    }
  if (sensor->fault)
    {
      return -EUCLEAN;
    }
  if (sensor->streaming)
    {
      return -EBUSY;
    }
  if (mode == BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10)
    {
      if (sensor->type != BCM2835_CAMERA_SENSOR_IMX219)
        {
          return -ENOTSUP;
        }
#define APPEND_TABLE(table) \
      do \
        { \
          ret = sensor_append(sequence, &count, (table), \
                              sizeof(table) / sizeof((table)[0])); \
          if (ret < 0) return ret; \
        } \
      while (0)
      APPEND_TABLE(g_imx219_common);
      APPEND_TABLE(g_imx219_lanes2);
      APPEND_TABLE(g_imx219_1640x1232);
      APPEND_TABLE(g_imx219_raw10);
      APPEND_TABLE(g_imx219_binning_2x2);
#undef APPEND_TABLE
    }
  else if (mode == BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10)
    {
      if (sensor->type != BCM2835_CAMERA_SENSOR_OV5647)
        {
          return -ENOTSUP;
        }
      if (sensor->delay_us == NULL)
        {
          return -ENOTSUP;
        }
      ret = sensor_append(sequence, &count, g_ov5647_common,
                          sizeof(g_ov5647_common) /
                          sizeof(g_ov5647_common[0]));
      if (ret == 0)
        {
          ret = sensor_append(sequence, &count, g_ov5647_640x480,
                              sizeof(g_ov5647_640x480) /
                              sizeof(g_ov5647_640x480[0]));
        }
      if (ret < 0)
        {
          return ret;
        }
    }
  else
    {
      return -EINVAL;
    }

  for (unsigned int index = 0; index < count; index++)
    {
      ret = sensor_read_value(sensor, sequence[index].address,
                              sequence[index].wide,
                              &sequence[index].original);
      if (ret < 0)
        {
          return ret;
        }
    }

  for (unsigned int index = 0; index < count; index++)
    {
      ret = sensor_write_value(sensor, sequence[index].address,
                               sequence[index].wide,
                               sequence[index].value);
      if (ret < 0)
        {
          break;
        }
      if (sensor->type == BCM2835_CAMERA_SENSOR_OV5647 &&
          sequence[index].address == 0x0103u &&
          sequence[index].value == 1u)
        {
          sensor->delay_us(sensor->delay_context, SENSOR_OV5647_RESET_US);
        }
    }
  if (ret == 0)
    {
      if (sensor->type == BCM2835_CAMERA_SENSOR_IMX219)
        {
          ret = sensor_verify(sensor, 0x0100u, 0, 0u);
          if (ret == 0) ret = sensor_verify(sensor, 0x0114u, 0, 1u);
          if (ret == 0) ret = sensor_verify(sensor, 0x016cu, 1, 1640u);
          if (ret == 0) ret = sensor_verify(sensor, 0x016eu, 1, 1232u);
          if (ret == 0) ret = sensor_verify(sensor, 0x018cu, 1, 0x0a0au);
          if (ret == 0) ret = sensor_verify(sensor, 0x0174u, 1, 0x0101u);
        }
      else
        {
          ret = sensor_verify(sensor, 0x0100u, 0, 0u);
          if (ret == 0) ret = sensor_verify(sensor, 0x3808u, 0, 0x02u);
          if (ret == 0) ret = sensor_verify(sensor, 0x3809u, 0, 0x80u);
          if (ret == 0) ret = sensor_verify(sensor, 0x380au, 0, 0x01u);
          if (ret == 0) ret = sensor_verify(sensor, 0x380bu, 0, 0xe0u);
        }
    }
  if (ret < 0)
    {
      int original = ret;

      ret = sensor_rollback(sensor, sequence, count);
      if (ret < 0)
        {
          sensor->fault = true;
        }
      return original;
    }
  sensor->configured = true;
  sensor->mode = mode;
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
  sensor->configured = false;
  sensor->mode = BCM2835_CAMERA_SENSOR_MODE_NONE;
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
