/****************************************************************************
 * drivers/bluetooth/hci_acl_reassembly.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_h4.h"

#define HCI_ACL_REASSEMBLY_SLOTS 4u
#define HCI_ACL_REASSEMBLY_MAX_PDU 2048u

#define HCI_ACL_PB_FIRST 0u
#define HCI_ACL_PB_CONTINUATION 1u
#define HCI_ACL_PB_FIRST_FLUSHABLE 2u
#define HCI_ACL_PB_COMPLETE 3u

struct hci_acl_reassembly_result_s
{
  uint16_t handle;
  uint16_t connection_channel; /* Little-endian L2CAP CID. */
  const uint8_t *payload; /* Aliases a resident slot until it is reused. */
  uint16_t payload_length;
  uint16_t pdu_length; /* 4-byte L2CAP header plus payload. */
};

struct hci_acl_reassembly_slot_s
{
  uint16_t handle;
  uint16_t total;
  uint16_t received;
  bool active;
  uint8_t pdu[HCI_ACL_REASSEMBLY_MAX_PDU];
};

struct hci_acl_reassembly_s
{
  struct hci_acl_reassembly_slot_s slots[HCI_ACL_REASSEMBLY_SLOTS];
};

/* Resident object, owner-serialized. begin discards all partial PDUs. feed
 * accepts one decoded HCI ACL fragment and returns:
 *   1  complete L2CAP PDU published in result (packet pointer ignored)
 *   0  valid first/continuation fragment retained
 *  <0  protocol/length/slot error; only the affected new handle slot is reset.
 * PB0/PB2 are starts, PB1 continues, PB3 requires one exact complete PDU.
 * Start fragments shorter than two bytes are retained until the L2CAP length
 * arrives. Total PDU is limited to 2048 bytes; no L2CAP signaling is parsed.
 */
void hci_acl_reassembly_begin(struct hci_acl_reassembly_s *reassembly);
int hci_acl_reassembly_feed(struct hci_acl_reassembly_s *reassembly,
                            const struct hci_h4_acl_packet_s *packet,
                            struct hci_acl_reassembly_result_s *result);
