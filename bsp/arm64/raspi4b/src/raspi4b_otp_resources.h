/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_otp_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

enum raspi4b_otp_region_e
{
  RASPI4B_OTP_OTP = 0,
  RASPI4B_OTP_CUSTOMER,
  RASPI4B_OTP_PRIVATE,
  RASPI4B_OTP_COUNT
};

struct raspi4b_otp_region_s
{
  uint32_t block;
  uint32_t words;
};

struct raspi4b_otp_resources_s
{
  int nvmem_node;
  int firmware_node;
  struct raspi4b_otp_region_s region[RASPI4B_OTP_COUNT];
};

/* Validate the active Pi 4B /soc/nvmem tree and its three fixed rpi-otp
 * children.  Each child must target the active firmware node, have a unique
 * block and fit one 192-word read descriptor.  Presence of rw is accepted as
 * declared metadata but never grants writes; outputs publish only on success.
 * This performs no mailbox or OTP access and grants no device ownership.
 */
int raspi4b_otp_resources(const void *fdt, unsigned int fdt_size,
                           struct raspi4b_otp_resources_s *resources);
