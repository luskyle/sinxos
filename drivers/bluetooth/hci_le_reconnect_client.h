/****************************************************************************
 * drivers/bluetooth/hci_le_reconnect_client.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_controller.h"
#include "hci_le_bond_store.h"

enum hci_le_reconnect_state_e
{
  HCI_LE_RECONNECT_IDLE = 0,
  HCI_LE_RECONNECT_WAIT_ENCRYPTION,
  HCI_LE_RECONNECT_ENCRYPTED,
  HCI_LE_RECONNECT_FAILED,
  HCI_LE_RECONNECT_FAULT
};

enum hci_le_reconnect_action_e
{
  HCI_LE_RECONNECT_WAIT = 0,
  HCI_LE_RECONNECT_ENCRYPTED_ACTION,
  HCI_LE_RECONNECT_FAILED_ACTION
};

struct hci_le_reconnect_client_s
{
  struct hci_le_reconnect_client_s *identity;
  struct hci_transport_s *transport;
  const struct hci_le_bond_store_s *bond_store;
  uint16_t handle;
  unsigned int timeout_us;
  uint8_t peer_address_type;
  uint8_t peer_address[6];
  uint8_t min_key_size;
  uint8_t require_mitm;
  uint8_t state;
  uint8_t ltk_reply;
  bool stepping;
  hci_transport_event_fn event_callback;
  void *event_argument;
  struct hci_le_bond_record_s bond;
};

/* Bind an initialized bond store and an established healthy LE handle. No
 * controller command or secret copy occurs here. require_mitm rejects a stored
 * Just Works bond at start. */
int hci_le_reconnect_client_initialize(
  struct hci_le_reconnect_client_s *client, struct hci_transport_s *transport,
  const struct hci_le_bond_store_s *bond_store, uint16_t handle,
  uint8_t peer_address_type, const uint8_t peer_address[6],
  uint8_t min_key_size, bool require_mitm);

/* Lookup the peer and issue HCI LE Start Encryption with the stored LTK, zero
 * Random and EDIV zero. Missing or policy-inadequate bonds do no wire access. */
int hci_le_reconnect_client_start(
  struct hci_le_reconnect_client_s *client, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Receive one packet. Matching Encryption Change completes or fails the
 * attempt. A matching LE LTK Request is staged during polling and answered
 * outside polling with the stored SC LTK only when Random and EDIV are zero;
 * otherwise a negative reply is sent. Disconnection for the tracked handle
 * is forwarded to the caller and then fails locally. Other events are
 * forwarded. No ACL traffic is accepted during this exclusive encryption
 * stage. ENCRYPTED is returned once and bond remains valid until uninitialize. */
int hci_le_reconnect_client_step(
  struct hci_le_reconnect_client_s *client, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Erase the copied bond/key material and detach. Transport is not reset. */
int hci_le_reconnect_client_uninitialize(
  struct hci_le_reconnect_client_s *client);
