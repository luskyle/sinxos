/****************************************************************************
 * drivers/bluetooth/hci_le_peripheral_session.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_le_advertiser.h"
#include "hci_le_connections.h"
#include "gatt_server.h"
#include "smp_responder_client.h"

enum hci_le_peripheral_session_state_e
{
  HCI_LE_PERIPHERAL_SESSION_IDLE = 0,
  HCI_LE_PERIPHERAL_SESSION_ADVERTISING,
  HCI_LE_PERIPHERAL_SESSION_PAIRING,
  HCI_LE_PERIPHERAL_SESSION_ENCRYPTED,
  HCI_LE_PERIPHERAL_SESSION_FAILED
};

enum hci_le_peripheral_session_action_e
{
  HCI_LE_PERIPHERAL_SESSION_WAIT = 0,
  HCI_LE_PERIPHERAL_SESSION_SEND_PDU,
  HCI_LE_PERIPHERAL_SESSION_CONFIRM_NUMERIC,
  HCI_LE_PERIPHERAL_SESSION_CONNECTED_ACTION,
  HCI_LE_PERIPHERAL_SESSION_PAIRED_ACTION,
  HCI_LE_PERIPHERAL_SESSION_CONNECTION_FAILED_ACTION,
  HCI_LE_PERIPHERAL_SESSION_DISCONNECTED_ACTION,
  HCI_LE_PERIPHERAL_SESSION_GATT_ACTION,
  HCI_LE_PERIPHERAL_SESSION_FAILED_ACTION
};

struct hci_le_peripheral_session_config_s
{
  uint8_t io_capability;
  uint8_t auth_req;
  uint8_t initiator_key_distribution; /* Requested ID/Signing keys only. */
  bool passkey_available;
  uint32_t passkey;
  uint8_t responder_key_distribution; /* Offered ID/Signing keys only. */
  const uint8_t *local_irk; /* Required for Identity distribution. */
  const uint8_t *local_csrk; /* Required for Signing distribution. */
};

struct hci_le_peripheral_session_s
{
  struct hci_le_peripheral_session_s *identity;
  struct hci_transport_s *transport; /* Controller, resident and exclusive. */
  struct hci_le_advertiser_s advertiser;
  struct hci_le_connections_s connections;
  struct hci_acl_tx_s acl_tx;
  struct hci_smp_responder_client_s smp;
  struct hci_gatt_server_s gatt;
  struct hci_le_peripheral_session_config_s config;
  uint16_t handle;
  uint8_t state;
  uint8_t connection_status;
  int cleanup_error;
  bool connection_pending;
  bool disconnected;
  hci_transport_event_fn event_callback;
  void *event_argument;
  struct hci_le_connection_complete_s connection;
  struct hci_disconnection_complete_s disconnection;
};

/* Initialize the controller through HCI_LE_ADVERTISER and bind one LE
 * connection tracker. No advertising or ACL scheduler is started here. */
int hci_le_peripheral_session_initialize(
  struct hci_le_peripheral_session_s *session,
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy,
  const struct hci_le_peripheral_session_config_s *config,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Configure and enable legacy advertising with a public local address. */
int hci_le_peripheral_session_start(
  struct hci_le_peripheral_session_s *session,
  const struct hci_le_advertising_parameters_s *parameters,
  const uint8_t *advertising_data, size_t advertising_length,
  const uint8_t *scan_response_data, size_t scan_response_length,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Advance advertising, peripheral pairing or an encrypted idle connection.
 * A successful Connection Complete initializes ACL TX from the discovered
 * controller buffer and starts SMP Responder Client using HCI LE Rand. While
 * PAIRING, actions mirror the SMP client. PAIRED_ACTION means pairing and
 * Encryption Change succeeded. ENCRYPTED steps consume controller events or,
 * after gatt_initialize, optional GATT responses/notifications and CID4
 * input. */
int hci_le_peripheral_session_step(
  struct hci_le_peripheral_session_s *session, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Supply Numeric Comparison acceptance while PAIRING. */
int hci_le_peripheral_session_numeric_confirm(
  struct hci_le_peripheral_session_s *session, bool accepted);

/* Attach a caller-owned attribute table after PAIRING has produced an
 * encrypted connection. ENCRYPTED steps then delegate one bounded pump or
 * receive to GATT_SERVER and return GATT_ACTION for observable progress. */
int hci_le_peripheral_session_gatt_initialize(
  struct hci_le_peripheral_session_s *session, uint16_t local_mtu,
  const struct hci_gatt_server_attribute_s *attributes,
  unsigned int attribute_count);

/* Queue a notification/indication through the attached GATT server. */
int hci_le_peripheral_session_notify(
  struct hci_le_peripheral_session_s *session, uint16_t handle,
  const uint8_t *value, size_t value_length, bool indication);

/* Request HCI Disconnect on the encrypted connection. The terminal event is
 * consumed by a later step, which releases the empty ACL scheduler and returns
 * the session to reusable IDLE. */
int hci_le_peripheral_session_disconnect(
  struct hci_le_peripheral_session_s *session, uint8_t reason,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Disable advertising from ADVERTISING without touching the connection. */
int hci_le_peripheral_session_stop(
  struct hci_le_peripheral_session_s *session, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Pure owner teardown: only IDLE with no active connection/fault is
 * accepted. */
int hci_le_peripheral_session_uninitialize(
  struct hci_le_peripheral_session_s *session);
