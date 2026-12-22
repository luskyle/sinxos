// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2835_camera_sensor.h"

static uint8_t g_regs[0x10000];
static unsigned int g_transfers;
static unsigned int g_writes;
static unsigned int g_reads;
static unsigned int g_scenarios;
static int g_fail_transfer;
static bool g_fail_after_write;
static bool g_persistent_fail;
static unsigned int g_delay_us;

static int transfer(struct i2c_master_s *master, struct i2c_msg_s *messages,
                    int count)
{
  uint16_t address;
  uint16_t reg;

  (void)master;
  assert(messages != NULL && (count == 1 || count == 2));
  g_transfers++;
  if (g_fail_transfer > 0 &&
      (g_transfers == (unsigned int)g_fail_transfer ||
       (g_persistent_fail &&
        g_transfers > (unsigned int)g_fail_transfer)))
    {
      return -EIO;
    }
  address = messages[0].addr;
  assert(address == 0x10u || address == 0x36u);
  assert(messages[0].frequency == 100000u);
  assert(messages[0].length == 2 || messages[0].length == 3 ||
         messages[0].length == 4);
  reg = ((uint16_t)messages[0].buffer[0] << 8) |
        messages[0].buffer[1];
  if (count == 1)
    {
      assert(messages[0].flags == 0);
      assert(messages[0].length == 3 || messages[0].length == 4);
      g_regs[reg] = messages[0].buffer[2];
      if (messages[0].length == 4)
        {
          g_regs[reg + 1u] = messages[0].buffer[3];
        }
      g_writes++;
      return g_fail_after_write ? -EIO : 0;
    }
  assert(messages[0].flags == I2C_M_NOSTOP);
  assert(messages[0].length == 2);
  assert(messages[1].addr == address &&
         messages[1].frequency == messages[0].frequency &&
         messages[1].flags == I2C_M_READ && messages[1].length > 0 &&
         messages[1].length <= 2);
  memcpy(messages[1].buffer, &g_regs[reg], (size_t)messages[1].length);
  g_reads++;
  return 0;
}

static const struct i2c_ops_s g_ops =
{
  .transfer = transfer
};

static struct i2c_master_s g_master =
{
  .ops = &g_ops
};

static void model_reset(enum bcm2835_camera_sensor_type_e type)
{
  memset(g_regs, 0, sizeof(g_regs));
  if (type == BCM2835_CAMERA_SENSOR_IMX219)
    {
      g_regs[0x0000] = 0x02;
      g_regs[0x0001] = 0x19;
    }
  else
    {
      g_regs[0x300a] = 0x56;
      g_regs[0x300b] = 0x47;
    }
  g_transfers = 0;
  g_writes = 0;
  g_reads = 0;
  g_fail_transfer = 0;
  g_fail_after_write = false;
  g_persistent_fail = false;
  g_delay_us = 0;
}

static void delay_us(void *context, unsigned int microseconds)
{
  (void)context;
  g_delay_us += microseconds;
}

static void initialize_ok(struct bcm2835_camera_sensor_s *sensor,
                          enum bcm2835_camera_sensor_type_e type)
{
  model_reset(type);
  memset(sensor, 0, sizeof(*sensor));
  assert(bcm2835_camera_sensor_initialize(sensor, &g_master, type,
                                         100000u) == 0);
  assert(!sensor->ready && !sensor->identified && !sensor->streaming &&
         sensor->address == (type == BCM2835_CAMERA_SENSOR_IMX219 ?
                             0x10 : 0x36));
  assert(g_transfers == 0);
}

static void identify_ok(struct bcm2835_camera_sensor_s *sensor,
                        enum bcm2835_camera_sensor_type_e type)
{
  initialize_ok(sensor, type);
  assert(bcm2835_camera_sensor_identify(sensor) == 0);
  assert(sensor->ready && sensor->identified && !sensor->fault);
}

static void test_initialize_and_identify(void)
{
  struct bcm2835_camera_sensor_s sensor;
  struct bcm2835_camera_sensor_s sentinel;

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  assert(bcm2835_camera_sensor_initialize(NULL, &g_master,
                                           BCM2835_CAMERA_SENSOR_IMX219,
                                           100000u) == -EINVAL);
  memset(&sensor, 0, sizeof(sensor));
  assert(bcm2835_camera_sensor_initialize(&sensor, NULL,
                                           BCM2835_CAMERA_SENSOR_IMX219,
                                           100000u) == -EINVAL);
  assert(bcm2835_camera_sensor_initialize(&sensor, &g_master,
                                           (enum bcm2835_camera_sensor_type_e)3,
                                           100000u) == -EINVAL);
  assert(bcm2835_camera_sensor_initialize(&sensor, &g_master,
                                           BCM2835_CAMERA_SENSOR_IMX219,
                                           99999u) == -EINVAL);
  assert(bcm2835_camera_sensor_initialize(&sensor, &g_master,
                                           BCM2835_CAMERA_SENSOR_IMX219,
                                           400001u) == -EINVAL);

  identify_ok(&sensor, BCM2835_CAMERA_SENSOR_IMX219);
  assert(g_transfers == 1 && g_reads == 1 && g_writes == 0);
  assert(bcm2835_camera_sensor_identify(&sensor) == 0);
  assert(g_transfers == 1);
  assert(bcm2835_camera_sensor_initialize(&sensor, &g_master,
                                           BCM2835_CAMERA_SENSOR_IMX219,
                                           100000u) == -EBUSY);

  model_reset(BCM2835_CAMERA_SENSOR_OV5647);
  memset(&sentinel, 0x6a, sizeof(sentinel));
  sentinel.identity = NULL;
  sensor = sentinel;
  assert(bcm2835_camera_sensor_identify(&sensor) == -ENODEV);
  assert(memcmp(&sensor, &sentinel, sizeof(sensor)) == 0);

  identify_ok(&sensor, BCM2835_CAMERA_SENSOR_OV5647);
  assert(g_transfers == 2 && g_reads == 2 && g_writes == 0);
  assert(bcm2835_camera_sensor_close(&sensor) == 0 &&
         sensor.identity == NULL);
  g_scenarios++;
}

static void test_identify_rejections(void)
{
  struct bcm2835_camera_sensor_s sensor;

  initialize_ok(&sensor, BCM2835_CAMERA_SENSOR_IMX219);
  g_regs[0x0001] = 0x18;
  assert(bcm2835_camera_sensor_identify(&sensor) == -ENODEV);
  assert(!sensor.ready && !sensor.identified && !sensor.fault);

  initialize_ok(&sensor, BCM2835_CAMERA_SENSOR_OV5647);
  g_regs[0x300a] = 0x55;
  assert(bcm2835_camera_sensor_identify(&sensor) == -ENODEV);
  assert(g_transfers == 1);
  initialize_ok(&sensor, BCM2835_CAMERA_SENSOR_OV5647);
  g_regs[0x300b] = 0x46;
  assert(bcm2835_camera_sensor_identify(&sensor) == -ENODEV);
  assert(g_transfers == 2);

  initialize_ok(&sensor, BCM2835_CAMERA_SENSOR_IMX219);
  g_fail_transfer = 1;
  assert(bcm2835_camera_sensor_identify(&sensor) == -EIO);
  assert(!sensor.ready && !sensor.identified);
  g_scenarios++;
}

static void test_stream_transitions(void)
{
  struct bcm2835_camera_sensor_s sensor;
  enum bcm2835_camera_sensor_type_e type;

  for (type = BCM2835_CAMERA_SENSOR_IMX219;
       type <= BCM2835_CAMERA_SENSOR_OV5647; type++)
    {
      initialize_ok(&sensor, type);
      assert(bcm2835_camera_sensor_set_stream(&sensor, true) == -ENODEV);
      assert(g_transfers == 0);
      assert(bcm2835_camera_sensor_identify(&sensor) == 0);
      assert(bcm2835_camera_sensor_set_stream(&sensor, true) == 0);
      assert(sensor.streaming && g_regs[0x0100] == 1 &&
             g_writes == 1);
      {
        unsigned int transfers = g_transfers;

        assert(bcm2835_camera_sensor_set_stream(&sensor, true) == 0);
        assert(g_transfers == transfers);
      }
      assert(bcm2835_camera_sensor_set_stream(&sensor, false) == 0);
      assert(!sensor.streaming && g_regs[0x0100] == 0 && g_writes == 2);
      assert(bcm2835_camera_sensor_close(&sensor) == 0);
      g_scenarios++;
    }

  identify_ok(&sensor, BCM2835_CAMERA_SENSOR_IMX219);
  g_regs[0x0100] = 1;
  assert(bcm2835_camera_sensor_set_stream(&sensor, true) == 0);
  assert(sensor.streaming && g_writes == 0 && g_reads == 2);
  assert(bcm2835_camera_sensor_close(&sensor) == -EBUSY);
  assert(bcm2835_camera_sensor_set_stream(&sensor, false) == 0);
  assert(bcm2835_camera_sensor_close(&sensor) == 0);
  g_scenarios++;
}

static void test_fault_and_recovery(void)
{
  struct bcm2835_camera_sensor_s sensor;
  unsigned int recover_writes;
  int mode;

  for (mode = 0; mode < 4; mode++)
    {
      identify_ok(&sensor, BCM2835_CAMERA_SENSOR_IMX219);
      if (mode == 0)
        {
          g_fail_transfer = g_transfers + 2;
          assert(bcm2835_camera_sensor_set_stream(&sensor, true) == -EIO);
        }
      else if (mode == 1)
        {
          g_fail_after_write = true;
          g_fail_transfer = g_transfers + 2;
          assert(bcm2835_camera_sensor_set_stream(&sensor, true) == -EIO);
        }
      else
        {
          g_regs[0x0100] = mode == 2 ? 2 : 0;
          if (mode == 3)
            {
              g_fail_transfer = g_transfers + 3;
            }
          assert(bcm2835_camera_sensor_set_stream(&sensor, true) < 0);
        }
      assert(sensor.fault);
      assert(bcm2835_camera_sensor_close(&sensor) == -EUCLEAN);
      g_fail_transfer = 0;
      g_fail_after_write = false;
      recover_writes = g_writes;
      assert(bcm2835_camera_sensor_recover_stream_off(&sensor) == 0);
      assert(!sensor.fault && !sensor.streaming && g_regs[0x0100] == 0 &&
             g_writes == recover_writes + 1);
      assert(bcm2835_camera_sensor_close(&sensor) == 0);
      g_scenarios++;
    }

  identify_ok(&sensor, BCM2835_CAMERA_SENSOR_OV5647);
  g_regs[0x0100] = 1;
  assert(bcm2835_camera_sensor_set_stream(&sensor, false) == 0);
  g_regs[0x0100] = 1;
  g_fail_transfer = g_transfers + 1;
  assert(bcm2835_camera_sensor_recover_stream_off(&sensor) == -EIO);
  assert(sensor.fault);
  g_fail_transfer = 0;
  assert(bcm2835_camera_sensor_recover_stream_off(&sensor) == 0);
  assert(bcm2835_camera_sensor_close(&sensor) == 0);
  g_scenarios++;
}

static void test_mode_configuration(void)
{
  struct bcm2835_camera_sensor_s sensor;
  const struct bcm2835_camera_sensor_mode_s *mode;
  unsigned int writes;

  identify_ok(&sensor, BCM2835_CAMERA_SENSOR_IMX219);
  assert(bcm2835_camera_sensor_mode(BCM2835_CAMERA_SENSOR_IMX219,
                                    &mode) == 0);
  assert(mode->mode ==
           BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10 &&
         mode->width == 1640u && mode->height == 1232u &&
         mode->stride == 3296u && mode->data_lanes == 2u &&
         mode->data_type == 0x2bu &&
         mode->unpack == BCM2835_UNICAM_UNPACK_10 &&
         mode->pack == BCM2835_UNICAM_PACK_16 &&
         !mode->clock_noncontinuous);
  writes = g_writes;
  assert(bcm2835_camera_sensor_configure(
           &sensor,
           BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10) == 0);
  assert(sensor.configured &&
         sensor.mode ==
           BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10);
  assert(g_writes == writes + 43u);
  assert(g_regs[0x0100] == 0 && g_regs[0x0114] == 1 &&
         g_regs[0x016c] == 0x06 && g_regs[0x016d] == 0x68 &&
         g_regs[0x016e] == 0x04 && g_regs[0x016f] == 0xd0 &&
         g_regs[0x018c] == 0x0a && g_regs[0x018d] == 0x0a &&
         g_regs[0x0174] == 0x01 && g_regs[0x0175] == 0x01);
  assert(bcm2835_camera_sensor_configure(
           &sensor,
           BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10) == -ENOTSUP);
  assert(bcm2835_camera_sensor_set_stream(&sensor, true) == 0);
  assert(bcm2835_camera_sensor_configure(
           &sensor,
           BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10) == -EBUSY);
  assert(bcm2835_camera_sensor_set_stream(&sensor, false) == 0);
  g_scenarios++;

  identify_ok(&sensor, BCM2835_CAMERA_SENSOR_OV5647);
  assert(bcm2835_camera_sensor_configure(
           &sensor,
           BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10) == -ENOTSUP);
  assert(g_writes == 0);
  assert(bcm2835_camera_sensor_set_delay(&sensor, delay_us, NULL) == 0);
  assert(bcm2835_camera_sensor_configure(
           &sensor,
           BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10) == 0);
  assert(g_delay_us == 5000u && g_regs[0x3808] == 2 &&
         g_regs[0x3809] == 0x80 && g_regs[0x380a] == 1 &&
         g_regs[0x380b] == 0xe0 && g_regs[0x0100] == 0);
  g_scenarios++;

  identify_ok(&sensor, BCM2835_CAMERA_SENSOR_IMX219);
  g_fail_transfer = (int)g_transfers + 1;
  writes = g_writes;
  assert(bcm2835_camera_sensor_configure(
           &sensor,
           BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10) == -EIO);
  assert(g_writes == writes && !sensor.fault && !sensor.configured);
  g_fail_transfer = 0;

  identify_ok(&sensor, BCM2835_CAMERA_SENSOR_IMX219);
  g_fail_transfer = (int)g_transfers + 53;
  writes = g_writes;
  assert(bcm2835_camera_sensor_configure(
           &sensor,
           BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10) == -EIO);
  assert(g_writes > writes && !sensor.fault && !sensor.configured);
  assert(g_regs[0x0100] == 0 && g_regs[0x016c] == 0 &&
         g_regs[0x016d] == 0 && g_regs[0x0114] == 0);
  g_fail_transfer = 0;

  identify_ok(&sensor, BCM2835_CAMERA_SENSOR_IMX219);
  g_fail_transfer = (int)g_transfers + 53;
  g_persistent_fail = true;
  assert(bcm2835_camera_sensor_configure(
           &sensor,
           BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10) == -EIO);
  assert(sensor.fault && !sensor.configured);
  g_fail_transfer = 0;
  g_persistent_fail = false;
  assert(bcm2835_camera_sensor_recover_stream_off(&sensor) == 0);
  assert(!sensor.fault && !sensor.configured && g_regs[0x0100] == 0);
  g_scenarios++;
}

int main(void)
{
  test_initialize_and_identify();
  test_identify_rejections();
  test_stream_transitions();
  test_fault_and_recovery();
  test_mode_configuration();

  printf("BCM2835 camera sensor tests passed: %u scenarios.\n", g_scenarios);
  return 0;
}
