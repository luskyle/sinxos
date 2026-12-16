/****************************************************************************
 * drivers/thermal/bcm2711_thermal.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_THERMAL_REG_OFFSET 0x200u
#define BCM2711_THERMAL_MIN_SIZE   (BCM2711_THERMAL_REG_OFFSET + 4u)

struct bcm2711_thermal_s
{
  uintptr_t base;
  size_t size;
  int32_t slope;
  int32_t offset;
};

/* The caller must validate the AVS syscon range, sensor coefficients and
 * exclusive ownership. Readings are not cached or sampled asynchronously.
 * All output pointers must be non-NULL. Outputs are unchanged on failure.
 */

int bcm2711_thermal_validate(const struct bcm2711_thermal_s *sensor);
int bcm2711_thermal_read(const struct bcm2711_thermal_s *sensor,
                         uint32_t *raw, uint32_t *code,
                         int *millidegrees);
int bcm2711_thermal_read_millidegrees(
  const struct bcm2711_thermal_s *sensor, int *millidegrees);

struct bcm2711_thermal_dev_s
{
  struct bcm2711_thermal_s sensor;
};

/* Register a read-only device at path. Reads return a decimal millidegree
 * Celsius sample followed by '\n'; short buffers receive a truncated line.
 */

int bcm2711_thermal_register(const char *path,
                             struct bcm2711_thermal_dev_s *dev);
