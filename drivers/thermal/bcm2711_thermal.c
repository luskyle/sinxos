/****************************************************************************
 * drivers/thermal/bcm2711_thermal.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register and conversion behavior cross-checked against Linux v6.12
 * drivers/thermal/broadcom/bcm2711_thermal.c. The implementation is
 * original and does not copy the GPL-2.0+ source.
 */

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_thermal.h"

#define BCM2711_THERMAL_VALID_MASK ((1u << 16) | (1u << 10))
#define BCM2711_THERMAL_DATA_MASK  0x3ffu

int bcm2711_thermal_validate(const struct bcm2711_thermal_s *sensor)
{
  if (sensor == NULL || sensor->base == 0 ||
      (sensor->base & 3u) != 0 ||
      sensor->base > UINTPTR_MAX - BCM2711_THERMAL_REG_OFFSET ||
      sensor->size < BCM2711_THERMAL_MIN_SIZE ||
      sensor->slope == 0)
    {
      return -EINVAL;
    }

  return 0;
}

int bcm2711_thermal_read(const struct bcm2711_thermal_s *sensor,
                         uint32_t *raw, uint32_t *code,
                         int *millidegrees)
{
  uint32_t raw_value;
  uint32_t code_value;
  int64_t temperature;
  int ret;

  if (raw == NULL || code == NULL || millidegrees == NULL)
    {
      return -EINVAL;
    }

  ret = bcm2711_thermal_validate(sensor);
  if (ret < 0)
    {
      return ret;
    }

  raw_value = getreg32(sensor->base + BCM2711_THERMAL_REG_OFFSET);
  if ((raw_value & BCM2711_THERMAL_VALID_MASK) == 0)
    {
      return -EIO;
    }

  code_value = raw_value & BCM2711_THERMAL_DATA_MASK;
  temperature = (int64_t)sensor->slope * (int64_t)code_value +
                (int64_t)sensor->offset;
  if (temperature < INT32_MIN || temperature > INT32_MAX)
    {
      return -ERANGE;
    }

  *raw = raw_value;
  *code = code_value;
  *millidegrees = (int)temperature;
  return 0;
}

int bcm2711_thermal_read_millidegrees(
  const struct bcm2711_thermal_s *sensor, int *millidegrees)
{
  uint32_t raw;
  uint32_t code;
  int result;
  int ret;

  if (millidegrees == NULL)
    {
      return -EINVAL;
    }

  ret = bcm2711_thermal_read(sensor, &raw, &code, &result);
  if (ret < 0)
    {
      return ret;
    }

  *millidegrees = result;
  return 0;
}
