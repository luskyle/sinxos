/****************************************************************************
 * drivers/bluetooth/hci_flow_control.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_h4.h"

#define HCI_EVENT_NUMBER_OF_COMPLETED_PACKETS 0x13u
#define HCI_ACL_FLOW_HANDLE_MASK 0x0fffu
#define HCI_ACL_FLOW_MAX_HANDLES 8u
#define HCI_ACL_FLOW_MAX_ENTRIES 63u

struct hci_completed_packets_entry_s
{
  uint16_t handle;
  uint16_t count;
};

struct hci_acl_flow_slot_s
{
  uint16_t handle;
  uint16_t pending;
  bool active;
};

struct hci_acl_flow_s
{
  struct hci_acl_flow_s *identity;
  struct hci_acl_flow_slot_s slots[HCI_ACL_FLOW_MAX_HANDLES];
  uint16_t total_packets;
  uint16_t available_packets;
  bool ready;
};

/* Packet-based controller ACL credit tracking. Decode strictly validates one
 * Number Of Completed Packets event (0x13): length=1+4*num, each handle is
 * 12-bit and num<=63. Output is unchanged on failure; duplicates remain.
 */
int hci_decode_completed_packets(
  const struct hci_h4_event_packet_s *event,
  struct hci_completed_packets_entry_s *entries,
  unsigned int capacity, unsigned int *entry_count);

/* total_packets must be 1..65535. reserve deducts global credits and records
 * pending packets by handle. complete validates the entire event against a
 * snapshot before restoring credits, so unknown handles, over-completion or
 * any malformed entry changes nothing. forget requires zero pending packets.
 * Only packet-based controllers are represented; block-based flow is rejected
 * by caller policy, not converted here.
 */
int hci_acl_flow_initialize(struct hci_acl_flow_s *flow,
                            uint16_t total_packets);
int hci_acl_flow_reserve(struct hci_acl_flow_s *flow, uint16_t handle,
                         uint16_t count);
int hci_acl_flow_complete(struct hci_acl_flow_s *flow,
                          const struct hci_h4_event_packet_s *event,
                          unsigned int *entry_count);
int hci_acl_flow_pending(const struct hci_acl_flow_s *flow, uint16_t handle,
                         uint16_t *pending);
int hci_acl_flow_forget(struct hci_acl_flow_s *flow, uint16_t handle);
