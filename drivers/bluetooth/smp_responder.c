/****************************************************************************
 * drivers/bluetooth/smp_responder.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "smp_responder.h"

#define SMP_RESPONDER_PASSKEY_MAX 999999u
#define SMP_RESPONDER_PASSKEY_LIMIT 4294000000u

static bool valid(const struct hci_smp_responder_s *responder)
{
  return responder != NULL && responder->identity == responder;
}

static void secure_zero(void *buffer, size_t length)
{
  volatile uint8_t *bytes = buffer;
  while (length-- != 0)
    {
      *bytes++ = 0;
    }
}

static void reverse_bytes(uint8_t *output, const uint8_t *input,
                          size_t length)
{
  for (size_t i = 0; i < length; i++)
    {
      output[i] = input[length - 1u - i];
    }
}

static void public_swap_order(uint8_t output[64], const uint8_t input[64])
{
  reverse_bytes(output, input, 32);
  reverse_bytes(output + 32, input + 32, 32);
}

static bool equal_constant_time(const uint8_t *first, const uint8_t *second,
                                size_t length)
{
  uint8_t difference = 0;
  for (size_t i = 0; i < length; i++)
    {
      difference |= first[i] ^ second[i];
    }
  return difference == 0;
}

static bool io_supports_numeric(uint8_t io)
{
  return io == SMP_IO_DISPLAY_YES_NO || io == SMP_IO_KEYBOARD_DISPLAY;
}

static bool passkey_method(uint8_t method)
{
  return method == HCI_SMP_RESPONDER_METHOD_PASSKEY_DISPLAY ||
         method == HCI_SMP_RESPONDER_METHOD_PASSKEY_ENTRY;
}

static uint8_t passkey_io_method(uint8_t local, uint8_t peer)
{
  if (peer == SMP_IO_KEYBOARD_ONLY &&
      (local == SMP_IO_DISPLAY_ONLY || local == SMP_IO_DISPLAY_YES_NO ||
       local == SMP_IO_KEYBOARD_DISPLAY))
    {
      return HCI_SMP_RESPONDER_METHOD_PASSKEY_DISPLAY;
    }
  if (local == SMP_IO_KEYBOARD_ONLY &&
      (peer == SMP_IO_DISPLAY_ONLY || peer == SMP_IO_DISPLAY_YES_NO ||
       peer == SMP_IO_KEYBOARD_DISPLAY))
    {
      return HCI_SMP_RESPONDER_METHOD_PASSKEY_ENTRY;
    }
  if (local == SMP_IO_KEYBOARD_DISPLAY && peer == SMP_IO_DISPLAY_ONLY)
    {
      return HCI_SMP_RESPONDER_METHOD_PASSKEY_ENTRY;
    }
  if (local == SMP_IO_DISPLAY_ONLY && peer == SMP_IO_KEYBOARD_DISPLAY)
    {
      return HCI_SMP_RESPONDER_METHOD_PASSKEY_DISPLAY;
    }
  return HCI_SMP_RESPONDER_METHOD_NONE;
}

static void dhkey_r(const struct hci_smp_responder_s *responder, uint8_t r[16])
{
  memset(r, 0, 16);
  if (passkey_method(responder->method))
    {
      r[0] = (uint8_t)responder->passkey;
      r[1] = (uint8_t)(responder->passkey >> 8);
      r[2] = (uint8_t)(responder->passkey >> 16);
      r[3] = (uint8_t)(responder->passkey >> 24);
    }
}

static bool config_valid(const struct hci_smp_responder_config_s *config)
{
  if (config == NULL || config->rng == NULL ||
      config->io_capability > SMP_IO_KEYBOARD_DISPLAY ||
      config->local_address.type > 3 || config->peer_address.type > 3 ||
      (config->initiator_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      (config->responder_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      ((config->responder_key_distribution & SMP_DIST_IDENTITY_KEY) != 0 &&
       (config->local_irk == NULL || config->local_address.type > 1)) ||
      ((config->responder_key_distribution & SMP_DIST_SIGNING_KEY) != 0 &&
       config->local_csrk == NULL) ||
      (config->passkey_available &&
       config->passkey > SMP_RESPONDER_PASSKEY_MAX) ||
      (config->auth_req & SMP_AUTH_SC) == 0 ||
      (config->auth_req & (uint8_t)~SMP_AUTH_ALLOWED_MASK) != 0 ||
      (config->auth_req & SMP_AUTH_BONDING_MASK) > SMP_AUTH_BONDING ||
      (config->auth_req & (SMP_AUTH_KEYPRESS | SMP_AUTH_CT2)) != 0)
    {
      return false;
    }
  return (config->auth_req & SMP_AUTH_MITM) == 0 ||
         config->io_capability != SMP_IO_NO_INPUT_OUTPUT;
}

static void erase_transient_secrets(struct hci_smp_responder_s *responder,
                                    bool erase_ltk)
{
  secure_zero(responder->local_private,
              sizeof(responder->local_private));
  secure_zero(responder->local_random,
              sizeof(responder->local_random));
  secure_zero(responder->peer_random, sizeof(responder->peer_random));
  secure_zero(responder->peer_confirm, sizeof(responder->peer_confirm));
  secure_zero(responder->dhkey, sizeof(responder->dhkey));
  secure_zero(responder->mac_key, sizeof(responder->mac_key));
  responder->passkey = 0;
  responder->passkey_round = 0;
  if (erase_ltk)
    {
      secure_zero(responder->ltk, sizeof(responder->ltk));
    }
}

int hci_smp_responder_initialize(
  struct hci_smp_responder_s *responder,
  const struct hci_smp_responder_config_s *config)
{
  if (responder == NULL || !config_valid(config) ||
      responder->identity != NULL)
    {
      return -EINVAL;
    }
  memset(responder, 0, sizeof(*responder));
  responder->config = *config;
  responder->identity = responder;
  return 0;
}

int hci_smp_responder_start(struct hci_smp_responder_s *responder)
{
  if (!valid(responder))
    {
      return -ENODEV;
    }
  if (responder->state != HCI_SMP_RESPONDER_IDLE)
    {
      return -EBUSY;
    }
  uint8_t public_be[64];
  uint8_t private_be[32];
  uint8_t public_le[64];
  uint8_t local_random[16];
  int ret = hci_smp_p256_generate(public_be, private_be,
                                  responder->config.rng,
                                  responder->config.rng_argument);
  if (ret == 0)
    {
      ret = responder->config.rng(responder->config.rng_argument,
                                  local_random, sizeof(local_random));
      if (ret > 0)
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      public_swap_order(public_le, public_be);
      memcpy(responder->local_private, private_be, sizeof(private_be));
      memcpy(responder->local_public, public_le, sizeof(public_le));
      memcpy(responder->local_random, local_random,
             sizeof(local_random));
      responder->state = HCI_SMP_RESPONDER_WAIT_REQUEST;
    }
  secure_zero(public_be, sizeof(public_be));
  secure_zero(private_be, sizeof(private_be));
  secure_zero(public_le, sizeof(public_le));
  secure_zero(local_random, sizeof(local_random));
  return ret < 0 ? ret : 0;
}

int hci_smp_responder_submit(struct hci_smp_responder_s *responder,
                             const uint8_t *pdu, size_t length)
{
  if (!valid(responder))
    {
      return -ENODEV;
    }
  if (responder->state == HCI_SMP_RESPONDER_IDLE ||
      responder->state == HCI_SMP_RESPONDER_COMPLETE ||
      responder->state == HCI_SMP_RESPONDER_FAILED)
    {
      return -EINVAL;
    }
  if (responder->input_pending)
    {
      return -EBUSY;
    }
  struct smp_pdu_s parsed;
  int ret = smp_parse(pdu, length, &parsed);
  if (ret < 0)
    {
      return ret;
    }
  memcpy(responder->input, pdu, length);
  responder->input_length = (uint16_t)length;
  responder->input_pending = true;
  return 0;
}

static int fail_local(struct hci_smp_responder_s *responder, uint8_t reason,
                      uint8_t *output, size_t capacity,
                      size_t *output_length)
{
  responder->failure_reason = reason;
  responder->state = HCI_SMP_RESPONDER_FAILED;
  erase_transient_secrets(responder, true);
  int ret = smp_encode_pairing_failed(reason, output, capacity,
                                      output_length);
  return ret < 0 ? ret : HCI_SMP_RESPONDER_FAILED_ACTION;
}

static int generate_passkey(struct hci_smp_responder_s *responder,
                            uint32_t *passkey)
{
  for (unsigned int attempt = 0; attempt < 16; attempt++)
    {
      uint8_t bytes[4];
      int ret = responder->config.rng(
        responder->config.rng_argument, bytes, sizeof(bytes));
      if (ret != 0)
        {
          secure_zero(bytes, sizeof(bytes));
          return ret < 0 ? ret : -EIO;
        }
      uint32_t raw = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
      secure_zero(bytes, sizeof(bytes));
      if (raw < SMP_RESPONDER_PASSKEY_LIMIT)
        {
          *passkey = raw % (SMP_RESPONDER_PASSKEY_MAX + 1u);
          return 0;
        }
    }
  return -EIO;
}

static int generate_passkey_random(struct hci_smp_responder_s *responder,
                                   uint8_t *output, size_t capacity,
                                   size_t *output_length)
{
  uint8_t random[16];
  int ret = responder->config.rng(responder->config.rng_argument, random,
                                  sizeof(random));
  if (ret != 0)
    {
      secure_zero(random, sizeof(random));
      return fail_local(responder, SMP_ERROR_UNSPECIFIED_REASON, output,
                        capacity, output_length);
    }
  memcpy(responder->local_random, random, sizeof(responder->local_random));
  secure_zero(random, sizeof(random));
  return 0;
}

static int send_confirm(struct hci_smp_responder_s *responder,
                        uint8_t *output, size_t capacity,
                        size_t *output_length)
{
  uint8_t confirm[16];
  uint8_t z = 0;
  if (passkey_method(responder->method))
    {
      z = (uint8_t)(0x80u |
        ((responder->passkey >> responder->passkey_round) & 1u));
    }
  int ret = hci_smp_f4(responder->local_public, responder->peer_public,
                       responder->local_random, z, confirm);
  if (ret == 0)
    {
      ret = smp_encode_pairing_confirm(confirm, output, capacity,
                                       output_length);
    }
  secure_zero(confirm, sizeof(confirm));
  if (ret < 0)
    {
      return fail_local(responder, SMP_ERROR_UNSPECIFIED_REASON, output,
                        capacity, output_length);
    }
  responder->state = HCI_SMP_RESPONDER_WAIT_RANDOM;
  return HCI_SMP_RESPONDER_SEND_PDU;
}

static void build_pairing_response(
  const struct hci_smp_responder_s *responder,
  const struct smp_pairing_s *request, struct smp_pairing_s *response)
{
  uint8_t supported = SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  memset(response, 0, sizeof(*response));
  response->io_capability = responder->config.io_capability;
  response->oob_flag = SMP_OOB_NOT_PRESENT;
  response->auth_req = responder->config.auth_req;
  response->max_key_size = SMP_MAX_ENCRYPTION_KEY_SIZE;
  response->initiator_key_distribution =
    request->initiator_key_distribution &
    responder->config.initiator_key_distribution & supported;
  response->responder_key_distribution =
    request->responder_key_distribution &
    responder->config.responder_key_distribution & supported;
}

static int process_request(struct hci_smp_responder_s *responder,
                           const struct smp_pdu_s *pdu, uint8_t *output,
                           size_t capacity, size_t *output_length)
{
  if (pdu->code != SMP_OP_PAIRING_REQUEST)
    {
      return fail_local(responder, SMP_ERROR_COMMAND_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  struct smp_pairing_s request;
  if (smp_decode_pairing(pdu, SMP_OP_PAIRING_REQUEST, &request) < 0)
    {
      return fail_local(responder, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  responder->peer_pairing = request;
  if (request.oob_flag != SMP_OOB_NOT_PRESENT)
    {
      return fail_local(responder, SMP_ERROR_OOB_NOT_AVAILABLE, output,
                        capacity, output_length);
    }
  if ((request.auth_req & SMP_AUTH_SC) == 0)
    {
      return fail_local(responder, SMP_ERROR_AUTHENTICATION_REQUIREMENTS,
                        output, capacity, output_length);
    }
  bool mitm = ((responder->config.auth_req | request.auth_req) &
               SMP_AUTH_MITM) != 0;
  if (!mitm)
    {
      responder->method = HCI_SMP_RESPONDER_METHOD_JUST_WORKS;
    }
  else if (responder->config.io_capability == SMP_IO_NO_INPUT_OUTPUT ||
           request.io_capability == SMP_IO_NO_INPUT_OUTPUT)
    {
      return fail_local(responder, SMP_ERROR_AUTHENTICATION_REQUIREMENTS,
                        output, capacity, output_length);
    }
  else if (io_supports_numeric(responder->config.io_capability) &&
           io_supports_numeric(request.io_capability))
    {
      responder->method = HCI_SMP_RESPONDER_METHOD_NUMERIC_COMPARISON;
    }
  else
    {
      uint8_t method = passkey_io_method(
        responder->config.io_capability, request.io_capability);
      if (method == HCI_SMP_RESPONDER_METHOD_NONE)
        {
          return fail_local(responder, SMP_ERROR_PAIRING_NOT_SUPPORTED,
                            output, capacity, output_length);
        }
      responder->method = method;
      if (method == HCI_SMP_RESPONDER_METHOD_PASSKEY_DISPLAY)
        {
          int generated = generate_passkey(responder, &responder->passkey);
          if (generated < 0)
            {
              return fail_local(responder, SMP_ERROR_UNSPECIFIED_REASON,
                                output, capacity, output_length);
            }
        }
      else if (!responder->config.passkey_available)
        {
          return fail_local(responder, SMP_ERROR_PAIRING_NOT_SUPPORTED,
                            output, capacity, output_length);
        }
      else
        {
          responder->passkey = responder->config.passkey;
        }
    }
  responder->encryption_key_size = request.max_key_size <
    SMP_MAX_ENCRYPTION_KEY_SIZE ? request.max_key_size :
    SMP_MAX_ENCRYPTION_KEY_SIZE;
  build_pairing_response(responder, &request, &responder->local_pairing);
  int ret = smp_encode_pairing(SMP_OP_PAIRING_RESPONSE,
                               &responder->local_pairing, output, capacity,
                               output_length);
  if (ret < 0)
    {
      return ret;
    }
  responder->state = HCI_SMP_RESPONDER_WAIT_PUBLIC_KEY;
  return HCI_SMP_RESPONDER_SEND_PDU;
}

static int process_public_key(struct hci_smp_responder_s *responder,
                              const struct smp_pdu_s *pdu, uint8_t *output,
                              size_t capacity, size_t *output_length)
{
  if (pdu->code != SMP_OP_PAIRING_PUBLIC_KEY)
    {
      return fail_local(responder, SMP_ERROR_COMMAND_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  struct smp_public_key_s key;
  if (smp_decode_public_key(pdu, &key) < 0)
    {
      return fail_local(responder, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  memcpy(responder->peer_public, key.x, 32);
  memcpy(responder->peer_public + 32, key.y, 32);
  uint8_t peer_be[64];
  uint8_t secret_be[32];
  public_swap_order(peer_be, responder->peer_public);
  int ret = hci_smp_p256_validate_public(peer_be);
  if (ret == 0)
    {
      ret = hci_smp_p256_shared_secret(
        peer_be, responder->local_private, responder->config.rng,
        responder->config.rng_argument, secret_be);
      if (ret < 0)
        {
          ret = SMP_ERROR_UNSPECIFIED_REASON;
        }
    }
  else
    {
      ret = SMP_ERROR_INVALID_PARAMETERS;
    }
  if (ret == 0)
    {
      reverse_bytes(responder->dhkey, secret_be, sizeof(secret_be));
      secure_zero(responder->local_private,
                  sizeof(responder->local_private));
      struct smp_public_key_s local_key =
        {responder->local_public, responder->local_public + 32};
      ret = smp_encode_public_key(&local_key, output, capacity,
                                  output_length);
      if (ret == 0)
        {
          responder->state = HCI_SMP_RESPONDER_WAIT_CONFIRM;
          ret = HCI_SMP_RESPONDER_SEND_PDU;
        }
    }
  else
    {
      ret = fail_local(responder, (uint8_t)ret, output, capacity,
                       output_length);
    }
  secure_zero(peer_be, sizeof(peer_be));
  secure_zero(secret_be, sizeof(secret_be));
  return ret;
}

static int process_confirm(struct hci_smp_responder_s *responder,
                           const struct smp_pdu_s *pdu, uint8_t *output,
                           size_t capacity, size_t *output_length)
{
  if (pdu->code != SMP_OP_PAIRING_CONFIRM)
    {
      return fail_local(responder, SMP_ERROR_COMMAND_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  const uint8_t *confirm;
  if (smp_decode_pairing_confirm(pdu, &confirm) < 0)
    {
      return fail_local(responder, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  memcpy(responder->peer_confirm, confirm, 16);
  if (passkey_method(responder->method) && responder->passkey_round != 0)
    {
      int ret = generate_passkey_random(responder, output, capacity,
                                        output_length);
      if (ret != 0)
        {
          return ret;
        }
    }
  return send_confirm(responder, output, capacity, output_length);
}

static int derive_session(struct hci_smp_responder_s *responder,
                          uint8_t *output, size_t capacity,
                          size_t *output_length)
{
  int ret = hci_smp_f5(responder->dhkey, responder->peer_random,
                       responder->local_random,
                       &responder->config.peer_address,
                       &responder->config.local_address,
                       responder->mac_key, responder->ltk);
  if (ret < 0)
    {
      return fail_local(responder, SMP_ERROR_UNSPECIFIED_REASON, output,
                        capacity, output_length);
    }
  if (responder->method == HCI_SMP_RESPONDER_METHOD_NUMERIC_COMPARISON)
    {
      ret = hci_smp_g2(responder->peer_public, responder->local_public,
                       responder->peer_random, responder->local_random,
                       &responder->numeric_passkey);
      if (ret < 0)
        {
          return fail_local(responder, SMP_ERROR_UNSPECIFIED_REASON, output,
                            capacity, output_length);
        }
      responder->state = HCI_SMP_RESPONDER_WAIT_NUMERIC;
      responder->numeric_requested = true;
    }
  else
    {
      responder->state = HCI_SMP_RESPONDER_WAIT_DHKEY_CHECK;
    }
  return 0;
}

static int process_random(struct hci_smp_responder_s *responder,
                          const struct smp_pdu_s *pdu, uint8_t *output,
                          size_t capacity, size_t *output_length)
{
  if (pdu->code != SMP_OP_PAIRING_RANDOM)
    {
      return fail_local(responder, SMP_ERROR_COMMAND_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  const uint8_t *random;
  if (smp_decode_pairing_random(pdu, &random) < 0)
    {
      return fail_local(responder, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  memcpy(responder->peer_random, random, 16);
  uint8_t confirm[16];
  uint8_t z = 0;
  if (passkey_method(responder->method))
    {
      z = (uint8_t)(0x80u |
        ((responder->passkey >> responder->passkey_round) & 1u));
    }
  int ret = hci_smp_f4(responder->peer_public, responder->local_public,
                       responder->peer_random, z, confirm);
  if (ret < 0 ||
      !equal_constant_time(confirm, responder->peer_confirm, 16))
    {
      secure_zero(confirm, sizeof(confirm));
      return fail_local(responder, SMP_ERROR_CONFIRM_VALUE_FAILED, output,
                        capacity, output_length);
    }
  secure_zero(confirm, sizeof(confirm));
  if (passkey_method(responder->method))
    {
      responder->passkey_round++;
      if (responder->passkey_round < 20u)
        {
          ret = smp_encode_pairing_random(responder->local_random, output,
                                          capacity, output_length);
          if (ret < 0)
            {
              return ret;
            }
          responder->state = HCI_SMP_RESPONDER_WAIT_CONFIRM;
          return HCI_SMP_RESPONDER_SEND_PDU;
        }
    }
  ret = derive_session(responder, output, capacity, output_length);
  if (ret != 0)
    {
      return ret;
    }
  ret = smp_encode_pairing_random(responder->local_random, output, capacity,
                                  output_length);
  if (ret < 0)
    {
      return ret;
    }
  return HCI_SMP_RESPONDER_SEND_PDU;
}

static int process_numeric_decision(struct hci_smp_responder_s *responder,
                                    uint8_t *output, size_t capacity,
                                    size_t *output_length)
{
  if (!responder->numeric_prompted)
    {
      responder->numeric_prompted = true;
      *output_length = 0;
      return HCI_SMP_RESPONDER_CONFIRM_NUMERIC;
    }
  if (!responder->numeric_decided)
    {
      *output_length = 0;
      return HCI_SMP_RESPONDER_WAIT;
    }
  if (!responder->numeric_accepted)
    {
      return fail_local(responder, SMP_ERROR_NUMERIC_COMPARISON_FAILED,
                        output, capacity, output_length);
    }
  responder->state = HCI_SMP_RESPONDER_WAIT_DHKEY_CHECK;
  *output_length = 0;
  return HCI_SMP_RESPONDER_WAIT;
}

static int process_dhkey_check(struct hci_smp_responder_s *responder,
                               const struct smp_pdu_s *pdu, uint8_t *output,
                               size_t capacity, size_t *output_length)
{
  if (pdu->code != SMP_OP_PAIRING_DHKEY_CHECK)
    {
      return fail_local(responder, SMP_ERROR_COMMAND_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  const uint8_t *received;
  if (smp_decode_dhkey_check(pdu, &received) < 0)
    {
      return fail_local(responder, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  uint8_t initiator_io[3] =
    {responder->peer_pairing.io_capability,
     responder->peer_pairing.oob_flag, responder->peer_pairing.auth_req};
  uint8_t r[16];
  uint8_t expected[16];
  dhkey_r(responder, r);
  int ret = hci_smp_f6(responder->mac_key, responder->peer_random,
                       responder->local_random, r, initiator_io,
                       &responder->config.peer_address,
                       &responder->config.local_address, expected);
  secure_zero(r, sizeof(r));
  if (ret < 0 || !equal_constant_time(received, expected, 16))
    {
      secure_zero(expected, sizeof(expected));
      return fail_local(responder, SMP_ERROR_DHKEY_CHECK_FAILED, output,
                        capacity, output_length);
    }
  secure_zero(expected, sizeof(expected));
  uint8_t responder_io[3] =
    {responder->local_pairing.io_capability,
     responder->local_pairing.oob_flag, responder->local_pairing.auth_req};
  uint8_t check[16];
  dhkey_r(responder, r);
  ret = hci_smp_f6(responder->mac_key, responder->local_random,
                   responder->peer_random, r, responder_io,
                   &responder->config.local_address,
                   &responder->config.peer_address, check);
  secure_zero(r, sizeof(r));
  if (ret == 0)
    {
      ret = smp_encode_dhkey_check(check, output, capacity, output_length);
    }
  secure_zero(check, sizeof(check));
  if (ret < 0)
    {
      return fail_local(responder, SMP_ERROR_UNSPECIFIED_REASON, output,
                        capacity, output_length);
    }
  erase_transient_secrets(responder, false);
  responder->state = HCI_SMP_RESPONDER_COMPLETE;
  return HCI_SMP_RESPONDER_SEND_PDU;
}

int hci_smp_responder_step(struct hci_smp_responder_s *responder,
                           uint8_t *output, size_t capacity,
                           size_t *output_length)
{
  if (!valid(responder) || output == NULL || output_length == NULL)
    {
      return valid(responder) ? -EINVAL : -ENODEV;
    }
  if (capacity < SMP_MAX_PDU)
    {
      return -ENOSPC;
    }
  *output_length = 0;
  if (responder->state == HCI_SMP_RESPONDER_IDLE)
    {
      return -EINVAL;
    }
  if (responder->state == HCI_SMP_RESPONDER_COMPLETE ||
      responder->state == HCI_SMP_RESPONDER_FAILED)
    {
      return HCI_SMP_RESPONDER_WAIT;
    }
  if (responder->state == HCI_SMP_RESPONDER_WAIT_NUMERIC)
    {
      return process_numeric_decision(responder, output, capacity,
                                      output_length);
    }
  if (!responder->input_pending)
    {
      return HCI_SMP_RESPONDER_WAIT;
    }
  struct smp_pdu_s pdu;
  int ret = smp_parse(responder->input, responder->input_length, &pdu);
  responder->input_pending = false;
  if (ret < 0)
    {
      return fail_local(responder, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  if (pdu.code == SMP_OP_PAIRING_FAILED)
    {
      struct smp_pairing_failed_s failed;
      if (smp_decode_pairing_failed(&pdu, &failed) < 0)
        {
          return fail_local(responder, SMP_ERROR_INVALID_PARAMETERS, output,
                            capacity, output_length);
        }
      responder->failure_reason = failed.reason;
      responder->state = HCI_SMP_RESPONDER_FAILED;
      erase_transient_secrets(responder, true);
      return HCI_SMP_RESPONDER_FAILED_ACTION;
    }
  switch (responder->state)
    {
      case HCI_SMP_RESPONDER_WAIT_REQUEST:
        return process_request(responder, &pdu, output, capacity,
                               output_length);
      case HCI_SMP_RESPONDER_WAIT_PUBLIC_KEY:
        return process_public_key(responder, &pdu, output, capacity,
                                  output_length);
      case HCI_SMP_RESPONDER_WAIT_CONFIRM:
        return process_confirm(responder, &pdu, output, capacity,
                               output_length);
      case HCI_SMP_RESPONDER_WAIT_RANDOM:
        return process_random(responder, &pdu, output, capacity,
                              output_length);
      case HCI_SMP_RESPONDER_WAIT_DHKEY_CHECK:
        return process_dhkey_check(responder, &pdu, output, capacity,
                                   output_length);
      default:
        return fail_local(responder, SMP_ERROR_UNSPECIFIED_REASON, output,
                          capacity, output_length);
    }
}

int hci_smp_responder_numeric_confirm(
  struct hci_smp_responder_s *responder, bool accepted)
{
  if (!valid(responder))
    {
      return -ENODEV;
    }
  if (responder->state != HCI_SMP_RESPONDER_WAIT_NUMERIC ||
      !responder->numeric_requested || !responder->numeric_prompted ||
      responder->numeric_decided)
    {
      return -EBUSY;
    }
  responder->numeric_decided = true;
  responder->numeric_accepted = accepted;
  return 0;
}

int hci_smp_responder_uninitialize(
  struct hci_smp_responder_s *responder)
{
  if (!valid(responder))
    {
      return -ENODEV;
    }
  secure_zero(responder, sizeof(*responder));
  return 0;
}
