/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "drivers/thermal/bcm2711_thermal.h"
#include "raspi4b_thermal.h"

#ifdef CONFIG_RASPI4B_THERMAL_SELFTEST
#  include "sinxos/fcntl.h"
#  include "sinxos/fs/fs.h"
#endif

#define THERMAL_MIN_MILLIDEGREES (-40000)
#define THERMAL_MAX_MILLIDEGREES 150000

static struct bcm2711_thermal_dev_s g_thermal;
static int g_thermal_ready;

static uint32_t raspi4b_thermal_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int raspi4b_thermal_zone(const void *fdt, int thermal_node,
                                int32_t *slope, int32_t *offset)
{
  const unsigned char *property;
  int zones;
  int zone;
  int matched = 0;
  int length;

  zones = dtb_path_offset(fdt, "/thermal-zones");
  if (zones < 0)
    {
      return -ENOENT;
    }

  for (zone = dtb_first_child(fdt, zones); zone >= 0;
       zone = dtb_next_child(fdt, zone))
    {
      int target = dtb_property_node(fdt, zone, "thermal-sensors");

      if (target < 0)
        {
          if (target != DTB_ERR_NOTFOUND)
            {
              return target;
            }

          continue;
        }

      if (target != thermal_node)
        {
          continue;
        }

      if (matched)
        {
          return -EINVAL;
        }

      property = dtb_property(fdt, zone, "coefficients", &length);
      if (property == NULL || length != 8)
        {
          return -EINVAL;
        }

      *slope = (int32_t)raspi4b_thermal_be32(property);
      *offset = (int32_t)raspi4b_thermal_be32(property + 4);
      matched = 1;
    }

  return matched ? 0 : -ENOENT;
}

int raspi4b_thermal_register(void)
{
  const void *fdt = fdt_get();
  const unsigned char *property;
  struct bcm2711_thermal_s sensor;
  unsigned long long address;
  unsigned long long size;
  unsigned long long extra_address;
  unsigned long long extra_size;
  int32_t slope;
  int32_t offset;
  int thermal;
  int avs;
  int soc;
  int simple;
  int length;
  int ret;

  if (fdt == NULL || dtb_check(fdt, fdt_get_size()) < 0)
    {
      return -EINVAL;
    }

  thermal = dtb_next_compatible(fdt, -1, "brcm,bcm2711-thermal");
  if (thermal < 0 ||
      dtb_next_compatible(fdt, thermal, "brcm,bcm2711-thermal") !=
        DTB_ERR_NOTFOUND)
    {
      return -ENODEV;
    }

  avs = dtb_parent(fdt, thermal);
  if (avs < 0 ||
      dtb_next_compatible(fdt, -1, "brcm,bcm2711-avs-monitor") != avs ||
      dtb_next_compatible(fdt, avs, "brcm,bcm2711-avs-monitor") !=
        DTB_ERR_NOTFOUND)
    {
      return -ENODEV;
    }

  soc = dtb_parent(fdt, avs);
  if (soc < 0 || dtb_parent(fdt, soc) != 0 ||
      dtb_node_name(fdt, soc) == NULL ||
      strcmp(dtb_node_name(fdt, soc), "soc") != 0 ||
      dtb_address_cells(fdt, soc) != 1 ||
      dtb_size_cells(fdt, soc) != 1)
    {
      return -ENODEV;
    }

  simple = -1;
  while ((simple = dtb_next_compatible(fdt, simple, "simple-bus")) >= 0 &&
         simple != soc)
    {
    }

  ret = dtb_node_available_recursive(fdt, thermal);
  if (ret != 1 || simple != soc)
    {
      return ret < 0 ? ret : -ENODEV;
    }

  if (dtb_property(fdt, thermal, "reg", &length) != NULL ||
      length != DTB_ERR_NOTFOUND ||
      dtb_translate_reg(fdt, avs, 0, &address, &size) < 0 ||
      dtb_reg(fdt, avs, 1, &extra_address, &extra_size) != DTB_ERR_NOTFOUND ||
      address != RASPI4B_AVS_MMIO_BASE ||
      size != RASPI4B_AVS_REG_SIZE)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, thermal, "#thermal-sensor-cells", &length);
  if (property == NULL || length != 4 ||
      raspi4b_thermal_be32(property) != 0)
    {
      return -EINVAL;
    }

  ret = raspi4b_thermal_zone(fdt, thermal, &slope, &offset);
  if (ret < 0 || slope == 0)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  sensor.base = (uintptr_t)address;
  sensor.size = (size_t)size;
  sensor.slope = slope;
  sensor.offset = offset;
  g_thermal.sensor = sensor;
  g_thermal_ready = 0;

  ret = bcm2711_thermal_register("/dev/thermal0", &g_thermal);
  if (ret == 0)
    {
      g_thermal_ready = 1;
    }

  return ret;
}

int raspi4b_thermal_get_sensor(struct bcm2711_thermal_s *sensor)
{
  if (sensor == NULL)
    {
      return -EINVAL;
    }
  if (!g_thermal_ready)
    {
      return -ENODEV;
    }
  *sensor = g_thermal.sensor;
  return 0;
}

#ifdef CONFIG_RASPI4B_THERMAL_SELFTEST
static int raspi4b_thermal_parse(const char *text, size_t length,
                                 int *millidegrees)
{
  unsigned int magnitude = 0;
  unsigned int start;
  size_t i;
  int negative = 0;

  if (length == 0 || text[length - 1] != '\n')
    {
      return -EINVAL;
    }

  start = 0;
  if (text[0] == '-')
    {
      negative = 1;
      start = 1;
    }

  if (start >= length - 1)
    {
      return -EINVAL;
    }

  for (i = start; i < length - 1; i++)
    {
      unsigned int digit;

      if (text[i] < '0' || text[i] > '9')
        {
          return -EINVAL;
        }

      digit = (unsigned int)(text[i] - '0');
      if (magnitude > (2147483647u - digit) / 10u)
        {
          return -ERANGE;
        }

      magnitude = magnitude * 10u + digit;
    }

  if (negative)
    {
      if (magnitude > 2147483648u)
        {
          return -ERANGE;
        }

      *millidegrees = magnitude == 2147483648u ?
                      INT32_MIN : -(int)magnitude;
    }
  else
    {
      *millidegrees = (int)magnitude;
    }

  return 0;
}

int raspi4b_thermal_selftest(int *millidegrees, uint32_t *raw)
{
  struct file file;
  char line[32];
  uint32_t code;
  int direct;
  int parsed;
  int ret;
  int close_ret;
  ssize_t count;

  if (millidegrees == NULL || raw == NULL)
    {
      return -EINVAL;
    }

  if (!g_thermal_ready)
    {
      return -ENODEV;
    }

  ret = bcm2711_thermal_read(&g_thermal.sensor, raw, &code, &direct);
  if (ret < 0)
    {
      return ret;
    }

  if (direct < THERMAL_MIN_MILLIDEGREES ||
      direct > THERMAL_MAX_MILLIDEGREES)
    {
      return -ERANGE;
    }

  ret = file_open(&file, "/dev/thermal0", O_RDONLY);
  if (ret < 0)
    {
      return ret;
    }

  count = file_read(&file, line, sizeof(line));
  close_ret = file_close(&file);
  if (count <= 0)
    {
      return count < 0 ? (int)count : -EIO;
    }

  ret = raspi4b_thermal_parse(line, (size_t)count, &parsed);
  if (ret == 0 && parsed != direct)
    {
      ret = -EIO;
    }

  if (ret == 0 && close_ret < 0)
    {
      ret = close_ret;
    }

  if (ret == 0)
    {
      *millidegrees = direct;
    }

  return ret;
}
#endif
