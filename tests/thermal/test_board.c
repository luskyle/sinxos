/****************************************************************************
 * tests/thermal/test_board.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>
#include "drivers/thermal/bcm2711_thermal.h"
#include "bsp/arm64/raspi4b/src/raspi4b_thermal.h"

static void *blob;
static unsigned int calls;
static int register_error;
static uintptr_t registered_base;
static size_t registered_size;
static int32_t registered_slope;
static int32_t registered_offset;

const char *fdt_get(void)
{
  return blob;
}

uint32_t fdt_get_size(void)
{
  return fdt_totalsize(blob);
}

int bcm2711_thermal_register(const char *path,
                             struct bcm2711_thermal_dev_s *dev)
{
  assert(strcmp(path, "/dev/thermal0") == 0);
  calls++;
  registered_base = dev->sensor.base;
  registered_size = dev->sensor.size;
  registered_slope = dev->sensor.slope;
  registered_offset = dev->sensor.offset;
  return register_error;
}

int raspi4b_thermal_register(void);

static int node(const char *path)
{
  int offset = fdt_path_offset(blob, path);
  assert(offset >= 0);
  return offset;
}

static void set_u32(const char *path, const char *property, uint32_t value)
{
  fdt32_t cell = cpu_to_fdt32(value);
  assert(fdt_setprop(blob, node(path), property, &cell, sizeof(cell)) == 0);
}

static void set_reg(const char *path, uint32_t address, uint32_t size)
{
  fdt32_t reg[] = { cpu_to_fdt32(address), cpu_to_fdt32(size) };
  assert(fdt_setprop(blob, node(path), "reg", reg, sizeof(reg)) == 0);
}

static void set_coefficients(uint32_t slope, uint32_t offset)
{
  fdt32_t coefficients[] =
  {
    cpu_to_fdt32(slope), cpu_to_fdt32(offset)
  };
  assert(fdt_setprop(blob, node("/thermal-zones/cpu-thermal"),
                     "coefficients", coefficients,
                     sizeof(coefficients)) == 0);
}

static void set_sensor_target(uint32_t phandle)
{
  set_u32("/thermal-zones/cpu-thermal", "thermal-sensors", phandle);
}

int main(int argc, char **argv)
{
  fdt32_t range[] =
  {
    cpu_to_fdt32(0x7d5d2000), cpu_to_fdt32(0),
    cpu_to_fdt32(0xfd5d2000), cpu_to_fdt32(0xf00)
  };
  static const char avs_compatible[] =
    "brcm,bcm2711-avs-monitor\0syscon\0simple-mfd";
  FILE *input;
  long size;
  void *original;
  int avs;
  int thermal;
  int zones;
  int duplicate;
  int zone;

  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0);
  rewind(input);
  original = malloc((size_t)size);
  blob = malloc((size_t)size + 8192);
  assert(original != NULL && blob != NULL);
  assert(fread(original, 1, (size_t)size, input) == (size_t)size);
  assert(fclose(input) == 0);
  assert(fdt_open_into(original, blob, (int)size + 8192) == 0);
  free(original);

  assert(fdt_setprop_string(blob, node("/soc"), "compatible",
                            "simple-bus") == 0);
  assert(fdt_appendprop(blob, node("/soc"), "ranges", range,
                        sizeof(range)) == 0);
  avs = fdt_add_subnode(blob, node("/soc"), "avs-monitor@7d5d2000");
  assert(avs >= 0);
  assert(fdt_setprop(blob, avs, "compatible", avs_compatible,
                     sizeof(avs_compatible)) == 0);
  assert(fdt_setprop(blob, avs, "reg", (fdt32_t[]){
                     cpu_to_fdt32(0x7d5d2000),
                     cpu_to_fdt32(0xf00) }, 8) == 0);
  thermal = fdt_add_subnode(blob, avs, "thermal");
  assert(thermal >= 0);
  assert(fdt_setprop_string(blob, thermal, "compatible",
                            "brcm,bcm2711-thermal") == 0);
  set_u32("/soc/avs-monitor@7d5d2000/thermal",
          "#thermal-sensor-cells", 0);
  set_u32("/soc/avs-monitor@7d5d2000/thermal", "phandle", 0x55);

  zones = fdt_add_subnode(blob, node("/"), "thermal-zones");
  assert(zones >= 0);
  zone = fdt_add_subnode(blob, zones, "cpu-thermal");
  assert(zone >= 0);
  set_sensor_target(0x55);
  set_coefficients((uint32_t)-487, 410040);

  struct bcm2711_thermal_s sensor;
  assert(raspi4b_thermal_get_sensor(NULL) == -EINVAL);
  assert(raspi4b_thermal_get_sensor(&sensor) == -ENODEV);
  assert(raspi4b_thermal_register() == 0 && calls == 1);
  assert(registered_base == 0xfd5d2000u &&
         registered_size == 0xf00u &&
         registered_slope == -487 && registered_offset == 410040);
  assert(!raspi4b_thermal_get_sensor(&sensor) &&
         sensor.base == registered_base && sensor.size == registered_size &&
         sensor.slope == registered_slope && sensor.offset == registered_offset);

  calls = 0;
  assert(fdt_setprop_string(
           blob, node("/soc/avs-monitor@7d5d2000/thermal"),
           "status", "disabled") == 0);
  assert(raspi4b_thermal_register() == -ENODEV && calls == 0);
  assert(fdt_delprop(blob, node("/soc/avs-monitor@7d5d2000/thermal"),
                     "status") == 0);

  assert(fdt_setprop_string(blob, node("/soc/avs-monitor@7d5d2000"),
                            "status", "disabled") == 0);
  assert(raspi4b_thermal_register() == -ENODEV && calls == 0);
  assert(fdt_delprop(blob, node("/soc/avs-monitor@7d5d2000"),
                     "status") == 0);

  set_reg("/soc/avs-monitor@7d5d2000", 0x7d5d2004, 0xf00);
  assert(raspi4b_thermal_register() == -EINVAL && calls == 0);
  set_reg("/soc/avs-monitor@7d5d2000", 0x7d5d2000, 0xeff);
  assert(raspi4b_thermal_register() == -EINVAL && calls == 0);
  set_reg("/soc/avs-monitor@7d5d2000", 0x7d5d2000, 0xf00);

  set_u32("/soc/avs-monitor@7d5d2000/thermal",
          "#thermal-sensor-cells", 1);
  assert(raspi4b_thermal_register() == -EINVAL && calls == 0);
  set_u32("/soc/avs-monitor@7d5d2000/thermal",
          "#thermal-sensor-cells", 0);

  set_reg("/soc/avs-monitor@7d5d2000/thermal", 0, 4);
  assert(raspi4b_thermal_register() == -EINVAL && calls == 0);
  assert(fdt_delprop(blob, node("/soc/avs-monitor@7d5d2000/thermal"),
                     "reg") == 0);

  set_coefficients((uint32_t)-487, 410040);
  assert(fdt_setprop(blob, node("/thermal-zones/cpu-thermal"),
                     "coefficients", NULL, 0) == 0);
  assert(raspi4b_thermal_register() == -EINVAL && calls == 0);
  set_coefficients(0, 410040);
  assert(raspi4b_thermal_register() == -EINVAL && calls == 0);
  set_coefficients((uint32_t)-487, 410040);

  set_sensor_target(0x56);
  assert(raspi4b_thermal_register() == -ENOENT && calls == 0);
  assert(fdt_delprop(blob, node("/thermal-zones/cpu-thermal"),
                     "thermal-sensors") == 0);
  assert(raspi4b_thermal_register() == -ENOENT && calls == 0);
  set_sensor_target(0x55);

  duplicate = fdt_add_subnode(blob, node("/thermal-zones"),
                              "extra-thermal");
  assert(duplicate >= 0);
  set_u32("/thermal-zones/extra-thermal", "thermal-sensors", 0x55);
  {
    fdt32_t coefficients[] =
    {
      cpu_to_fdt32((uint32_t)-487), cpu_to_fdt32(410040)
    };
    assert(fdt_setprop(blob, node("/thermal-zones/extra-thermal"),
                       "coefficients", coefficients,
                       sizeof(coefficients)) == 0);
  }
  assert(raspi4b_thermal_register() == -EINVAL && calls == 0);
  assert(fdt_del_node(blob, node("/thermal-zones/extra-thermal")) == 0);

  duplicate = fdt_add_subnode(blob, node("/soc/avs-monitor@7d5d2000"),
                              "thermal-extra");
  assert(duplicate >= 0);
  assert(fdt_setprop_string(blob, node(
                              "/soc/avs-monitor@7d5d2000/thermal-extra"),
                            "compatible",
                            "brcm,bcm2711-thermal") == 0);
  assert(raspi4b_thermal_register() == -ENODEV && calls == 0);
  assert(fdt_del_node(blob, node(
                        "/soc/avs-monitor@7d5d2000/thermal-extra")) == 0);

  register_error = -EEXIST;
  assert(raspi4b_thermal_register() == -EEXIST && calls == 1);
  free(blob);
  puts("BCM2711 thermal device-tree validation tests passed.");
  return 0;
}
