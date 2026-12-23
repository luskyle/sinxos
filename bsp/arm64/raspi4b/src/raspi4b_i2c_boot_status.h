/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_boot_status.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

struct raspi4b_i2c_boot_status_s
{
  unsigned int buses;
  int last_error;
  bool ready;
  bool fault;
};

int raspi4b_i2c_boot_status(
  struct raspi4b_i2c_boot_status_s *status);
