/****************************************************************************
 * drivers/bluetooth/gatt_client.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "att_basic.h"
#include "hci_acl_reassembly.h"
#include "hci_acl_tx.h"
#include "l2cap_basic.h"

enum hci_gatt_client_state_e
{
  HCI_GATT_CLIENT_IDLE = 0,
  HCI_GATT_CLIENT_SENDING,
  HCI_GATT_CLIENT_WAITING,
  HCI_GATT_CLIENT_FAULT
};

enum hci_gatt_client_result_e
{
  HCI_GATT_CLIENT_NONE = 0,
  HCI_GATT_CLIENT_MTU_COMPLETE,
  HCI_GATT_CLIENT_ERROR_RESPONSE
};

struct hci_gatt_client_s
{
  struct hci_gatt_client_s *identity;
  struct hci_acl_tx_s *tx; /* Exclusive scheduler, one dedicated handle. */
  struct hci_acl_reassembly_s reassembly;
  uint16_t handle;
  uint16_t local_mtu;
  uint16_t peer_mtu;
  uint16_t mtu; /* local_mtu until successful exchange, then minimum. */
  uint8_t expected_opcode;
  uint8_t state;
  uint8_t result;
  uint8_t error_code;
};

/* Bind one healthy ACL scheduler and dedicated LE handle. Local ATT MTU must
 * be 23..517. No wire operation occurs. */
int hci_gatt_client_initialize(struct hci_gatt_client_s *client,
                               struct hci_acl_tx_s *tx, uint16_t handle,
                               uint16_t local_mtu);

/* Encode Exchange MTU Request into an L2CAP CID4 frame and queue it as the
 * handle's resident PDU. Only IDLE is accepted; a successful call enters
 * SENDING and clears the previous result. */
int hci_gatt_client_exchange_mtu(struct hci_gatt_client_s *client);

/* Send at most one ACL fragment while SENDING. Once all bytes are written the
 * state becomes WAITING even if completion credits remain outstanding.
 * Returns 1 after one write, 0 when waiting/no credit/not sending, or error.
 */
int hci_gatt_client_pump(struct hci_gatt_client_s *client,
                         unsigned int timeout_us);

/* Poll one packet through the bound scheduler. Completion events are consumed
 * by the scheduler, ACL fragments feed reassembly, and only a complete ATT CID
 * frame is dispatched. A matching Exchange MTU Response or Error Response for
 * opcode 0x02 terminates the transaction and returns to IDLE. Unexpected frames
 * or malformed data enter FAULT; idle timeout is healthy, while any transport,
 * reassembly or callback error also enters FAULT. Other Events use the explicit
 * callback. This client assumes the dedicated handle carries only CID4.
 */
int hci_gatt_client_receive(
  struct hci_gatt_client_s *client, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received);
