// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfdt.h>

#include "raspi4b_camera_sensor_resources.h"

#define CAPACITY (128u * 1024u)
#define SENSOR "/soc/i2c0mux/i2c@1/imx219@10"
#define I2C1 "/soc/i2c0mux/i2c@1"
#define GPIO "/soc/firmware/gpio"
#define REGULATOR "/cam1_regulator"
#define CLOCK "/cam1_clk"

static unsigned char g_raw[CAPACITY];
static unsigned char g_opened[CAPACITY];
static unsigned char g_work[CAPACITY];
static unsigned int g_scenarios;

static void reset(void)
{
  memcpy(g_work, g_opened, sizeof(g_work));
}

static int offset(const char *path)
{
  int ret = fdt_path_offset(g_work, path);

  assert(ret >= 0);
  return ret;
}

static void set_u32(const char *path, const char *property, uint32_t value)
{
  assert(fdt_setprop_u32(g_work, offset(path), property, value) == 0);
}

static void set_u32s(const char *path, const char *property,
                     const uint32_t *values, unsigned int count)
{
  uint32_t encoded[4];

  assert(count <= 4);
  for (unsigned int index = 0; index < count; index++)
    {
      encoded[index] = cpu_to_fdt32(values[index]);
    }
  assert(fdt_setprop(g_work, offset(path), property, encoded,
                     (int)(count * 4u)) == 0);
}

static void set_string(const char *path, const char *property,
                       const char *value)
{
  assert(fdt_setprop_string(g_work, offset(path), property, value) == 0);
}

static void parse_ok(struct raspi4b_camera_sensor_resources_s *result)
{
  int ret = raspi4b_camera_sensor_resources_parse(
    g_work, fdt_totalsize(g_work), result);

  if (ret != 0)
    {
      fprintf(stderr, "unexpected camera parse failure: %d\n", ret);
    }
  assert(ret == 0);
  g_scenarios++;
}

static void expect_failure(void)
{
  struct raspi4b_camera_sensor_resources_s before;
  struct raspi4b_camera_sensor_resources_s after;

  memset(&before, 0x5a, sizeof(before));
  after = before;
  assert(raspi4b_camera_sensor_resources_parse(
           g_work, fdt_totalsize(g_work), &after) < 0);
  assert(memcmp(&before, &after, sizeof(before)) == 0);
  g_scenarios++;
}

static void test_success_and_absence(void)
{
  struct raspi4b_camera_sensor_resources_s result;

  reset();
  parse_ok(&result);
  assert(result.present && result.active &&
         result.type == BCM2835_CAMERA_SENSOR_IMX219 &&
         result.address == 0x10u && result.csi_index == 1u &&
         result.i2c_channel == 1u && result.power_gpio_line == 5u &&
         result.power_active_high && result.xclk_hz == 24000000u);
  assert(result.node > 0 && result.clock_node > 0 &&
         result.regulator_node > 0 && result.gpio_node > 0);

  reset();
  set_string(SENSOR, "status", "disabled");
  parse_ok(&result);
  assert(result.present && !result.active);

  reset();
  assert(fdt_del_node(g_work, offset(SENSOR)) == 0);
  parse_ok(&result);
  assert(!result.present && !result.active);
}

static void test_graph_mutations(void)
{
  int duplicate;

  reset();
  set_u32(SENSOR, "reg", 0x11u);
  expect_failure();

  reset();
  set_string(CLOCK, "status", "disabled");
  expect_failure();

  reset();
  set_u32(CLOCK, "clock-frequency", 25000000u);
  expect_failure();

  reset();
  set_u32(CLOCK, "#clock-cells", 1u);
  expect_failure();

  reset();
  set_string(REGULATOR, "compatible", "test,regulator");
  expect_failure();

  reset();
  assert(fdt_delprop(g_work, offset(SENSOR), "VANA-supply") == 0);
  expect_failure();

  reset();
  {
    int dummy = offset("/cam_dummy_reg");
    uint32_t phandle = fdt_get_phandle(g_work, dummy);

    assert(phandle != 0);
    set_u32(SENSOR, "VANA-supply", phandle);
  }
  expect_failure();

  reset();
  {
    uint32_t phandle = fdt_get_phandle(g_work, offset(GPIO));
    uint32_t bad[] = { phandle, 8u, 0u };

    assert(phandle != 0);
    set_u32s(REGULATOR, "gpio", bad, 3);
  }
  expect_failure();

  reset();
  {
    uint32_t phandle = fdt_get_phandle(g_work, offset(GPIO));
    uint32_t bad[] = { phandle, 5u, 1u };

    set_u32s(REGULATOR, "gpio", bad, 3);
  }
  expect_failure();

  reset();
  assert(fdt_delprop(g_work, offset(REGULATOR),
                     "enable-active-high") == 0);
  expect_failure();

  reset();
  set_string(GPIO, "status", "disabled");
  expect_failure();

  reset();
  set_u32(GPIO, "#gpio-cells", 1u);
  expect_failure();

  reset();
  assert(fdt_delprop(g_work,
                     offset(SENSOR "/port/endpoint"),
                     "remote-endpoint") == 0);
  expect_failure();

  reset();
  set_string("/soc/csi@7e801000", "status", "disabled");
  expect_failure();

  reset();
  duplicate = fdt_add_subnode(g_work, offset(I2C1), "ov5647@36");
  assert(duplicate >= 0);
  assert(fdt_setprop_string(g_work, duplicate, "compatible",
                            "ovti,ov5647") == 0);
  expect_failure();
}

int main(int argc, char **argv)
{
  FILE *stream;
  unsigned int size;

  assert(argc == 2);
  stream = fopen(argv[1], "rb");
  assert(stream != NULL);
  size = (unsigned int)fread(g_raw, 1, sizeof(g_raw), stream);
  assert(size > 0 && !ferror(stream));
  assert(fclose(stream) == 0);
  assert(fdt_check_header(g_raw) == 0);
  assert(fdt_open_into(g_raw, g_opened, sizeof(g_opened)) == 0);

  test_success_and_absence();
  test_graph_mutations();

  printf("Pi 4B camera sensor resource tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
