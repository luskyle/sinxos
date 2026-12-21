/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/thermal/bcm2711_thermal.h"

/* Copy the already validated and registered AVS sensor description. No
 * hardware read occurs. Returns -ENODEV until board registration succeeded. */
int raspi4b_thermal_get_sensor(struct bcm2711_thermal_s *sensor);
