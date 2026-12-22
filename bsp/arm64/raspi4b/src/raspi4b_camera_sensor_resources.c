/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_sensor_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_camera_sensor_resources.h"
#include "raspi4b_csi_dsi_resources.h"

#define SENSOR_I2C0_PATH       "/soc/i2c0mux/i2c@0"
#define SENSOR_I2C1_PATH       "/soc/i2c0mux/i2c@1"
#define SENSOR_MUX_PATH        "/soc/i2c0mux"
#define SENSOR_GPIO_PATH       "/soc/firmware/gpio"

struct sensor_binding_s
{
  const char *compatible;
  enum bcm2835_camera_sensor_type_e type;
  uint8_t address;
  uint32_t xclk_hz;
  const char *supply[3];
  const char *primary_supply;
};

static const struct sensor_binding_s g_sensor_bindings[2] =
{
  {
    "sony,imx219", BCM2835_CAMERA_SENSOR_IMX219, 0x10u, 24000000u,
    { "VANA-supply", "VDIG-supply", "VDDL-supply" }, "VANA-supply"
  },
  {
    "ovti,ov5647", BCM2835_CAMERA_SENSOR_OV5647, 0x36u, 25000000u,
    { "avdd-supply", "dovdd-supply", "dvdd-supply" }, "avdd-supply"
  }
};

static uint32_t sensor_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int sensor_u32(const void *fdt, int node, const char *name,
                      uint32_t *value)
{
  const unsigned char *property;
  int length;

  property = dtb_property(fdt, node, name, &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }
  if (length != 4)
    {
      return -EINVAL;
    }
  *value = sensor_be32(property);
  return 0;
}

static int sensor_regulator(const void *fdt, int sensor,
                            const char *property, int gpio, bool primary,
                            struct raspi4b_camera_sensor_resources_s *result)
{
  const unsigned char *value;
  uint32_t line;
  uint32_t flags;
  int controller;
  int regulator;
  int length;
  bool fixed = false;

  value = dtb_property(fdt, sensor, property, &length);
  if (value == NULL || length != 4)
    {
      return -EINVAL;
    }
  regulator = dtb_phandle_node(fdt, sensor_be32(value));
  if (regulator < 0 ||
      dtb_node_available_recursive(fdt, regulator) != 1 ||
      dtb_next_compatible(fdt, -1, "regulator-fixed") < 0)
    {
      return -EINVAL;
    }
  for (int match = dtb_next_compatible(fdt, -1, "regulator-fixed");
       match >= 0;
       match = dtb_next_compatible(fdt, match, "regulator-fixed"))
    {
      if (match == regulator)
        {
          fixed = true;
          break;
        }
    }
  if (!fixed)
    {
      return -EINVAL;
    }
  if (!primary)
    {
      return 0;
    }

  value = dtb_property(fdt, regulator, "gpio", &length);
  if (value == NULL || length != 12)
    {
      return -EINVAL;
    }
  controller = dtb_phandle_node(fdt, sensor_be32(value));
  line = sensor_be32(value + 4);
  flags = sensor_be32(value + 8);
  if (controller != gpio || line >= 8u || flags != 0u ||
      dtb_property(fdt, regulator, "enable-active-high", &length) == NULL ||
      length != 0)
    {
      return -EINVAL;
    }
  result->power_gpio_line = (uint8_t)line;
  result->power_active_high = true;
  result->regulator_node = regulator;
  return 0;
}

static int sensor_clock(const void *fdt, int sensor,
                        const struct sensor_binding_s *binding,
                        struct raspi4b_camera_sensor_resources_s *result)
{
  const unsigned char *property;
  uint32_t value;
  int clock;
  int length;
  int ret;

  property = dtb_property(fdt, sensor, "clocks", &length);
  if (property == NULL || length != 4)
    {
      return -EINVAL;
    }
  clock = dtb_phandle_node(fdt, sensor_be32(property));
  if (clock < 0 || dtb_node_available_recursive(fdt, clock) != 1 ||
      dtb_next_compatible(fdt, -1, "fixed-clock") != clock ||
      dtb_next_compatible(fdt, clock, "fixed-clock") != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  ret = sensor_u32(fdt, clock, "#clock-cells", &value);
  if (ret < 0 || value != 0u)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  ret = sensor_u32(fdt, clock, "clock-frequency", &value);
  if (ret < 0 || value != binding->xclk_hz)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  property = dtb_property(fdt, sensor, "clock-names", &length);
  if (property != NULL &&
      (length != (int)sizeof("xclk") ||
       memcmp(property, "xclk", sizeof("xclk")) != 0))
    {
      return -EINVAL;
    }
  result->clock_node = clock;
  result->xclk_hz = value;
  return 0;
}

static int sensor_parent(const void *fdt, int sensor, uint8_t *channel)
{
  int parent = dtb_parent(fdt, sensor);
  int channel0 = dtb_path_offset(fdt, SENSOR_I2C0_PATH);
  int channel1 = dtb_path_offset(fdt, SENSOR_I2C1_PATH);
  int mux = dtb_path_offset(fdt, SENSOR_MUX_PATH);

  if (parent < 0 || mux < 0 ||
      (parent != channel0 && parent != channel1) ||
      dtb_parent(fdt, parent) != mux ||
      dtb_node_available_recursive(fdt, parent) != 1 ||
      dtb_address_cells(fdt, parent) != 1 ||
      dtb_size_cells(fdt, parent) != 0)
    {
      return -EINVAL;
    }
  *channel = parent == channel0 ? 0u : 1u;
  return 0;
}

static int sensor_link(const struct raspi4b_csi_dsi_resources_s *csi,
                       const void *fdt, int sensor, uint8_t *index)
{
  unsigned int candidate;

  for (candidate = 0; candidate < 2u; candidate++)
    {
      int node;

      if (!csi->csi[candidate].active)
        {
          continue;
        }
      node = csi->csi[candidate].remote_endpoint;
      for (unsigned int depth = 0; depth < 5u; depth++)
        {
          if (node == sensor)
            {
              if (csi->csi[candidate].lane_count == 0 ||
                  csi->csi[candidate].lane_count >
                    (candidate == 1u ? 2u : 4u))
                {
                  return -EINVAL;
                }
              *index = (uint8_t)candidate;
              return 0;
            }
          if (node <= 0)
            {
              break;
            }
          node = dtb_parent(fdt, node);
        }
    }
  return -ENODEV;
}

int raspi4b_camera_sensor_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_camera_sensor_resources_s *resources)
{
  struct raspi4b_csi_dsi_resources_s csi;
  struct raspi4b_camera_sensor_resources_s local;
  const struct sensor_binding_s *binding = NULL;
  uint32_t value;
  uint8_t channel;
  uint8_t csi_index;
  bool seen = false;
  int sensor = -1;
  int gpio;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0 ||
      dtb_next_compatible(fdt, -1, "raspberrypi,4-model-b") != 0 ||
      dtb_next_compatible(fdt, 0, "raspberrypi,4-model-b") !=
        DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  memset(&local, 0, sizeof(local));
  for (unsigned int binding_index = 0; binding_index < 2u;
       binding_index++)
    {
      const struct sensor_binding_s *candidate =
        &g_sensor_bindings[binding_index];
      int match = dtb_next_compatible(fdt, -1, candidate->compatible);

      while (match >= 0)
        {
          int active = dtb_node_available_recursive(fdt, match);

          seen = true;
          if (active < 0)
            {
              return active;
            }
          if (active)
            {
              if (sensor >= 0)
                {
                  return -EINVAL;
                }
              sensor = match;
              binding = candidate;
            }
          match = dtb_next_compatible(fdt, match, candidate->compatible);
        }
      if (match != DTB_ERR_NOTFOUND)
        {
          return match;
        }
    }

  if (sensor < 0)
    {
      local.present = seen;
      *resources = local;
      return 0;
    }

  ret = raspi4b_csi_dsi_resources_parse(fdt, fdt_size, &csi);
  if (ret < 0)
    {
      return ret;
    }
  gpio = dtb_path_offset(fdt, SENSOR_GPIO_PATH);
  if (gpio < 0 || dtb_node_available_recursive(fdt, gpio) != 1 ||
      dtb_next_compatible(fdt, -1, "raspberrypi,firmware-gpio") != gpio ||
      dtb_next_compatible(fdt, gpio, "raspberrypi,firmware-gpio") !=
        DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  ret = sensor_u32(fdt, gpio, "#gpio-cells", &value);
  if (ret < 0 || value != 2u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = sensor_u32(fdt, sensor, "reg", &value);
  if (ret < 0 || value != binding->address)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  local.present = true;
  local.active = true;
  local.type = binding->type;
  local.address = binding->address;
  local.node = sensor;
  ret = sensor_parent(fdt, sensor, &channel);
  if (ret < 0)
    {
      return ret;
    }
  local.i2c_channel = channel;
  ret = sensor_clock(fdt, sensor, binding, &local);
  if (ret < 0)
    {
      return ret;
    }
  for (unsigned int supply = 0; supply < 3u; supply++)
    {
      ret = sensor_regulator(
        fdt, sensor, binding->supply[supply], gpio,
        strcmp(binding->supply[supply], binding->primary_supply) == 0,
        &local);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = sensor_link(&csi, fdt, sensor, &csi_index);
  if (ret < 0)
    {
      return ret;
    }
  local.csi_index = csi_index;
  local.gpio_node = gpio;
  *resources = local;
  return 0;
}
