/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_firmware_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/bluetooth/hci_bcm_bringup.h"

struct raspi4b_bt_firmware_resource_s
{
  const uint8_t *hcd;
  size_t hcd_size;
  unsigned int commands;
  enum hci_bcm_model_e model;
  const char *model_name;
  uint16_t subversion;
  const char *sha256;
  const uint8_t *license;
  size_t license_size;
};

/* Emitted only by prepare_bcm_hcd_resources.py for an explicit build input.
 * Default builds do not provide or reference this generated symbol.
 */
extern const struct raspi4b_bt_firmware_resource_s
  g_raspi4b_bt_firmware_resource;
