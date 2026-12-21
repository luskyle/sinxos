/****************************************************************************
 * drivers/bluetooth/hci_bcm_patch.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_transport.h"

#define HCI_BCM_OP_DOWNLOAD_MINIDRIVER 0xfc2eu
#define HCI_BCM_PATCH_MAX_COMMANDS 4096u
#define HCI_BCM_PATCH_START_DELAY_US 50000u
#define HCI_BCM_PATCH_LAUNCH_DELAY_US 250000u

struct hci_bcm_patch_config_s
{
  const uint8_t *blob; /* External licensed Broadcom minidriver, no H4 tags. */
  size_t size;
  unsigned int max_commands; /* 1..4096 */
  unsigned int command_timeout_us; /* Per Wire Command, 1..1000000. */
  hci_transport_event_fn event_callback;
  void *event_argument;
  void (*delay_us)(void *context, uint32_t microseconds);
  void *delay_context;
};

/* Broadcom minidriver records are opcode_le16 + plen_u8 + parameters. Validate
 * every record before hardware writes. Empty, wrapped, truncated or too many
 * records are rejected; output is unchanged on failure.
 */
int hci_bcm_patch_validate(const uint8_t *blob, size_t size,
                           unsigned int max_commands,
                           unsigned int *command_count);

/* Validate then issue Download Minidriver (Command Complete/status zero),
 * wait 50 ms, issue each patch command with its own absolute response timeout,
 * and wait 250 ms after the final Launch RAM command. Every response must be
 * matching Command Complete with status zero. No automatic retry/replay;
 * transport faults remain latched. The caller supplies the licensed blob and
 * decides after Reset/version discovery whether the patch is required.
 */
int hci_bcm_patch_download(struct hci_transport_s *transport,
                           const struct hci_bcm_patch_config_s *config);
