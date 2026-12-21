/****************************************************************************
 * drivers/bluetooth/smp_basic.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define SMP_CID_FIXED 0x0006u
#define SMP_MAX_PDU 65u
#define SMP_PAIRING_CONFIRM_SIZE 16u
#define SMP_ENCRYPTION_KEY_SIZE 16u
#define SMP_RANDOM_SIZE 8u
#define SMP_MASTER_IDENTIFICATION_SIZE 11u
#define SMP_IDENTITY_ADDRESS_SIZE 7u
#define SMP_DHKEY_CHECK_SIZE 16u

#define SMP_OP_PAIRING_REQUEST 0x01u
#define SMP_OP_PAIRING_RESPONSE 0x02u
#define SMP_OP_PAIRING_CONFIRM 0x03u
#define SMP_OP_PAIRING_RANDOM 0x04u
#define SMP_OP_PAIRING_FAILED 0x05u
#define SMP_OP_ENCRYPTION_INFORMATION 0x06u
#define SMP_OP_MASTER_IDENTIFICATION 0x07u
#define SMP_OP_IDENTITY_INFORMATION 0x08u
#define SMP_OP_IDENTITY_ADDRESS_INFORMATION 0x09u
#define SMP_OP_SIGNING_INFORMATION 0x0au
#define SMP_OP_SECURITY_REQUEST 0x0bu
#define SMP_OP_PAIRING_PUBLIC_KEY 0x0cu
#define SMP_OP_PAIRING_DHKEY_CHECK 0x0du
#define SMP_OP_KEYPRESS_NOTIFICATION 0x0eu

#define SMP_ERROR_PASSKEY_ENTRY_FAILED 0x01u
#define SMP_ERROR_OOB_NOT_AVAILABLE 0x02u
#define SMP_ERROR_AUTHENTICATION_REQUIREMENTS 0x03u
#define SMP_ERROR_CONFIRM_VALUE_FAILED 0x04u
#define SMP_ERROR_PAIRING_NOT_SUPPORTED 0x05u
#define SMP_ERROR_ENCRYPTION_KEY_SIZE 0x06u
#define SMP_ERROR_COMMAND_NOT_SUPPORTED 0x07u
#define SMP_ERROR_UNSPECIFIED_REASON 0x08u
#define SMP_ERROR_REPEATED_ATTEMPTS 0x09u
#define SMP_ERROR_INVALID_PARAMETERS 0x0au
#define SMP_ERROR_DHKEY_CHECK_FAILED 0x0bu
#define SMP_ERROR_NUMERIC_COMPARISON_FAILED 0x0cu
#define SMP_ERROR_BREDR_PAIRING_IN_PROGRESS 0x0du
#define SMP_ERROR_CROSS_TRANSPORT_NOT_ALLOWED 0x0eu
#define SMP_ERROR_KEY_REJECTED 0x0fu

#define SMP_IO_DISPLAY_ONLY 0x00u
#define SMP_IO_DISPLAY_YES_NO 0x01u
#define SMP_IO_KEYBOARD_ONLY 0x02u
#define SMP_IO_NO_INPUT_OUTPUT 0x03u
#define SMP_IO_KEYBOARD_DISPLAY 0x04u

#define SMP_OOB_NOT_PRESENT 0x00u
#define SMP_OOB_PRESENT 0x01u

#define SMP_AUTH_BONDING_MASK 0x03u
#define SMP_AUTH_NONE 0x00u
#define SMP_AUTH_BONDING 0x01u
#define SMP_AUTH_MITM 0x04u
#define SMP_AUTH_SC 0x08u
#define SMP_AUTH_KEYPRESS 0x10u
#define SMP_AUTH_CT2 0x20u
#define SMP_AUTH_ALLOWED_MASK 0x3fu

#define SMP_DIST_ENCRYPTION_KEY 0x01u
#define SMP_DIST_IDENTITY_KEY 0x02u
#define SMP_DIST_SIGNING_KEY 0x04u
#define SMP_DIST_LINK_KEY 0x08u
#define SMP_DIST_ALLOWED_MASK 0x0fu

#define SMP_KEYPRESS_ENTRY_STARTED 0x00u
#define SMP_KEYPRESS_PASSKEY_ENTERED 0x01u
#define SMP_KEYPRESS_PASSKEY_CLEARED 0x02u
#define SMP_KEYPRESS_ENTRY_COMPLETED 0x03u
#define SMP_KEYPRESS_MAX SMP_KEYPRESS_ENTRY_COMPLETED

#define SMP_MIN_ENCRYPTION_KEY_SIZE 7u
#define SMP_MAX_ENCRYPTION_KEY_SIZE 16u

struct smp_pdu_s
{
  uint8_t code;
  const uint8_t *parameters; /* Aliases caller bytes. */
  uint16_t length;
};

struct smp_pairing_s
{
  uint8_t io_capability;
  uint8_t oob_flag;
  uint8_t auth_req;
  uint8_t max_key_size;
  uint8_t initiator_key_distribution;
  uint8_t responder_key_distribution;
};

struct smp_pairing_failed_s
{
  uint8_t reason;
};

struct smp_master_identification_s
{
  uint16_t ediv; /* Little-endian on wire; rand remains wire order. */
  const uint8_t *rand;
};

struct smp_identity_address_s
{
  uint8_t type; /* 0 public, 1 random. */
  const uint8_t *address; /* Six wire-order bytes. */
};

struct smp_security_request_s
{
  uint8_t auth_req;
};

struct smp_public_key_s
{
  const uint8_t *x; /* 32 bytes, caller-defined byte order. */
  const uint8_t *y;
};

struct smp_keypress_notification_s
{
  uint8_t notification_type;
};

/* Split one fixed-CID SMP PDU into code and parameters. Total length must be
 * 1..65. Unknown command codes remain for the dispatcher to reject. */
int smp_parse(const uint8_t *bytes, size_t length, struct smp_pdu_s *pdu);

/* Typed decoders require the exact command and length. Wrong command returns
 * -ENOMSG; malformed/truncated/trailing, invalid field or reserved-bit input
 * returns -EPROTO and leaves caller output unchanged. Pointers alias input. */
int smp_decode_pairing(const struct smp_pdu_s *pdu, uint8_t opcode,
                       struct smp_pairing_s *pairing);
int smp_decode_pairing_confirm(const struct smp_pdu_s *pdu,
                               const uint8_t **value);
int smp_decode_pairing_random(const struct smp_pdu_s *pdu,
                              const uint8_t **value);
int smp_decode_pairing_failed(const struct smp_pdu_s *pdu,
                              struct smp_pairing_failed_s *failed);
int smp_decode_encryption_information(const struct smp_pdu_s *pdu,
                                      const uint8_t **ltk);
int smp_decode_master_identification(
  const struct smp_pdu_s *pdu, struct smp_master_identification_s *master);
int smp_decode_identity_information(const struct smp_pdu_s *pdu,
                                    const uint8_t **irk);
int smp_decode_identity_address(
  const struct smp_pdu_s *pdu, struct smp_identity_address_s *identity);
int smp_decode_signing_information(const struct smp_pdu_s *pdu,
                                   const uint8_t **csrk);
int smp_decode_security_request(
  const struct smp_pdu_s *pdu, struct smp_security_request_s *request);
int smp_decode_public_key(const struct smp_pdu_s *pdu,
                          struct smp_public_key_s *key);
int smp_decode_dhkey_check(const struct smp_pdu_s *pdu,
                           const uint8_t **value);
int smp_decode_keypress_notification(
  const struct smp_pdu_s *pdu,
  struct smp_keypress_notification_s *notification);

/* Encoders validate fields, reserved bits, pointers, total PDU bounds,
 * wrap and output/length aliases before writing. Inputs may overlap output;
 * failures leave output and output_length unchanged. */
int smp_encode_pairing(uint8_t opcode, const struct smp_pairing_s *pairing,
                       uint8_t *output, size_t capacity,
                       size_t *output_length);
int smp_encode_pairing_confirm(const uint8_t value[16], uint8_t *output,
                               size_t capacity, size_t *output_length);
int smp_encode_pairing_random(const uint8_t value[16], uint8_t *output,
                              size_t capacity, size_t *output_length);
int smp_encode_pairing_failed(uint8_t reason, uint8_t *output,
                              size_t capacity, size_t *output_length);
int smp_encode_encryption_information(const uint8_t ltk[16], uint8_t *output,
                                      size_t capacity,
                                      size_t *output_length);
int smp_encode_master_identification(uint16_t ediv, const uint8_t rand[8],
                                     uint8_t *output, size_t capacity,
                                     size_t *output_length);
int smp_encode_identity_information(const uint8_t irk[16], uint8_t *output,
                                    size_t capacity, size_t *output_length);
int smp_encode_identity_address(uint8_t type, const uint8_t address[6],
                                uint8_t *output, size_t capacity,
                                size_t *output_length);
int smp_encode_signing_information(const uint8_t csrk[16], uint8_t *output,
                                   size_t capacity, size_t *output_length);
int smp_encode_security_request(
  const struct smp_security_request_s *request, uint8_t *output,
  size_t capacity, size_t *output_length);
int smp_encode_public_key(const struct smp_public_key_s *key,
                          uint8_t *output, size_t capacity,
                          size_t *output_length);
int smp_encode_dhkey_check(const uint8_t value[16], uint8_t *output,
                           size_t capacity, size_t *output_length);
int smp_encode_keypress_notification(
  const struct smp_keypress_notification_s *notification, uint8_t *output,
  size_t capacity, size_t *output_length);
