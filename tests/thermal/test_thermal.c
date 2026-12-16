/****************************************************************************
 * tests/thermal/test_thermal.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>

#include "drivers/thermal/bcm2711_thermal.h"

#define BASE 0xfd5d2000u

static uint32_t status;

uint32_t getreg32(unsigned long address)
{
  assert(address == BASE + BCM2711_THERMAL_REG_OFFSET);
  return status;
}

int main(void)
{
  struct bcm2711_thermal_s sensor =
  {
    .base = BASE,
    .size = 0xf00,
    .slope = -487,
    .offset = 410040
  };
  uint32_t raw = 0xaaaaaaaa;
  uint32_t code = 0xbbbbbbbb;
  int temperature = 0x7fffffff;

  assert(bcm2711_thermal_validate(NULL) == -EINVAL);
  sensor.base = 0;
  assert(bcm2711_thermal_validate(&sensor) == -EINVAL);
  sensor.base = BASE + 1;
  assert(bcm2711_thermal_validate(&sensor) == -EINVAL);
  sensor.base = UINTPTR_MAX - 0x1ff;
  assert(bcm2711_thermal_validate(&sensor) == -EINVAL);
  sensor.base = BASE;
  sensor.size = BCM2711_THERMAL_MIN_SIZE - 1;
  assert(bcm2711_thermal_validate(&sensor) == -EINVAL);
  sensor.size = 0xf00;
  sensor.slope = 0;
  assert(bcm2711_thermal_validate(&sensor) == -EINVAL);
  sensor.slope = -487;
  assert(bcm2711_thermal_validate(&sensor) == 0);

  assert(bcm2711_thermal_read(NULL, &raw, &code, &temperature) == -EINVAL);
  assert(bcm2711_thermal_read(&sensor, NULL, &code, &temperature) == -EINVAL);
  assert(bcm2711_thermal_read(&sensor, &raw, NULL, &temperature) == -EINVAL);
  assert(bcm2711_thermal_read(&sensor, &raw, &code, NULL) == -EINVAL);
  assert(bcm2711_thermal_read_millidegrees(&sensor, NULL) == -EINVAL);

  status = (1u << 16) | 800u;
  assert(bcm2711_thermal_read(&sensor, &raw, &code, &temperature) == 0);
  assert(raw == status && code == 800 && temperature == 20440);

  status = (1u << 10) | 801u;
  temperature = 0;
  assert(bcm2711_thermal_read_millidegrees(&sensor, &temperature) == 0);
  assert(temperature == 19953);

  status = 800u;
  raw = 0xaaaaaaaa;
  code = 0xbbbbbbbb;
  temperature = 0x7fffffff;
  assert(bcm2711_thermal_read(&sensor, &raw, &code, &temperature) == -EIO);
  assert(raw == 0xaaaaaaaa && code == 0xbbbbbbbb &&
         temperature == 0x7fffffff);

  sensor.slope = INT32_MAX;
  sensor.offset = INT32_MAX;
  status = (1u << 16) | 2u;
  raw = 0xaaaaaaaa;
  code = 0xbbbbbbbb;
  temperature = 0x7fffffff;
  assert(bcm2711_thermal_read(&sensor, &raw, &code, &temperature) == -ERANGE);
  assert(raw == 0xaaaaaaaa && code == 0xbbbbbbbb &&
         temperature == 0x7fffffff);

  sensor.slope = INT32_MIN;
  sensor.offset = INT32_MIN;
  status = (1u << 16) | 1u;
  assert(bcm2711_thermal_read(&sensor, &raw, &code, &temperature) == -ERANGE);

  puts("BCM2711 thermal driver tests passed.");
  return 0;
}
