/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_firmware_test.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/bluetooth/hci_bcm_bringup.h"

struct raspi4b_bt_firmware_test_result_s
{
  int error;
  bool restored;
  bool retained;
  uint32_t parent_hz;
  enum hci_bcm_model_e model;
  unsigned int patch_commands;
  struct hci_local_version_s before;
  struct hci_local_version_s after;
  struct hci_bd_addr_s bd_addr;
};

/* Dedicated RAM diagnostic: require already initialized firmware/CPRMAN,
 * observe VPU rate as the explicit parent contract, initialize the complete
 * Bluetooth device/HCI stack, and run the externally embedded BCM4345 patch
 * bring-up. Success performs a healthy close. Failure performs recovery close
 * without replay; retained reports whether any object could not be released.
 * No normal boot code calls this function.
 */
int raspi4b_bt_firmware_test_run(
  struct raspi4b_bt_firmware_test_result_s *result);
