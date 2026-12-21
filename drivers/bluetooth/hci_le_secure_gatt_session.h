/****************************************************************************
 * drivers/bluetooth/hci_le_secure_gatt_session.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_le_bond_store.h"
#include "hci_le_gatt_session.h"
#include "hci_le_reconnect_client.h"
#include "smp_client.h"

enum hci_le_secure_gatt_phase_e
{
  HCI_LE_SECURE_GATT_IDLE = 0,
  HCI_LE_SECURE_GATT_CONNECTING,
  HCI_LE_SECURE_GATT_PAIRING,
  HCI_LE_SECURE_GATT_REENCRYPTING,
  HCI_LE_SECURE_GATT_GATT,
  HCI_LE_SECURE_GATT_FAILED
};

enum hci_le_secure_gatt_action_e
{
  HCI_LE_SECURE_GATT_WAIT = 0,
  HCI_LE_SECURE_GATT_PROGRESS,
  HCI_LE_SECURE_GATT_CONFIRM_NUMERIC,
  HCI_LE_SECURE_GATT_PAIRED,
  HCI_LE_SECURE_GATT_FAILED_ACTION,
  HCI_LE_SECURE_GATT_REENCRYPTED
};

struct hci_le_secure_gatt_config_s
{
  struct hci_smp_address_s local_address;
  uint8_t io_capability;
  uint8_t auth_req;
  uint8_t responder_key_distribution;
  struct hci_le_bond_store_s *bond_store; /* Optional, caller-owned. */
  bool passkey_available;
  uint32_t passkey; /* 000000..999999 when passkey_available. */
  uint8_t initiator_key_distribution; /* Offered ID/Signing keys only. */
  const uint8_t *local_irk; /* Required for Identity distribution. */
  const uint8_t *local_csrk; /* Required for Signing distribution. */
};

struct hci_le_secure_gatt_session_s
{
  struct hci_le_secure_gatt_session_s *identity;
  struct hci_le_gatt_session_s session;
  struct hci_smp_client_s smp;
  struct hci_le_reconnect_client_s reconnect;
  struct hci_le_secure_gatt_config_s config;
  uint8_t phase;
  /* Valid only while keys_captured is true. The outputs remain in RAM after
   * disconnect and are cleared when a new session starts or on teardown. */
  uint8_t pairing_method;
  uint8_t encryption_key_size;
  uint8_t received_key_mask;
  uint8_t peer_identity_address_type;
  uint8_t peer_identity_address[6];
  uint8_t ltk[16];
  uint8_t peer_irk[16];
  uint8_t peer_csrk[16];
  bool keys_captured;
};

/* Initialize controller and the scan/connect/GATT session, retaining SMP local
 * address and IO/auth policy. No scan or pairing starts here. */
int hci_le_secure_gatt_session_initialize(
  struct hci_le_secure_gatt_session_s *secure,
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_le_gatt_session_report_fn report_callback, void *report_argument,
  hci_gatt_worker_notification_fn notification_callback,
  void *notification_argument,
  const struct hci_le_secure_gatt_config_s *smp_config);

/* Start target scan. Only IDLE is accepted. */
int hci_le_secure_gatt_session_start(
  struct hci_le_secure_gatt_session_s *secure,
  const struct hci_le_gatt_session_request_s *request,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Advance scan/connect until connected. With a configured bond store, a
 * matching adequate bond is re-encrypted with its stored LTK and reports
 * REENCRYPTED; a missing or policy-inadequate bond falls back to SMP pairing.
 * Successful pairing is saved to the store. Success releases SMP/reconnect and
 * switches to GATT; only then may the caller use secure->session enqueue APIs.
 * Failure never opens the GATT phase. CONFIRM_NUMERIC requires numeric_confirm
 * before later pairing steps; PAIRED and REENCRYPTED are reported once. During
 * GATT phase this delegates one bounded GATT worker step and a disconnect
 * cleanup returns the phase to IDLE for reuse. */
int hci_le_secure_gatt_session_step(
  struct hci_le_secure_gatt_session_s *secure, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_gatt_worker_completion_fn completion_callback,
  void *completion_argument);

int hci_le_secure_gatt_session_numeric_confirm(
  struct hci_le_secure_gatt_session_s *secure, bool accepted);

/* Pure teardown only from healthy IDLE after connection rotation completed. */
int hci_le_secure_gatt_session_uninitialize(
  struct hci_le_secure_gatt_session_s *secure);
