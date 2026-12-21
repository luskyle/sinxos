/****************************************************************************
 * drivers/bluetooth/smp_responder_client.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_acl_reassembly.h"
#include "hci_acl_tx.h"
#include "hci_controller.h"
#include "l2cap_basic.h"
#include "smp_responder.h"

enum hci_smp_responder_client_state_e
{
  HCI_SMP_RESPONDER_CLIENT_IDLE = 0,
  HCI_SMP_RESPONDER_CLIENT_SENDING,
  HCI_SMP_RESPONDER_CLIENT_WAITING,
  HCI_SMP_RESPONDER_CLIENT_WAIT_NUMERIC,
  HCI_SMP_RESPONDER_CLIENT_WAIT_ENCRYPTION,
  HCI_SMP_RESPONDER_CLIENT_DISTRIBUTING,
  HCI_SMP_RESPONDER_CLIENT_ENCRYPTED,
  HCI_SMP_RESPONDER_CLIENT_FAILED,
  HCI_SMP_RESPONDER_CLIENT_FAULT
};

enum hci_smp_responder_client_action_e
{
  HCI_SMP_RESPONDER_CLIENT_WAIT = 0,
  HCI_SMP_RESPONDER_CLIENT_SEND_PDU,
  HCI_SMP_RESPONDER_CLIENT_CONFIRM_NUMERIC,
  HCI_SMP_RESPONDER_CLIENT_ENCRYPTED_ACTION,
  HCI_SMP_RESPONDER_CLIENT_FAILED_ACTION
};

struct hci_smp_responder_client_config_s
{
  struct hci_smp_address_s local_address;
  struct hci_smp_address_s peer_address;
  uint8_t io_capability;
  uint8_t auth_req;
  uint8_t initiator_key_distribution;
  bool passkey_available;
  uint32_t passkey;
  uint8_t responder_key_distribution;
  const uint8_t *local_irk;
  const uint8_t *local_csrk;
};

struct hci_smp_responder_client_s
{
  struct hci_smp_responder_client_s *identity;
  struct hci_acl_tx_s *tx; /* Exclusive scheduler for this pairing phase. */
  struct hci_acl_reassembly_s reassembly;
  struct hci_smp_responder_s responder;
  uint16_t handle;
  uint8_t state;
  uint8_t failure_reason;
  uint8_t encryption_status;
  uint8_t encryption_enabled;
  bool input_received;
  bool terminal_after_send;
  bool wait_encryption_after_send;
  bool stepping;
  bool local_distribution_active;
  bool complete_after_local_send;
  bool receive_after_local_send;
  uint8_t local_distribution_mask;
  uint8_t local_distribution_stage;
  bool identity_irk_received;
  uint8_t received_key_mask;
  uint8_t peer_identity_address_type;
  uint8_t peer_identity_address[6];
  uint8_t peer_irk[16];
  uint8_t peer_csrk[16];
  uint8_t distribution_input[SMP_MAX_PDU];
  uint16_t distribution_length;
  unsigned int timeout_us;
  hci_transport_event_fn event_callback;
  void *event_argument;
};

/* Bind one healthy, idle ACL handle whose resident slot is unused. RNG bytes
 * come exclusively from HCI LE Rand. The caller keeps this client exclusive
 * on the handle through pairing, encryption and requested distribution. */
int hci_smp_responder_client_initialize(
  struct hci_smp_responder_client_s *client, struct hci_acl_tx_s *tx,
  uint16_t handle, const struct hci_smp_responder_client_config_s *config);

/* Generate pairing secrets through HCI LE Rand and wait for the initiator's
 * Pairing Request over CID6. No SMP PDU is queued until input arrives. */
int hci_smp_responder_client_start(
  struct hci_smp_responder_client_s *client, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Advance one bounded stage. SENDING writes at most one ACL fragment.
 * WAITING/WAIT_ENCRYPTION receive at most one HCI packet, reassemble CID6 and
 * execute one Responder action outside transport polling. Reaching engine
 * COMPLETE queues the final DHKey Check as SEND_PDU and enters WAIT_ENCRYPTION
 * after its last fragment; the initiator owns Start Encryption. A matching
 * successful Encryption Change yields ENCRYPTED_ACTION, or DISTRIBUTING when
 * initiator Identity/Signing keys were negotiated. Reentrant step is EBUSY. */
int hci_smp_responder_client_step(
  struct hci_smp_responder_client_s *client, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Supply Numeric Comparison acceptance while WAIT_NUMERIC. */
int hci_smp_responder_client_numeric_confirm(
  struct hci_smp_responder_client_s *client, bool accepted);

/* Erase SMP secrets/distribution and detach. The ACL scheduler is untouched. */
int hci_smp_responder_client_uninitialize(
  struct hci_smp_responder_client_s *client);
