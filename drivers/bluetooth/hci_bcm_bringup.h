/****************************************************************************
 * drivers/bluetooth/hci_bcm_bringup.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_bcm_patch.h"
#include "hci_controller.h"

#define HCI_BCM_MANUFACTURER 15u
#define HCI_BCM_RESET_SETTLE_US 100000u

enum hci_bcm_model_e
{
  HCI_BCM_MODEL_UNKNOWN,
  HCI_BCM_MODEL_4345C0,
  HCI_BCM_MODEL_4345C5
};

struct hci_bcm_bringup_config_s
{
  const uint8_t *patch;
  size_t patch_size;
  enum hci_bcm_model_e patch_model;
  unsigned int max_commands; /* 1..4096 */
  unsigned int command_timeout_us; /* Per HCI command, 1..1000000. */
  hci_transport_event_fn event_callback;
  void *event_argument;
  void (*delay_us)(void *context, uint32_t microseconds);
  void *delay_context;
};

struct hci_bcm_bringup_result_s
{
  enum hci_bcm_model_e model;
  struct hci_local_version_s before;
  struct hci_local_version_s after;
  struct hci_bd_addr_s bd_addr;
  unsigned int patch_commands;
};

/* Raspberry Pi 4B Broadcom UART bring-up boundary: prevalidate the complete
 * patch before any command, Reset + 100 ms, read/check version manufacturer 15,
 * select only BCM4345C0 0x6119 or BCM4345C5 0x6606 and require an exact patch
 * model match, download with the fixed 50/250 ms waits, Reset + 100 ms, reread
 * version/model, then read BD_ADDR. Result publishes only after full success.
 * This does not select a file or load firmware; caller supplies the licensed
 * model-specific blob. Any error stops without retry/replay.
 */
int hci_bcm_bringup(struct hci_transport_s *transport,
                    const struct hci_bcm_bringup_config_s *config,
                    struct hci_bcm_bringup_result_s *result);
