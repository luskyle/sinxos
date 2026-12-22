// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_camera_probe.h"

static uint8_t g_regs[0x10000];
static unsigned int g_scenarios;
static unsigned int g_events[256];
static unsigned int g_event_count;
static unsigned int g_gpio_get_state;
static unsigned int g_gpio_get_config;
static unsigned int g_gpio_sets;
static unsigned int g_board_init;
static unsigned int g_board_close;
static unsigned int g_board_recover;
static unsigned int g_i2c_transfers;
static bool g_gpio_state;
static unsigned int g_gpio_direction = 1u;
static unsigned int g_gpio_polarity;
static bool g_irq;
static enum bcm2835_camera_sensor_type_e g_type =
  BCM2835_CAMERA_SENSOR_IMX219;
static bool g_resource_active = true;
static bool g_fail_gpio_get;
static bool g_fail_gpio_config;
static bool g_fail_gpio_set;
static bool g_fail_gpio_readback;
static bool g_gpio_set_applies;
static bool g_fail_board_init;
static bool g_fail_board_close;
static bool g_fail_board_recover;
static bool g_fail_i2c;
static bool g_wrong_chip_id;
static bool g_board_initialized;
static uint8_t g_board_channel;
static uint32_t g_board_min;
static uint32_t g_board_max;
static unsigned int g_udelays;

enum event_e
{
  EVENT_GPIO_STATE,
  EVENT_GPIO_CONFIG,
  EVENT_GPIO_SET,
  EVENT_BOARD_INIT,
  EVENT_BOARD_CLOSE,
  EVENT_BOARD_RECOVER,
  EVENT_I2C
};

bool up_interrupt_context(void)
{
  return g_irq;
}

void up_udelay(unsigned int microseconds)
{
  g_udelays += microseconds;
}

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

const char *fdt_get(void)
{
  return (const char *)1;
}

uint32_t fdt_get_size(void)
{
  return 1u;
}

int raspi4b_mailbox_initialize(uintptr_t *base, uint32_t *bus)
{
  *base = 0xfe00b880u;
  *bus = 0xc0000000u;
  return 0;
}

int raspi4b_camera_sensor_resources_parse(
  const void *fdt, unsigned int size,
  struct raspi4b_camera_sensor_resources_s *result)
{
  (void)fdt; (void)size;
  memset(result, 0, sizeof(*result));
  result->present = true;
  result->active = g_resource_active;
  result->type = g_type;
  result->address = g_type == BCM2835_CAMERA_SENSOR_IMX219 ? 0x10 : 0x36;
  result->i2c_channel = 1u;
  result->power_gpio_line = 5u;
  result->power_active_high = true;
  result->csi_index = 1u;
  result->xclk_hz = g_type == BCM2835_CAMERA_SENSOR_IMX219 ?
                    24000000u : 25000000u;
  return 0;
}

int bcm2835_firmware_gpio_initialize(struct bcm2835_firmware_gpio_s *gpio,
                                     uintptr_t base, uint32_t bus)
{
  gpio->mailbox_base = base;
  gpio->mailbox_bus_address = bus;
  return 0;
}

int bcm2835_firmware_gpio_get_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool *state)
{
  (void)gpio;
  assert(line == 5u);
  event(EVENT_GPIO_STATE);
  g_gpio_get_state++;
  if (g_fail_gpio_get)
    {
      return -EIO;
    }
  *state = (g_fail_gpio_readback && g_gpio_sets > 0) ?
           !g_gpio_state : g_gpio_state;
  return 0;
}

int bcm2835_firmware_gpio_get_config(
  struct bcm2835_firmware_gpio_s *gpio, unsigned int line,
  struct bcm2835_firmware_gpio_config_s *config)
{
  (void)gpio;
  assert(line == 5u);
  event(EVENT_GPIO_CONFIG);
  g_gpio_get_config++;
  if (g_fail_gpio_config)
    {
      return -EIO;
    }
  memset(config, 0, sizeof(*config));
  config->direction = g_gpio_direction;
  config->polarity = g_gpio_polarity;
  return 0;
}

int bcm2835_firmware_gpio_set_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool state)
{
  (void)gpio;
  assert(line == 5u);
  event(EVENT_GPIO_SET);
  g_gpio_sets++;
  if (g_fail_gpio_set && !g_gpio_set_applies)
    {
      return -EIO;
    }
  g_gpio_state = state;
  return g_fail_gpio_set ? -EIO : 0;
}

static int fake_transfer(struct i2c_master_s *master,
                         struct i2c_msg_s *messages, int count)
{
  uint16_t reg;

  (void)master;
  event(EVENT_I2C);
  g_i2c_transfers++;
  if (g_fail_i2c)
    {
      return -EIO;
    }
  reg = ((uint16_t)messages[0].buffer[0] << 8) | messages[0].buffer[1];
  if (count == 1)
    {
      g_regs[reg] = messages[0].buffer[2];
      if (messages[0].length == 4)
        {
          g_regs[reg + 1u] = messages[0].buffer[3];
        }
    }
  else
    {
      memcpy(messages[1].buffer, &g_regs[reg], (size_t)messages[1].length);
    }
  return 0;
}

static const struct i2c_ops_s g_i2c_ops =
{
  .transfer = fake_transfer
};

int raspi4b_i2c_board_initialize_mux(struct raspi4b_i2c_board_s *board,
                                     unsigned int channel,
                                     uint32_t minimum, uint32_t maximum)
{
  event(EVENT_BOARD_INIT);
  g_board_init++;
  g_board_channel = (uint8_t)channel;
  g_board_min = minimum;
  g_board_max = maximum;
  board->bus.device.ops = &g_i2c_ops;
  g_board_initialized = true;
  return g_fail_board_init ? -EIO : 0;
}

int raspi4b_i2c_board_close(struct raspi4b_i2c_board_s *board)
{
  event(EVENT_BOARD_CLOSE);
  g_board_close++;
  if (g_fail_board_close)
    {
      return -EIO;
    }
  memset(board, 0, sizeof(*board));
  g_board_initialized = false;
  return 0;
}

int raspi4b_i2c_board_recover_close(struct raspi4b_i2c_board_s *board)
{
  event(EVENT_BOARD_RECOVER);
  g_board_recover++;
  if (g_fail_board_recover)
    {
      return -EIO;
    }
  memset(board, 0, sizeof(*board));
  g_board_initialized = false;
  return 0;
}

static void model_reset(enum bcm2835_camera_sensor_type_e type)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_type = type;
  g_resource_active = true;
  if (type == BCM2835_CAMERA_SENSOR_IMX219)
    {
      g_regs[0] = 0x02;
      g_regs[1] = 0x19;
    }
  else
    {
      g_regs[0x300a] = 0x56;
      g_regs[0x300b] = 0x47;
    }
  g_event_count = 0;
  g_gpio_get_state = 0;
  g_gpio_get_config = 0;
  g_gpio_sets = 0;
  g_board_init = 0;
  g_board_close = 0;
  g_board_recover = 0;
  g_i2c_transfers = 0;
  g_gpio_state = false;
  g_gpio_direction = 1u;
  g_gpio_polarity = 0;
  g_irq = false;
  g_fail_gpio_get = false;
  g_fail_gpio_config = false;
  g_fail_gpio_set = false;
  g_fail_gpio_readback = false;
  g_gpio_set_applies = true;
  g_fail_board_init = false;
  g_fail_board_close = false;
  g_fail_board_recover = false;
  g_fail_i2c = false;
  g_wrong_chip_id = false;
  g_board_initialized = false;
  g_board_channel = 0;
  g_board_min = 0;
  g_board_max = 0;
  g_udelays = 0;
}

static void initialize_ok(struct raspi4b_camera_probe_s *probe)
{
  memset(probe, 0, sizeof(*probe));
  assert(raspi4b_camera_probe_initialize(probe, 250000000u,
                                         500000000u) == 0);
  assert(probe->ready && !probe->fault && g_event_count == 0);
}

static void identify_ok(struct raspi4b_camera_probe_s *probe)
{
  initialize_ok(probe);
  assert(raspi4b_camera_probe_identify(probe) == 0);
  assert(probe->identified && probe->sensor.identified &&
         probe->power_current);
  assert(g_board_channel == 1u && g_board_min == 250000000u &&
         g_board_max == 500000000u);
}

static void test_initialize(void)
{
  struct raspi4b_camera_probe_s probe;
  struct raspi4b_camera_probe_s sentinel;

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  assert(raspi4b_camera_probe_initialize(NULL, 1, 2) == -EINVAL);
  memset(&probe, 0, sizeof(probe));
  assert(raspi4b_camera_probe_initialize(&probe, 0, 2) == -EINVAL);
  assert(raspi4b_camera_probe_initialize(&probe, 3, 2) == -EINVAL);
  g_resource_active = false;
  assert(raspi4b_camera_probe_initialize(&probe, 1, 2) == -ENODEV);
  assert(probe.identity == NULL);
  g_resource_active = true;
  memset(&sentinel, 0x5a, sizeof(sentinel));
  sentinel.identity = NULL;
  probe = sentinel;
  assert(raspi4b_camera_probe_initialize(&probe, 250000000u,
                                         500000000u) == 0);
  assert(g_event_count == 0 && g_gpio_get_state == 0 &&
         g_board_init == 0);
  assert(raspi4b_camera_probe_initialize(&probe, 250000000u,
                                         500000000u) == -EBUSY);
  assert(raspi4b_camera_probe_close(&probe) == 0);
  g_scenarios++;
}

static void test_identify_and_close(void)
{
  struct raspi4b_camera_probe_s probe;
  unsigned int sets;

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  identify_ok(&probe);
  assert(g_gpio_get_state == 2 && g_gpio_get_config == 1 &&
         g_gpio_sets == 1 && g_board_init == 1 && g_i2c_transfers == 1);
  assert(g_events[0] == EVENT_GPIO_STATE &&
         g_events[1] == EVENT_GPIO_CONFIG &&
         g_events[2] == EVENT_GPIO_SET &&
         g_events[3] == EVENT_GPIO_STATE &&
         g_events[4] == EVENT_BOARD_INIT &&
         g_events[5] == EVENT_I2C);
  sets = g_gpio_sets;
  g_event_count = 0;
  assert(raspi4b_camera_probe_close(&probe) == 0);
  assert(probe.identity == NULL && !g_gpio_state &&
         g_board_close == 1 && g_gpio_sets == sets + 1);
  assert(g_events[0] == EVENT_BOARD_CLOSE &&
         g_events[1] == EVENT_GPIO_STATE &&
         g_events[2] == EVENT_GPIO_SET &&
         g_events[3] == EVENT_GPIO_STATE);

  model_reset(BCM2835_CAMERA_SENSOR_OV5647);
  g_gpio_state = true;
  identify_ok(&probe);
  assert(g_gpio_sets == 0 && g_i2c_transfers == 2);
  assert(raspi4b_camera_probe_close(&probe) == 0);
  assert(g_gpio_state && g_gpio_sets == 0);
  g_scenarios++;
}

static void test_identify_failures(void)
{
  struct raspi4b_camera_probe_s probe;
  int mode;

  for (mode = 0; mode < 8; mode++)
    {
      model_reset(BCM2835_CAMERA_SENSOR_IMX219);
      initialize_ok(&probe);
      if (mode == 0) g_fail_gpio_get = true;
      if (mode == 1) g_fail_gpio_config = true;
      if (mode == 2) g_gpio_direction = 0;
      if (mode == 3) g_gpio_polarity = 1;
      if (mode == 4) g_fail_gpio_set = true;
      if (mode == 5) { g_fail_gpio_readback = true; g_fail_gpio_get = false; }
      if (mode == 6) g_fail_board_init = true;
      if (mode == 7) g_fail_i2c = true;
      assert(raspi4b_camera_probe_identify(&probe) < 0);
      if (mode < 2 || mode == 2 || mode == 3)
        {
          assert(!probe.fault);
          assert(raspi4b_camera_probe_close(&probe) == 0);
        }
      else
        {
          assert(probe.fault);
          g_fail_gpio_readback = false;
          g_fail_gpio_set = false;
          g_fail_board_init = false;
          g_fail_i2c = false;
          assert(raspi4b_camera_probe_recover_close(&probe) == 0);
          assert(probe.identity == NULL);
          assert(!g_gpio_state);
        }
      g_scenarios++;
    }

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  initialize_ok(&probe);
  g_regs[0] = 0;
  assert(raspi4b_camera_probe_identify(&probe) == -ENODEV);
  assert(probe.fault && !probe.sensor.ready);
  assert(raspi4b_camera_probe_recover_close(&probe) == 0);
  assert(!g_gpio_state);
  g_scenarios++;
}

static void test_cleanup_failures(void)
{
  struct raspi4b_camera_probe_s probe;

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  identify_ok(&probe);
  g_fail_board_close = true;
  assert(raspi4b_camera_probe_close(&probe) == -EIO);
  assert(probe.fault && probe.board_initialized &&
         !probe.sensor_initialized && g_gpio_state);
  g_fail_board_close = false;
  assert(raspi4b_camera_probe_recover_close(&probe) == 0);
  assert(g_board_recover == 1 && !g_gpio_state);
  g_scenarios++;

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  identify_ok(&probe);
  g_fail_gpio_set = true;
  g_gpio_set_applies = false;
  assert(raspi4b_camera_probe_close(&probe) == -EIO);
  assert(probe.fault && !probe.board_initialized && g_gpio_state);
  g_fail_gpio_set = false;
  assert(raspi4b_camera_probe_recover_close(&probe) == 0);
  assert(!g_gpio_state);
  g_scenarios++;

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  identify_ok(&probe);
  g_fail_board_recover = true;
  assert(raspi4b_camera_probe_identify(&probe) == 0);
  probe.fault = true;
  assert(raspi4b_camera_probe_recover_close(&probe) == -EIO);
  assert(probe.fault && probe.board_initialized);
  g_fail_board_recover = false;
  assert(raspi4b_camera_probe_recover_close(&probe) == 0);
  g_scenarios++;

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  identify_ok(&probe);
  g_gpio_state = false;
  assert(raspi4b_camera_probe_close(&probe) == -EUCLEAN);
  assert(probe.fault && !probe.board_initialized && !g_gpio_state);
  assert(raspi4b_camera_probe_recover_close(&probe) == 0);
  g_scenarios++;

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  identify_ok(&probe);
  g_irq = true;
  assert(raspi4b_camera_probe_close(&probe) == -EPERM);
  assert(raspi4b_camera_probe_recover_close(&probe) == -EPERM);
  g_irq = false;
  assert(raspi4b_camera_probe_close(&probe) == 0);
  g_scenarios++;
}

static void test_mode_configuration(void)
{
  struct raspi4b_camera_probe_s probe;

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  initialize_ok(&probe);
  assert(raspi4b_camera_probe_configure(
           &probe,
           BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10) == -ENODEV);
  identify_ok(&probe);
  assert(raspi4b_camera_probe_configure(
           &probe,
           BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10) == 0);
  assert(probe.sensor.configured && !probe.fault);
  assert(raspi4b_camera_probe_configure(
           &probe,
           (enum bcm2835_camera_sensor_mode_e)99) == -EINVAL);
  assert(!probe.fault);
  assert(raspi4b_camera_probe_close(&probe) == 0);
  assert(!g_gpio_state);
  g_scenarios++;

  model_reset(BCM2835_CAMERA_SENSOR_OV5647);
  identify_ok(&probe);
  assert(raspi4b_camera_probe_configure(
           &probe,
           BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10) == 0);
  assert(probe.sensor.configured && g_udelays >= 5000u);
  assert(raspi4b_camera_probe_close(&probe) == 0);
  g_scenarios++;

  model_reset(BCM2835_CAMERA_SENSOR_IMX219);
  identify_ok(&probe);
  g_fail_i2c = true;
  assert(raspi4b_camera_probe_configure(
           &probe,
           BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10) == -EIO);
  assert(!probe.fault && !probe.sensor.fault &&
         !probe.sensor.configured);
  g_fail_i2c = false;
  assert(raspi4b_camera_probe_close(&probe) == 0);
  assert(!g_gpio_state);
  g_scenarios++;
}

int main(void)
{
  test_initialize();
  test_identify_and_close();
  test_identify_failures();
  test_cleanup_failures();
  test_mode_configuration();

  printf("Raspberry Pi 4B camera probe tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
