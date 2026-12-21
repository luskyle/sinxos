/****************************************************************************
 * drivers/bluetooth/smp_initiator.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "smp_basic.h"
#include "smp_crypto.h"
#include "smp_ecc.h"

enum hci_smp_initiator_state_e
{
  HCI_SMP_INITIATOR_IDLE = 0,
  HCI_SMP_INITIATOR_WAIT_RESPONSE,
  HCI_SMP_INITIATOR_WAIT_PUBLIC_KEY,
  HCI_SMP_INITIATOR_WAIT_CONFIRM,
  HCI_SMP_INITIATOR_WAIT_RANDOM,
  HCI_SMP_INITIATOR_WAIT_NUMERIC,
  HCI_SMP_INITIATOR_WAIT_DHKEY_CHECK,
  HCI_SMP_INITIATOR_COMPLETE,
  HCI_SMP_INITIATOR_FAILED
};

enum hci_smp_initiator_method_e
{
  HCI_SMP_INITIATOR_METHOD_NONE = 0,
  HCI_SMP_INITIATOR_METHOD_JUST_WORKS,
  HCI_SMP_INITIATOR_METHOD_NUMERIC_COMPARISON,
  HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY,
  HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY
};

enum hci_smp_initiator_action_e
{
  HCI_SMP_INITIATOR_WAIT = 0,
  HCI_SMP_INITIATOR_SEND_PDU,
  HCI_SMP_INITIATOR_CONFIRM_NUMERIC,
  HCI_SMP_INITIATOR_START_ENCRYPTION,
  HCI_SMP_INITIATOR_FAILED_ACTION
};

struct hci_smp_initiator_config_s
{
  struct hci_smp_address_s local_address;
  struct hci_smp_address_s peer_address;
  uint8_t io_capability;
  uint8_t auth_req; /* Must include SC; no OOB, Keypress or CT2 support. */
  uint8_t responder_key_distribution; /* Requested ID/Signing keys only. */
  hci_smp_p256_rng_fn rng;
  void *rng_argument;
  bool passkey_available; /* Required for PASSKEY_ENTRY, ignored for display. */
  uint32_t passkey;       /* 000000..999999 when passkey_available. */
  uint8_t initiator_key_distribution; /* Offered ID/Signing keys only. */
  const uint8_t *local_irk; /* Required when Identity distribution offered. */
  const uint8_t *local_csrk; /* Required when Signing distribution offered. */
};

struct hci_smp_initiator_s
{
  struct hci_smp_initiator_s *identity;
  struct hci_smp_initiator_config_s config;
  struct smp_pairing_s local_pairing;
  struct smp_pairing_s peer_pairing;
  uint8_t state;
  uint8_t method;
  uint8_t failure_reason;
  uint8_t numeric_requested;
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
int hci_smp_initiator_initialize(
  struct hci_smp_initiator_s *initiator,
  const struct hci_smp_initiator_config_s *config);

/* Generate the P-256 key pair and local nonce, then return one encoded Pairing
 * Request (7 bytes). Requires IDLE and capacity >= 7. RNG-only crypto runs here
 * outside any transport receive callback. */
int hci_smp_initiator_start(struct hci_smp_initiator_s *initiator,
                            uint8_t *output, size_t capacity,
                            size_t *output_length);

/* Copy and independently validate one complete SMP PDU. No crypto or output
 * occurs here, so callers may invoke this from an ACL receive callback and run
 * step outside transport polling. Only one unprocessed PDU is retained. */
int hci_smp_initiator_submit(struct hci_smp_initiator_s *initiator,
                             const uint8_t *pdu, size_t length);

/* Advance one received PDU or pending Numeric Comparison decision. Returns an
 * action enum or negative errno for invalid state/output capacity. SEND_PDU
 * writes the exact PDU to send and has already advanced to the next state.
 * FAILED_ACTION writes Pairing Failed when local protocol checks failed; a peer
 * Pairing Failed is consumed with output_length zero. After peer public-key
 * processing the initiator emits Pairing Confirm for Just Works, Numeric and
 * Passkey, then emits Pairing Random after peer Confirm. START_ENCRYPTION means
 * all DHKey checks passed, ltk/encryption_key_size are ready, and the caller
 * should issue HCI LE Start Encryption. Terminal states subsequently return
 * WAIT. output must provide SMP_MAX_PDU bytes; insufficient capacity fails
 * before consuming input or invoking crypto. */
int hci_smp_initiator_step(struct hci_smp_initiator_s *initiator,
                           uint8_t *output, size_t capacity,
                           size_t *output_length);

/* Supply the Numeric Comparison decision after CONFIRM_NUMERIC. The passkey is
 * visible in initiator->numeric_passkey. Repeated/early decisions fail. */
int hci_smp_initiator_numeric_confirm(
  struct hci_smp_initiator_s *initiator, bool accepted);

/* Erase all resident keys, nonces and state, including while active. */
int hci_smp_initiator_uninitialize(struct hci_smp_initiator_s *initiator);
