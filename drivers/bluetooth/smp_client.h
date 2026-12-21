/****************************************************************************
 * drivers/bluetooth/smp_client.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_acl_reassembly.h"
#include "hci_acl_tx.h"
#include "hci_controller.h"
#include "l2cap_basic.h"
#include "smp_initiator.h"

enum hci_smp_client_state_e
{
  HCI_SMP_CLIENT_IDLE = 0,
  HCI_SMP_CLIENT_SENDING,
  HCI_SMP_CLIENT_WAITING,
  HCI_SMP_CLIENT_WAIT_NUMERIC,
  HCI_SMP_CLIENT_WAIT_ENCRYPTION,
  HCI_SMP_CLIENT_DISTRIBUTING,
  HCI_SMP_CLIENT_ENCRYPTED,
  HCI_SMP_CLIENT_FAILED,
  HCI_SMP_CLIENT_FAULT
};

enum hci_smp_client_action_e
{
  HCI_SMP_CLIENT_WAIT = 0,
  HCI_SMP_CLIENT_SEND_PDU,
  HCI_SMP_CLIENT_CONFIRM_NUMERIC,
  HCI_SMP_CLIENT_START_ENCRYPTION,
  HCI_SMP_CLIENT_ENCRYPTED_ACTION,
  HCI_SMP_CLIENT_FAILED_ACTION
};

struct hci_smp_client_config_s
{
  struct hci_smp_address_s local_address;
  struct hci_smp_address_s peer_address;
  uint8_t io_capability;
  uint8_t auth_req;
  uint8_t responder_key_distribution;
  bool passkey_available;
  uint32_t passkey;
  uint8_t initiator_key_distribution;
  const uint8_t *local_irk;
  const uint8_t *local_csrk;
};

struct hci_smp_client_s
{
  struct hci_smp_client_s *identity;
  struct hci_acl_tx_s *tx; /* Exclusive scheduler for this pairing phase. */
  struct hci_acl_reassembly_s reassembly;
  struct hci_smp_initiator_s initiator;
  uint16_t handle;
  uint8_t state;
  uint8_t failure_reason;
  uint8_t encryption_status;
  uint8_t encryption_enabled;
  bool input_received;
  bool terminal_after_send;
  bool encryption_start_pending;
  bool stepping;
  bool local_distribution_active;
  bool complete_after_local_send;
  uint8_t local_distribution_mask;
  uint8_t local_distribution_stage;
  bool identity_irk_received;
  /* Completed SMP key-distribution bits; partially received keys are erased
   * if distribution fails. */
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
 * are obtained exclusively from HCI LE Rand. The caller must keep this client
 * exclusive on the handle until pairing/encryption completes. */
int hci_smp_client_initialize(
  struct hci_smp_client_s *client, struct hci_acl_tx_s *tx, uint16_t handle,
  const struct hci_smp_client_config_s *config);

/* Generate pairing secrets through HCI LE Rand and queue the encoded Pairing
 * Request on L2CAP CID6 through the ACL scheduler. */
int hci_smp_client_start(struct hci_smp_client_s *client,
                         unsigned int timeout_us,
                         hci_transport_event_fn event_callback,
                         void *event_argument);

/* Advance one bounded stage. SENDING writes at most one ACL fragment. Waiting
 * states receive at most one HCI packet, dispatch a complete SMP CID6 PDU,
 * execute one Initiator action outside transport polling and queue any next
 * SMP PDU. CONFIRM_NUMERIC waits for numeric_confirm; START_ENCRYPTION is
 * returned after HCI LE Start Encryption succeeds and the client waits for a
 * matching Encryption Change. Local Pairing Failed is sent as SEND_PDU and
 * the next step after its last fragment reports FAILED_ACTION. Idle timeout
 * returns WAIT without fault. Reentrant step is rejected with -EBUSY. */
int hci_smp_client_step(struct hci_smp_client_s *client,
                        unsigned int timeout_us,
                        hci_transport_event_fn event_callback,
                        void *event_argument);

/* Supply Numeric Comparison acceptance while WAIT_NUMERIC. */
int hci_smp_client_numeric_confirm(struct hci_smp_client_s *client,
                                   bool accepted);

/* Erase all initiator secrets and detach. The ACL scheduler is not reset. */
int hci_smp_client_uninitialize(struct hci_smp_client_s *client);
