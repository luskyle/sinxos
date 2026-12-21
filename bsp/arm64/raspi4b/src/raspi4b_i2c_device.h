/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_device.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_i2c_bus.h"

struct raspi4b_i2c_device_s
{
  struct raspi4b_i2c_bus_s bus;
  unsigned int bus_number;
  bool registered;
  bool ready;
};

/* Initialize the complete I2C resource lifecycle and, after its BSC facade is
 * ready, publish it as /dev/i2cN through CONFIG_I2C_DRIVER.  config is the
 * existing bus contract: a real platform must supply exclusive controller/
 * clock ownership, a continuous parent-clock guarantee and verified wiring.
 * This wrapper does not enable DTB nodes, supply a clock/pin provider or
 * create a boot entry.
 *
 * If character registration fails, the complete bus is closed and the
 * original error returned.  A cleanup failure retains the bus in this object
 * with ready=true so only recover_close may release it.  No client transfer,
 * reset or scan occurs during initialization.
 */
int raspi4b_i2c_device_initialize(
  struct raspi4b_i2c_device_s *device,
  const struct raspi4b_i2c_bus_config_s *config);

/* Unregister /dev/i2cN first.  An open handle or failed unregister leaves the
 * character node and bus untouched.  If -ENOENT proves an earlier unregister
 * already removed the upper node, continue with bus close.  After successful
 * unregister, a bus close failure retains the initialized bus for
 * recover_close.  Success clears the complete object.
 */
int raspi4b_i2c_device_close(struct raspi4b_i2c_device_s *device);

/* Owner-only recovery after confirming exclusive controller/pin/clock
 * ownership and fixing the cause.  First remove an existing character node;
 * busy/failed unregister remains non-destructive.  Then recover-close the
 * BSC/pin/platform lifecycle without replaying any client transaction.
 */
int raspi4b_i2c_device_recover_close(struct raspi4b_i2c_device_s *device);
