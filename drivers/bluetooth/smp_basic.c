/****************************************************************************
 * drivers/bluetooth/smp_basic.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "smp_basic.h"

static uint16_t little16(const uint8_t *value)
{
  return (uint16_t)value[0] | (uint16_t)((uint16_t)value[1] << 8);
}

static bool wraps(const void *pointer, size_t size)
{
  return (uintptr_t)pointer > UINTPTR_MAX - size;
}

static bool overlaps(const void *first, size_t first_size,
                     const void *second, size_t second_size)
{
  return (uintptr_t)first < (uintptr_t)second + second_size &&
         (uintptr_t)second < (uintptr_t)first + first_size;
}

static bool output_ready(uint8_t *output, size_t capacity,
                         size_t *output_length)
{
  return output != NULL && output_length != NULL &&
         !wraps(output, capacity) &&
         !overlaps(output_length, sizeof(*output_length), output, capacity);
}

static int emit(const uint8_t *bytes, size_t length, uint8_t *output,
                size_t capacity, size_t *output_length)
{
  if (!output_ready(output, capacity, output_length))
    {
      return -EINVAL;
    }
  if (capacity < length)
    {
      return -ENOSPC;
    }
  memcpy(output, bytes, length);
  *output_length = length;
  return 0;
}

static bool auth_valid(uint8_t auth_req)
{
  return (auth_req & (uint8_t)~SMP_AUTH_ALLOWED_MASK) == 0 &&
         (auth_req & SMP_AUTH_BONDING_MASK) <= SMP_AUTH_BONDING;
}

static bool pairing_valid(const struct smp_pairing_s *pairing)
{
  return pairing->io_capability <= SMP_IO_KEYBOARD_DISPLAY &&
         pairing->oob_flag <= SMP_OOB_PRESENT &&
         auth_valid(pairing->auth_req) &&
         pairing->max_key_size >= SMP_MIN_ENCRYPTION_KEY_SIZE &&
         pairing->max_key_size <= SMP_MAX_ENCRYPTION_KEY_SIZE &&
         (pairing->initiator_key_distribution &
            (uint8_t)~SMP_DIST_ALLOWED_MASK) == 0 &&
         (pairing->responder_key_distribution &
            (uint8_t)~SMP_DIST_ALLOWED_MASK) == 0;
}

int smp_parse(const uint8_t *bytes, size_t length, struct smp_pdu_s *pdu)
{
  if (bytes == NULL || pdu == NULL || wraps(bytes, length) ||
      overlaps(pdu, sizeof(*pdu), bytes, length))
    {
      return -EINVAL;
    }
  if (length == 0 || length > SMP_MAX_PDU)
    {
      return -EPROTO;
    }
  pdu->code = bytes[0];
  pdu->parameters = bytes + 1;
  pdu->length = (uint16_t)(length - 1u);
  return 0;
}

static bool pdu_ready(const struct smp_pdu_s *pdu)
{
  return pdu != NULL && pdu->parameters != NULL &&
         !wraps(pdu->parameters, pdu->length);
}

int smp_decode_pairing(const struct smp_pdu_s *pdu, uint8_t opcode,
                       struct smp_pairing_s *pairing)
{
  if (pdu == NULL || pairing == NULL ||
      (opcode != SMP_OP_PAIRING_REQUEST &&
       opcode != SMP_OP_PAIRING_RESPONSE))
    {
      return -EINVAL;
    }
  if (pdu->code != opcode)
    {
      return -ENOMSG;
    }
  if (!pdu_ready(pdu) || pdu->length != 6)
    {
      return -EPROTO;
    }
  struct smp_pairing_s parsed =
    {pdu->parameters[0], pdu->parameters[1], pdu->parameters[2],
     pdu->parameters[3], pdu->parameters[4], pdu->parameters[5]};
  if (!pairing_valid(&parsed))
    {
      return -EPROTO;
    }
  *pairing = parsed;
  return 0;
}

static int decode_blob(const struct smp_pdu_s *pdu, uint8_t opcode,
                       size_t length, const uint8_t **value)
{
  if (pdu == NULL || value == NULL)
    {
      return -EINVAL;
    }
  if (pdu->code != opcode)
    {
      return -ENOMSG;
    }
  if (!pdu_ready(pdu) || pdu->length != length)
    {
      return -EPROTO;
    }
  *value = pdu->parameters;
  return 0;
}

int smp_decode_pairing_confirm(const struct smp_pdu_s *pdu,
                               const uint8_t **value)
{
  return decode_blob(pdu, SMP_OP_PAIRING_CONFIRM,
                     SMP_PAIRING_CONFIRM_SIZE, value);
}

int smp_decode_pairing_random(const struct smp_pdu_s *pdu,
                              const uint8_t **value)
{
  return decode_blob(pdu, SMP_OP_PAIRING_RANDOM,
                     SMP_PAIRING_CONFIRM_SIZE, value);
}

int smp_decode_pairing_failed(const struct smp_pdu_s *pdu,
                              struct smp_pairing_failed_s *failed)
{
  if (pdu == NULL || failed == NULL)
    {
      return -EINVAL;
    }
  if (pdu->code != SMP_OP_PAIRING_FAILED)
    {
      return -ENOMSG;
    }
  if (!pdu_ready(pdu) || pdu->length != 1 ||
      pdu->parameters[0] < SMP_ERROR_PASSKEY_ENTRY_FAILED ||
      pdu->parameters[0] > SMP_ERROR_KEY_REJECTED)
    {
      return -EPROTO;
    }
  failed->reason = pdu->parameters[0];
  return 0;
}

int smp_decode_encryption_information(const struct smp_pdu_s *pdu,
                                      const uint8_t **ltk)
{
  return decode_blob(pdu, SMP_OP_ENCRYPTION_INFORMATION,
                     SMP_ENCRYPTION_KEY_SIZE, ltk);
}

int smp_decode_master_identification(
  const struct smp_pdu_s *pdu, struct smp_master_identification_s *master)
{
  if (pdu == NULL || master == NULL)
    {
      return -EINVAL;
    }
  if (pdu->code != SMP_OP_MASTER_IDENTIFICATION)
    {
      return -ENOMSG;
    }
  if (!pdu_ready(pdu) || pdu->length != 10)
    {
      return -EPROTO;
    }
  master->ediv = little16(pdu->parameters);
  master->rand = pdu->parameters + 2;
  return 0;
}

int smp_decode_identity_information(const struct smp_pdu_s *pdu,
                                    const uint8_t **irk)
{
  return decode_blob(pdu, SMP_OP_IDENTITY_INFORMATION,
                     SMP_ENCRYPTION_KEY_SIZE, irk);
}

int smp_decode_identity_address(
  const struct smp_pdu_s *pdu, struct smp_identity_address_s *identity)
{
  if (pdu == NULL || identity == NULL)
    {
      return -EINVAL;
    }
  if (pdu->code != SMP_OP_IDENTITY_ADDRESS_INFORMATION)
    {
      return -ENOMSG;
    }
  if (!pdu_ready(pdu) || pdu->length != 7 || pdu->parameters[0] > 1)
    {
      return -EPROTO;
    }
  identity->type = pdu->parameters[0];
  identity->address = pdu->parameters + 1;
  return 0;
}

int smp_decode_signing_information(const struct smp_pdu_s *pdu,
                                   const uint8_t **csrk)
{
  return decode_blob(pdu, SMP_OP_SIGNING_INFORMATION,
                     SMP_ENCRYPTION_KEY_SIZE, csrk);
}

int smp_decode_security_request(
  const struct smp_pdu_s *pdu, struct smp_security_request_s *request)
{
  if (pdu == NULL || request == NULL)
    {
      return -EINVAL;
    }
  if (pdu->code != SMP_OP_SECURITY_REQUEST)
    {
      return -ENOMSG;
    }
  if (!pdu_ready(pdu) || pdu->length != 1 ||
      !auth_valid(pdu->parameters[0]))
    {
      return -EPROTO;
    }
  request->auth_req = pdu->parameters[0];
  return 0;
}

int smp_decode_public_key(const struct smp_pdu_s *pdu,
                          struct smp_public_key_s *key)
{
  if (pdu == NULL || key == NULL)
    {
      return -EINVAL;
    }
  if (pdu->code != SMP_OP_PAIRING_PUBLIC_KEY)
    {
      return -ENOMSG;
    }
  if (!pdu_ready(pdu) || pdu->length != 64)
    {
      return -EPROTO;
    }
  key->x = pdu->parameters;
  key->y = pdu->parameters + 32;
  return 0;
}

int smp_decode_dhkey_check(const struct smp_pdu_s *pdu,
                           const uint8_t **value)
{
  return decode_blob(pdu, SMP_OP_PAIRING_DHKEY_CHECK,
                     SMP_DHKEY_CHECK_SIZE, value);
}

int smp_decode_keypress_notification(
  const struct smp_pdu_s *pdu,
  struct smp_keypress_notification_s *notification)
{
  if (pdu == NULL || notification == NULL)
    {
      return -EINVAL;
    }
  if (pdu->code != SMP_OP_KEYPRESS_NOTIFICATION)
    {
      return -ENOMSG;
    }
  if (!pdu_ready(pdu) || pdu->length != 1 ||
      pdu->parameters[0] > SMP_KEYPRESS_MAX)
    {
      return -EPROTO;
    }
  notification->notification_type = pdu->parameters[0];
  return 0;
}

int smp_encode_pairing(uint8_t opcode, const struct smp_pairing_s *pairing,
                       uint8_t *output, size_t capacity,
                       size_t *output_length)
{
  if ((opcode != SMP_OP_PAIRING_REQUEST &&
       opcode != SMP_OP_PAIRING_RESPONSE) || pairing == NULL ||
      wraps(pairing, sizeof(*pairing)) || !pairing_valid(pairing))
    {
      return -EINVAL;
    }
  uint8_t bytes[7] =
    {opcode, pairing->io_capability, pairing->oob_flag, pairing->auth_req,
     pairing->max_key_size, pairing->initiator_key_distribution,
     pairing->responder_key_distribution};
  return emit(bytes, sizeof(bytes), output, capacity, output_length);
}

static int encode_blob(uint8_t opcode, const uint8_t *value, size_t length,
                       uint8_t *output, size_t capacity,
                       size_t *output_length)
{
  if (value == NULL || wraps(value, length))
    {
      return -EINVAL;
    }
  uint8_t bytes[SMP_MAX_PDU];
  bytes[0] = opcode;
  memcpy(bytes + 1, value, length);
  int ret = emit(bytes, length + 1u, output, capacity, output_length);
  memset(bytes, 0, sizeof(bytes));
  return ret;
}

int smp_encode_pairing_confirm(const uint8_t value[16], uint8_t *output,
                               size_t capacity, size_t *output_length)
{
  return encode_blob(SMP_OP_PAIRING_CONFIRM, value,
                     SMP_PAIRING_CONFIRM_SIZE, output, capacity,
                     output_length);
}

int smp_encode_pairing_random(const uint8_t value[16], uint8_t *output,
                              size_t capacity, size_t *output_length)
{
  return encode_blob(SMP_OP_PAIRING_RANDOM, value,
                     SMP_PAIRING_CONFIRM_SIZE, output, capacity,
                     output_length);
}

int smp_encode_pairing_failed(uint8_t reason, uint8_t *output,
                              size_t capacity, size_t *output_length)
{
  if (reason < SMP_ERROR_PASSKEY_ENTRY_FAILED ||
      reason > SMP_ERROR_KEY_REJECTED)
    {
      return -EINVAL;
    }
  uint8_t bytes[2] = {SMP_OP_PAIRING_FAILED, reason};
  return emit(bytes, sizeof(bytes), output, capacity, output_length);
}

int smp_encode_encryption_information(const uint8_t ltk[16], uint8_t *output,
                                      size_t capacity,
                                      size_t *output_length)
{
  return encode_blob(SMP_OP_ENCRYPTION_INFORMATION, ltk,
                     SMP_ENCRYPTION_KEY_SIZE, output, capacity,
                     output_length);
}

int smp_encode_master_identification(uint16_t ediv, const uint8_t rand[8],
                                     uint8_t *output, size_t capacity,
                                     size_t *output_length)
{
  if (rand == NULL || wraps(rand, SMP_RANDOM_SIZE))
    {
      return -EINVAL;
    }
  uint8_t bytes[11] =
    {SMP_OP_MASTER_IDENTIFICATION, (uint8_t)ediv, (uint8_t)(ediv >> 8)};
  memcpy(bytes + 3, rand, SMP_RANDOM_SIZE);
  return emit(bytes, sizeof(bytes), output, capacity, output_length);
}

int smp_encode_identity_information(const uint8_t irk[16], uint8_t *output,
                                    size_t capacity, size_t *output_length)
{
  return encode_blob(SMP_OP_IDENTITY_INFORMATION, irk,
                     SMP_ENCRYPTION_KEY_SIZE, output, capacity,
                     output_length);
}

int smp_encode_identity_address(uint8_t type, const uint8_t address[6],
                                uint8_t *output, size_t capacity,
                                size_t *output_length)
{
  if (type > 1 || address == NULL || wraps(address, 6))
    {
      return -EINVAL;
    }
  uint8_t bytes[8] = {SMP_OP_IDENTITY_ADDRESS_INFORMATION, type};
  memcpy(bytes + 2, address, 6);
  return emit(bytes, sizeof(bytes), output, capacity, output_length);
}

int smp_encode_signing_information(const uint8_t csrk[16], uint8_t *output,
                                   size_t capacity, size_t *output_length)
{
  return encode_blob(SMP_OP_SIGNING_INFORMATION, csrk,
                     SMP_ENCRYPTION_KEY_SIZE, output, capacity,
                     output_length);
}

int smp_encode_security_request(
  const struct smp_security_request_s *request, uint8_t *output,
  size_t capacity, size_t *output_length)
{
  if (request == NULL || wraps(request, sizeof(*request)) ||
      !auth_valid(request->auth_req))
    {
      return -EINVAL;
    }
  uint8_t bytes[2] = {SMP_OP_SECURITY_REQUEST, request->auth_req};
  return emit(bytes, sizeof(bytes), output, capacity, output_length);
}

int smp_encode_public_key(const struct smp_public_key_s *key,
                          uint8_t *output, size_t capacity,
                          size_t *output_length)
{
  if (key == NULL || wraps(key, sizeof(*key)) || key->x == NULL ||
      key->y == NULL || wraps(key->x, 32) || wraps(key->y, 32))
    {
      return -EINVAL;
    }
  uint8_t bytes[SMP_MAX_PDU];
  bytes[0] = SMP_OP_PAIRING_PUBLIC_KEY;
  memcpy(bytes + 1, key->x, 32);
  memcpy(bytes + 33, key->y, 32);
  int ret = emit(bytes, sizeof(bytes), output, capacity, output_length);
  memset(bytes, 0, sizeof(bytes));
  return ret;
}

int smp_encode_dhkey_check(const uint8_t value[16], uint8_t *output,
                           size_t capacity, size_t *output_length)
{
  return encode_blob(SMP_OP_PAIRING_DHKEY_CHECK, value,
                     SMP_DHKEY_CHECK_SIZE, output, capacity, output_length);
}

int smp_encode_keypress_notification(
  const struct smp_keypress_notification_s *notification, uint8_t *output,
  size_t capacity, size_t *output_length)
{
  if (notification == NULL || wraps(notification, sizeof(*notification)) ||
      notification->notification_type > SMP_KEYPRESS_MAX)
    {
      return -EINVAL;
    }
  uint8_t bytes[2] =
    {SMP_OP_KEYPRESS_NOTIFICATION, notification->notification_type};
  return emit(bytes, sizeof(bytes), output, capacity, output_length);
}
