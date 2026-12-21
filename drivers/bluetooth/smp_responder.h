/****************************************************************************
 * drivers/bluetooth/smp_responder.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "smp_basic.h"
#include "smp_crypto.h"
#include "smp_ecc.h"

enum hci_smp_responder_state_e
{
  HCI_SMP_RESPONDER_IDLE = 0,
  HCI_SMP_RESPONDER_WAIT_REQUEST,
  HCI_SMP_RESPONDER_WAIT_PUBLIC_KEY,
  HCI_SMP_RESPONDER_WAIT_CONFIRM,
  HCI_SMP_RESPONDER_WAIT_RANDOM,
  HCI_SMP_RESPONDER_WAIT_NUMERIC,
  HCI_SMP_RESPONDER_WAIT_DHKEY_CHECK,
  HCI_SMP_RESPONDER_COMPLETE,
  HCI_SMP_RESPONDER_FAILED
};

enum hci_smp_responder_action_e
{
  HCI_SMP_RESPONDER_WAIT = 0,
  HCI_SMP_RESPONDER_SEND_PDU,
  HCI_SMP_RESPONDER_CONFIRM_NUMERIC,
  HCI_SMP_RESPONDER_FAILED_ACTION
};

enum hci_smp_responder_method_e
{
  HCI_SMP_RESPONDER_METHOD_NONE = 0,
  HCI_SMP_RESPONDER_METHOD_JUST_WORKS,
  HCI_SMP_RESPONDER_METHOD_NUMERIC_COMPARISON,
  HCI_SMP_RESPONDER_METHOD_PASSKEY_DISPLAY,
  HCI_SMP_RESPONDER_METHOD_PASSKEY_ENTRY
};

struct hci_smp_responder_config_s
{
  struct hci_smp_address_s local_address;
  struct hci_smp_address_s peer_address;
  uint8_t io_capability;
  uint8_t auth_req; /* Must include SC; no OOB, Keypress or CT2 support. */
  uint8_t initiator_key_distribution; /* Requested ID/Signing keys only. */
  hci_smp_p256_rng_fn rng;
  void *rng_argument;
  bool passkey_available; /* Required for PASSKEY_ENTRY, ignored for display. */
  uint32_t passkey;       /* 000000..999999 when passkey_available. */
  uint8_t responder_key_distribution; /* Offered ID/Signing keys only. */
  const uint8_t *local_irk; /* Required when Identity distribution offered. */
  const uint8_t *local_csrk; /* Required when Signing distribution offered. */
};

struct hci_smp_responder_s
{
  struct hci_smp_responder_s *identity;
  struct hci_smp_responder_config_s config;
  struct smp_pairing_s local_pairing;
  struct smp_pairing_s peer_pairing;
  uint8_t state;
  uint8_t method;
  uint8_t failure_reason;
  uint8_t numeric_requested;
  uint8_t numeric_prompted;
  uint8_t numeric_decided;
  uint8_t numeric_accepted;
  uint8_t encryption_key_size;
  uint8_t passkey_round;
  bool input_pending;
  uint8_t input[SMP_MAX_PDU];
  uint16_t input_length;
  uint8_t local_private[32]; /* Standard big-endian P-256 scalar. */
  uint8_t local_public[64];  /* SMP little-endian X || Y. */
  uint8_t peer_public[64];   /* SMP little-endian X || Y. */
  uint8_t local_random[16];  /* Raw SMP Pairing Random. */
  uint8_t peer_random[16];
  uint8_t peer_confirm[16];
  uint8_t dhkey[32];          /* SMP little-endian DHKey. */
  uint8_t mac_key[16];
  uint8_t ltk[16];            /* Derived LE Secure Connections LTK. */
  uint32_t numeric_passkey;
  uint32_t passkey; /* Generated for display or copied from config for entry. */
};

/* Bind addresses, local IO/auth policy and an explicit RNG callback. No wire
 * or crypto operation occurs here. */
int hci_smp_responder_initialize(
  struct hci_smp_responder_s *responder,
  const struct hci_smp_responder_config_s *config);

/* Generate the P-256 key pair and local nonce, then wait for a Pairing
 * Request. Requires IDLE; no output is produced until the request is
 * submitted. RNG failure leaves IDLE and erases all temporary bytes. */
int hci_smp_responder_start(struct hci_smp_responder_s *responder);

/* Copy and independently validate one complete SMP PDU. No crypto or output
 * occurs here, so callers may invoke this from an ACL receive callback. */
int hci_smp_responder_submit(struct hci_smp_responder_s *responder,
                             const uint8_t *pdu, size_t length);

/* Advance one received PDU or pending Numeric Comparison decision. Receiving
 * Pairing Request emits Pairing Response. After initiator public key it emits
 * the responder public key; after initiator Confirm it emits responder
 * Confirm; after initiator Random it verifies and emits responder Random.
 * Numeric Comparison prompts after the responder Random is emitted. Receiving
 * the initiator DHKey Check emits the responder DHKey Check and transitions
 * to COMPLETE with ltk/encryption_key_size ready; the caller sends that PDU
 * and then waits for the initiator to start link encryption. Pairing keys
 * requested from the initiator are negotiated in Pairing Response; this
 * module does not yet distribute local responder keys. */
int hci_smp_responder_step(struct hci_smp_responder_s *responder,
                           uint8_t *output, size_t capacity,
                           size_t *output_length);

/* Supply the Numeric Comparison decision after CONFIRM_NUMERIC. */
int hci_smp_responder_numeric_confirm(
  struct hci_smp_responder_s *responder, bool accepted);

/* Erase all resident keys, nonces and state, including while active. */
int hci_smp_responder_uninitialize(struct hci_smp_responder_s *responder);
