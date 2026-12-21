/****************************************************************************
 * drivers/bluetooth/smp_initiator.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "smp_initiator.h"

#define SMP_INITIATOR_PASSKEY_MAX 999999u
#define SMP_INITIATOR_PASSKEY_LIMIT 4294000000u

static bool valid(const struct hci_smp_initiator_s *initiator)
{
  return initiator != NULL && initiator->identity == initiator;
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
  return method == HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY ||
         method == HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY;
}

static uint8_t passkey_io_method(uint8_t local, uint8_t peer)
{
  if (peer == SMP_IO_KEYBOARD_ONLY &&
      (local == SMP_IO_DISPLAY_ONLY || local == SMP_IO_DISPLAY_YES_NO ||
       local == SMP_IO_KEYBOARD_DISPLAY))
    {
      return HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY;
    }
  if (local == SMP_IO_KEYBOARD_ONLY &&
      (peer == SMP_IO_DISPLAY_ONLY || peer == SMP_IO_DISPLAY_YES_NO ||
       peer == SMP_IO_KEYBOARD_DISPLAY))
    {
      return HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY;
    }
  if (local == SMP_IO_KEYBOARD_DISPLAY && peer == SMP_IO_DISPLAY_ONLY)
    {
      return HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY;
    }
  if (local == SMP_IO_DISPLAY_ONLY && peer == SMP_IO_KEYBOARD_DISPLAY)
    {
      return HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY;
    }
  return HCI_SMP_INITIATOR_METHOD_NONE;
}

static void dhkey_r(const struct hci_smp_initiator_s *initiator,
                    uint8_t r[16])
{
  memset(r, 0, 16);
  if (passkey_method(initiator->method))
    {
      r[0] = (uint8_t)initiator->passkey;
      r[1] = (uint8_t)(initiator->passkey >> 8);
      r[2] = (uint8_t)(initiator->passkey >> 16);
      r[3] = (uint8_t)(initiator->passkey >> 24);
    }
}

static bool config_valid(const struct hci_smp_initiator_config_s *config)
{
  if (config == NULL || config->rng == NULL ||
      config->io_capability > SMP_IO_KEYBOARD_DISPLAY ||
      config->local_address.type > 3 || config->peer_address.type > 3 ||
      (config->responder_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      (config->initiator_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      ((config->initiator_key_distribution & SMP_DIST_IDENTITY_KEY) != 0 &&
       (config->local_irk == NULL || config->local_address.type > 1)) ||
      ((config->initiator_key_distribution & SMP_DIST_SIGNING_KEY) != 0 &&
       config->local_csrk == NULL) ||
      (config->passkey_available &&
       config->passkey > SMP_INITIATOR_PASSKEY_MAX) ||
      (config->auth_req & SMP_AUTH_SC) == 0 ||
      (config->auth_req & (uint8_t)~SMP_AUTH_ALLOWED_MASK) != 0 ||
      (config->auth_req & SMP_AUTH_BONDING_MASK) > SMP_AUTH_BONDING ||
      (config->auth_req &
         (SMP_AUTH_KEYPRESS | SMP_AUTH_CT2)) != 0)
    {
      return false;
    }
  if ((config->auth_req & SMP_AUTH_MITM) != 0 &&
      config->io_capability == SMP_IO_NO_INPUT_OUTPUT)
    {
      return false;
    }
  return true;
}

static void erase_transient_secrets(struct hci_smp_initiator_s *initiator,
                                    bool erase_ltk)
{
  secure_zero(initiator->local_private,
              sizeof(initiator->local_private));
  secure_zero(initiator->local_random,
              sizeof(initiator->local_random));
  secure_zero(initiator->peer_random, sizeof(initiator->peer_random));
  secure_zero(initiator->peer_confirm, sizeof(initiator->peer_confirm));
  secure_zero(initiator->dhkey, sizeof(initiator->dhkey));
  secure_zero(initiator->mac_key, sizeof(initiator->mac_key));
  initiator->passkey = 0;
  initiator->passkey_round = 0;
  if (erase_ltk)
    {
      secure_zero(initiator->ltk, sizeof(initiator->ltk));
    }
}

int hci_smp_initiator_initialize(
  struct hci_smp_initiator_s *initiator,
  const struct hci_smp_initiator_config_s *config)
{
  if (initiator == NULL || !config_valid(config) ||
      initiator->identity != NULL)
    {
      return -EINVAL;
    }
  memset(initiator, 0, sizeof(*initiator));
  initiator->config = *config;
  initiator->identity = initiator;
  return 0;
}

int hci_smp_initiator_start(struct hci_smp_initiator_s *initiator,
                            uint8_t *output, size_t capacity,
                            size_t *output_length)
{
  if (!valid(initiator))
    {
      return -ENODEV;
    }
  if (initiator->state != HCI_SMP_INITIATOR_IDLE)
    {
      return -EBUSY;
    }
  uint8_t public_be[64];
  uint8_t private_be[32];
  uint8_t public_le[64];
  uint8_t local_random[16];
  struct smp_pairing_s pairing =
    {initiator->config.io_capability, SMP_OOB_NOT_PRESENT,
     initiator->config.auth_req, SMP_MAX_ENCRYPTION_KEY_SIZE,
     initiator->config.initiator_key_distribution,
     initiator->config.responder_key_distribution};
  int ret = hci_smp_p256_generate(public_be, private_be,
                                  initiator->config.rng,
                                  initiator->config.rng_argument);
  if (ret == 0)
    {
      ret = initiator->config.rng(initiator->config.rng_argument,
                                  local_random, sizeof(local_random));
      if (ret > 0)
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      public_swap_order(public_le, public_be);
      ret = smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, output,
                               capacity, output_length);
    }
  if (ret == 0)
    {
      initiator->local_pairing = pairing;
      memcpy(initiator->local_private, private_be, sizeof(private_be));
      memcpy(initiator->local_public, public_le, sizeof(public_le));
      memcpy(initiator->local_random, local_random,
             sizeof(local_random));
      initiator->state = HCI_SMP_INITIATOR_WAIT_RESPONSE;
    }
  secure_zero(public_be, sizeof(public_be));
  secure_zero(private_be, sizeof(private_be));
  secure_zero(public_le, sizeof(public_le));
  secure_zero(local_random, sizeof(local_random));
  return ret < 0 ? ret : 0;
}

int hci_smp_initiator_submit(struct hci_smp_initiator_s *initiator,
                             const uint8_t *pdu, size_t length)
{
  if (!valid(initiator))
    {
      return -ENODEV;
    }
  if (initiator->state == HCI_SMP_INITIATOR_IDLE ||
      initiator->state == HCI_SMP_INITIATOR_COMPLETE ||
      initiator->state == HCI_SMP_INITIATOR_FAILED)
    {
      return -EINVAL;
    }
  if (initiator->input_pending)
    {
      return -EBUSY;
    }
  struct smp_pdu_s parsed;
  int ret = smp_parse(pdu, length, &parsed);
  if (ret < 0)
    {
      return ret;
    }
  memcpy(initiator->input, pdu, length);
  initiator->input_length = (uint16_t)length;
  initiator->input_pending = true;
  return 0;
}

static int send_local_dhkey_check(struct hci_smp_initiator_s *initiator,
                                  uint8_t *output, size_t capacity,
                                  size_t *output_length)
{
  uint8_t io_capability[3] =
    {initiator->local_pairing.io_capability,
     initiator->local_pairing.oob_flag, initiator->local_pairing.auth_req};
  uint8_t check[16];
  uint8_t r[16];
  dhkey_r(initiator, r);
  int ret = hci_smp_f6(initiator->mac_key, initiator->local_random,
                       initiator->peer_random, r, io_capability,
                       &initiator->config.local_address,
                       &initiator->config.peer_address, check);
  if (ret == 0)
    {
      ret = smp_encode_dhkey_check(check, output, capacity, output_length);
    }
  secure_zero(check, sizeof(check));
  secure_zero(r, sizeof(r));
  if (ret < 0)
    {
      return ret;
    }
  initiator->state = HCI_SMP_INITIATOR_WAIT_DHKEY_CHECK;
  return HCI_SMP_INITIATOR_SEND_PDU;
}

static int fail_local(struct hci_smp_initiator_s *initiator, uint8_t reason,
                      uint8_t *output, size_t capacity,
                      size_t *output_length)
{
  initiator->failure_reason = reason;
  initiator->state = HCI_SMP_INITIATOR_FAILED;
  erase_transient_secrets(initiator, true);
  int ret = smp_encode_pairing_failed(reason, output, capacity,
                                      output_length);
  return ret < 0 ? ret : HCI_SMP_INITIATOR_FAILED_ACTION;
}

static int generate_passkey(struct hci_smp_initiator_s *initiator,
                            uint32_t *passkey)
{
  for (unsigned int attempt = 0; attempt < 16; attempt++)
    {
      uint8_t bytes[4];
      int ret = initiator->config.rng(
        initiator->config.rng_argument, bytes, sizeof(bytes));
      if (ret != 0)
        {
          secure_zero(bytes, sizeof(bytes));
          return ret < 0 ? ret : -EIO;
        }
      uint32_t raw = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
      secure_zero(bytes, sizeof(bytes));
      if (raw < SMP_INITIATOR_PASSKEY_LIMIT)
        {
          *passkey = raw % (SMP_INITIATOR_PASSKEY_MAX + 1u);
          return 0;
        }
    }
  return -EIO;
}

static int generate_passkey_random(struct hci_smp_initiator_s *initiator,
                                   uint8_t *output, size_t capacity,
                                   size_t *output_length)
{
  uint8_t random[16];
  int ret = initiator->config.rng(initiator->config.rng_argument, random,
                                  sizeof(random));
  if (ret != 0)
    {
      secure_zero(random, sizeof(random));
      return fail_local(initiator, SMP_ERROR_UNSPECIFIED_REASON, output,
                        capacity, output_length);
    }
  memcpy(initiator->local_random, random, sizeof(initiator->local_random));
  secure_zero(random, sizeof(random));
  return 0;
}

static int send_confirm(struct hci_smp_initiator_s *initiator,
                        uint8_t *output, size_t capacity,
                        size_t *output_length)
{
  uint8_t confirm[16];
  uint8_t z = 0;
  if (passkey_method(initiator->method))
    {
      z = (uint8_t)(0x80u |
        ((initiator->passkey >> initiator->passkey_round) & 1u));
    }
  int ret = hci_smp_f4(initiator->local_public, initiator->peer_public,
                       initiator->local_random, z, confirm);
  if (ret == 0)
    {
      ret = smp_encode_pairing_confirm(confirm, output, capacity,
                                       output_length);
    }
  secure_zero(confirm, sizeof(confirm));
  if (ret < 0)
    {
      return fail_local(initiator, SMP_ERROR_UNSPECIFIED_REASON, output,
                        capacity, output_length);
    }
  initiator->state = HCI_SMP_INITIATOR_WAIT_CONFIRM;
  return HCI_SMP_INITIATOR_SEND_PDU;
}

static bool expect_command(const struct smp_pdu_s *pdu, uint8_t command)
{
  return pdu->code == command;
}

static int process_response(struct hci_smp_initiator_s *initiator,
                            const struct smp_pdu_s *pdu, uint8_t *output,
                            size_t capacity, size_t *output_length)
{
  if (!expect_command(pdu, SMP_OP_PAIRING_RESPONSE))
    {
      return fail_local(initiator, SMP_ERROR_COMMAND_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  struct smp_pairing_s response;
  if (smp_decode_pairing(pdu, SMP_OP_PAIRING_RESPONSE, &response) < 0)
    {
      return fail_local(initiator, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  initiator->peer_pairing = response;
  if (response.oob_flag != SMP_OOB_NOT_PRESENT)
    {
      return fail_local(initiator, SMP_ERROR_OOB_NOT_AVAILABLE, output,
                        capacity, output_length);
    }
  if ((response.auth_req & SMP_AUTH_SC) == 0)
    {
      return fail_local(initiator, SMP_ERROR_AUTHENTICATION_REQUIREMENTS,
                        output, capacity, output_length);
    }
  if ((response.initiator_key_distribution &
       (uint8_t)~initiator->config.initiator_key_distribution) != 0 ||
      (response.initiator_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0 ||
      (response.responder_key_distribution &
       (uint8_t)~initiator->config.responder_key_distribution) != 0 ||
      (response.responder_key_distribution &
       (uint8_t)~(SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)) != 0)
    {
      return fail_local(initiator, SMP_ERROR_PAIRING_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  bool mitm = ((initiator->local_pairing.auth_req | response.auth_req) &
               SMP_AUTH_MITM) != 0;
  if (!mitm)
    {
      initiator->method = HCI_SMP_INITIATOR_METHOD_JUST_WORKS;
    }
  else if (initiator->local_pairing.io_capability ==
             SMP_IO_NO_INPUT_OUTPUT ||
           response.io_capability == SMP_IO_NO_INPUT_OUTPUT)
    {
      return fail_local(initiator, SMP_ERROR_AUTHENTICATION_REQUIREMENTS,
                        output, capacity, output_length);
    }
  else if (io_supports_numeric(initiator->local_pairing.io_capability) &&
           io_supports_numeric(response.io_capability))
    {
      initiator->method = HCI_SMP_INITIATOR_METHOD_NUMERIC_COMPARISON;
    }
  else
    {
      uint8_t method = passkey_io_method(
        initiator->local_pairing.io_capability, response.io_capability);
      if (method == HCI_SMP_INITIATOR_METHOD_NONE)
        {
          return fail_local(initiator, SMP_ERROR_PAIRING_NOT_SUPPORTED,
                            output, capacity, output_length);
        }
      initiator->method = method;
      if (method == HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY)
        {
          int generated = generate_passkey(initiator, &initiator->passkey);
          if (generated < 0)
            {
              return fail_local(initiator, SMP_ERROR_UNSPECIFIED_REASON,
                                output, capacity, output_length);
            }
        }
      else if (!initiator->config.passkey_available)
        {
          return fail_local(initiator, SMP_ERROR_PAIRING_NOT_SUPPORTED,
                            output, capacity, output_length);
        }
      else
        {
          initiator->passkey = initiator->config.passkey;
        }
    }
  initiator->encryption_key_size = response.max_key_size <
    initiator->local_pairing.max_key_size ? response.max_key_size :
    initiator->local_pairing.max_key_size;
  struct smp_public_key_s key =
    {initiator->local_public, initiator->local_public + 32};
  int ret = smp_encode_public_key(&key, output, capacity, output_length);
  if (ret < 0)
    {
      return ret;
    }
  initiator->state = HCI_SMP_INITIATOR_WAIT_PUBLIC_KEY;
  return HCI_SMP_INITIATOR_SEND_PDU;
}

static int process_public_key(struct hci_smp_initiator_s *initiator,
                              const struct smp_pdu_s *pdu, uint8_t *output,
                              size_t capacity, size_t *output_length)
{
  if (!expect_command(pdu, SMP_OP_PAIRING_PUBLIC_KEY))
    {
      return fail_local(initiator, SMP_ERROR_COMMAND_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  struct smp_public_key_s key;
  if (smp_decode_public_key(pdu, &key) < 0)
    {
      return fail_local(initiator, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  memcpy(initiator->peer_public, key.x, 32);
  memcpy(initiator->peer_public + 32, key.y, 32);
  uint8_t peer_be[64];
  uint8_t secret_be[32];
  public_swap_order(peer_be, initiator->peer_public);
  int ret = hci_smp_p256_validate_public(peer_be);
  if (ret == 0)
    {
      ret = hci_smp_p256_shared_secret(
        peer_be, initiator->local_private, initiator->config.rng,
        initiator->config.rng_argument, secret_be);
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
      reverse_bytes(initiator->dhkey, secret_be, sizeof(secret_be));
      secure_zero(initiator->local_private,
                  sizeof(initiator->local_private));
    }
  else
    {
    ret = fail_local(initiator, (uint8_t)ret, output, capacity,
                     output_length);
    }
  secure_zero(peer_be, sizeof(peer_be));
  secure_zero(secret_be, sizeof(secret_be));
  if (ret == 0 && passkey_method(initiator->method))
    {
      ret = generate_passkey_random(initiator, output, capacity,
                                    output_length);
      if (ret == 0)
        {
          ret = send_confirm(initiator, output, capacity, output_length);
        }
    }
  else if (ret == 0)
    {
      ret = send_confirm(initiator, output, capacity, output_length);
    }
  return ret;
}

static int send_random(struct hci_smp_initiator_s *initiator, uint8_t *output,
                       size_t capacity, size_t *output_length)
{
  int ret = smp_encode_pairing_random(initiator->local_random, output,
                                      capacity, output_length);
  if (ret < 0)
    {
      return ret;
    }
  initiator->state = HCI_SMP_INITIATOR_WAIT_RANDOM;
  return HCI_SMP_INITIATOR_SEND_PDU;
}

static int process_confirm(struct hci_smp_initiator_s *initiator,
                           const struct smp_pdu_s *pdu, uint8_t *output,
                           size_t capacity, size_t *output_length)
{
  if (!expect_command(pdu, SMP_OP_PAIRING_CONFIRM))
    {
      return fail_local(initiator, SMP_ERROR_COMMAND_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  const uint8_t *confirm;
  if (smp_decode_pairing_confirm(pdu, &confirm) < 0)
    {
      return fail_local(initiator, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  memcpy(initiator->peer_confirm, confirm, 16);
  return send_random(initiator, output, capacity, output_length);
}

static int process_random(struct hci_smp_initiator_s *initiator,
                          const struct smp_pdu_s *pdu, uint8_t *output,
                          size_t capacity, size_t *output_length)
{
  if (!expect_command(pdu, SMP_OP_PAIRING_RANDOM))
    {
      return fail_local(initiator, SMP_ERROR_COMMAND_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  const uint8_t *random;
  if (smp_decode_pairing_random(pdu, &random) < 0)
    {
      return fail_local(initiator, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  memcpy(initiator->peer_random, random, 16);
  uint8_t confirm[16];
  uint8_t z = 0;
  if (passkey_method(initiator->method))
    {
      z = (uint8_t)(0x80u |
        ((initiator->passkey >> initiator->passkey_round) & 1u));
    }
  int ret = hci_smp_f4(initiator->peer_public, initiator->local_public,
                       initiator->peer_random, z, confirm);
  if (ret < 0 ||
      !equal_constant_time(confirm, initiator->peer_confirm, 16))
    {
      secure_zero(confirm, sizeof(confirm));
      return fail_local(initiator, SMP_ERROR_CONFIRM_VALUE_FAILED, output,
                        capacity, output_length);
    }
  secure_zero(confirm, sizeof(confirm));
  if (passkey_method(initiator->method))
    {
      initiator->passkey_round++;
      if (initiator->passkey_round < 20u)
        {
          ret = generate_passkey_random(initiator, output, capacity,
                                        output_length);
          return ret == 0 ? send_confirm(initiator, output, capacity,
                                         output_length) : ret;
        }
    }
  ret = hci_smp_f5(initiator->dhkey, initiator->local_random,
                   initiator->peer_random, &initiator->config.local_address,
                   &initiator->config.peer_address, initiator->mac_key,
                   initiator->ltk);
  if (ret < 0)
    {
      return fail_local(initiator, SMP_ERROR_UNSPECIFIED_REASON, output,
                        capacity, output_length);
    }
  if (initiator->method == HCI_SMP_INITIATOR_METHOD_NUMERIC_COMPARISON)
    {
      ret = hci_smp_g2(initiator->local_public, initiator->peer_public,
                       initiator->local_random, initiator->peer_random,
                       &initiator->numeric_passkey);
      if (ret < 0)
        {
          return fail_local(initiator, SMP_ERROR_UNSPECIFIED_REASON, output,
                            capacity, output_length);
        }
      initiator->state = HCI_SMP_INITIATOR_WAIT_NUMERIC;
      initiator->numeric_requested = true;
      *output_length = 0;
      return HCI_SMP_INITIATOR_CONFIRM_NUMERIC;
    }
  return send_local_dhkey_check(initiator, output, capacity,
                                output_length);
}

static int process_numeric_decision(struct hci_smp_initiator_s *initiator,
                                    uint8_t *output, size_t capacity,
                                    size_t *output_length)
{
  if (!initiator->numeric_decided)
    {
      *output_length = 0;
      return HCI_SMP_INITIATOR_WAIT;
    }
  if (!initiator->numeric_accepted)
    {
      return fail_local(initiator, SMP_ERROR_NUMERIC_COMPARISON_FAILED,
                        output, capacity, output_length);
    }
  return send_local_dhkey_check(initiator, output, capacity,
                                output_length);
}

static int process_dhkey_check(struct hci_smp_initiator_s *initiator,
                               const struct smp_pdu_s *pdu, uint8_t *output,
                               size_t capacity, size_t *output_length)
{
  if (!expect_command(pdu, SMP_OP_PAIRING_DHKEY_CHECK))
    {
      return fail_local(initiator, SMP_ERROR_COMMAND_NOT_SUPPORTED, output,
                        capacity, output_length);
    }
  const uint8_t *received;
  if (smp_decode_dhkey_check(pdu, &received) < 0)
    {
      return fail_local(initiator, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  uint8_t responder_io[3] =
    {initiator->peer_pairing.io_capability,
     initiator->peer_pairing.oob_flag, initiator->peer_pairing.auth_req};
  uint8_t expected[16];
  uint8_t r[16];
  dhkey_r(initiator, r);
  int ret = hci_smp_f6(initiator->mac_key, initiator->peer_random,
                       initiator->local_random, r, responder_io,
                       &initiator->config.peer_address,
                       &initiator->config.local_address, expected);
  secure_zero(r, sizeof(r));
  if (ret < 0 || !equal_constant_time(received, expected, 16))
    {
      secure_zero(expected, sizeof(expected));
      return fail_local(initiator, SMP_ERROR_DHKEY_CHECK_FAILED, output,
                        capacity, output_length);
    }
  secure_zero(expected, sizeof(expected));
  erase_transient_secrets(initiator, false);
  initiator->state = HCI_SMP_INITIATOR_COMPLETE;
  *output_length = 0;
  return HCI_SMP_INITIATOR_START_ENCRYPTION;
}

int hci_smp_initiator_step(struct hci_smp_initiator_s *initiator,
                           uint8_t *output, size_t capacity,
                           size_t *output_length)
{
  if (!valid(initiator) || output == NULL || output_length == NULL)
    {
      return valid(initiator) && (output == NULL || output_length == NULL) ?
        -EINVAL : -ENODEV;
    }
  if (capacity < SMP_MAX_PDU)
    {
      return -ENOSPC;
    }
  *output_length = 0;
  if (initiator->state == HCI_SMP_INITIATOR_IDLE)
    {
      return -EINVAL;
    }
  if (initiator->state == HCI_SMP_INITIATOR_COMPLETE ||
      initiator->state == HCI_SMP_INITIATOR_FAILED)
    {
      return HCI_SMP_INITIATOR_WAIT;
    }
  if (initiator->state == HCI_SMP_INITIATOR_WAIT_NUMERIC)
    {
      return process_numeric_decision(initiator, output, capacity,
                                      output_length);
    }
  if (!initiator->input_pending)
    {
      return HCI_SMP_INITIATOR_WAIT;
    }
  struct smp_pdu_s pdu;
  int ret = smp_parse(initiator->input, initiator->input_length, &pdu);
  initiator->input_pending = false;
  if (ret < 0)
    {
      return fail_local(initiator, SMP_ERROR_INVALID_PARAMETERS, output,
                        capacity, output_length);
    }
  if (pdu.code == SMP_OP_PAIRING_FAILED)
    {
      struct smp_pairing_failed_s failed;
      if (smp_decode_pairing_failed(&pdu, &failed) < 0)
        {
          return fail_local(initiator, SMP_ERROR_INVALID_PARAMETERS, output,
                            capacity, output_length);
        }
      initiator->failure_reason = failed.reason;
      initiator->state = HCI_SMP_INITIATOR_FAILED;
      erase_transient_secrets(initiator, true);
      return HCI_SMP_INITIATOR_FAILED_ACTION;
    }
  switch (initiator->state)
    {
      case HCI_SMP_INITIATOR_WAIT_RESPONSE:
        return process_response(initiator, &pdu, output, capacity,
                                output_length);
      case HCI_SMP_INITIATOR_WAIT_PUBLIC_KEY:
        return process_public_key(initiator, &pdu, output, capacity,
                                  output_length);
      case HCI_SMP_INITIATOR_WAIT_CONFIRM:
        return process_confirm(initiator, &pdu, output, capacity,
                               output_length);
      case HCI_SMP_INITIATOR_WAIT_RANDOM:
        return process_random(initiator, &pdu, output, capacity,
                              output_length);
      case HCI_SMP_INITIATOR_WAIT_DHKEY_CHECK:
        return process_dhkey_check(initiator, &pdu, output, capacity,
                                   output_length);
      default:
        return fail_local(initiator, SMP_ERROR_UNSPECIFIED_REASON, output,
                          capacity, output_length);
    }
}

int hci_smp_initiator_numeric_confirm(
  struct hci_smp_initiator_s *initiator, bool accepted)
{
  if (!valid(initiator))
    {
      return -ENODEV;
    }
  if (initiator->state != HCI_SMP_INITIATOR_WAIT_NUMERIC ||
      !initiator->numeric_requested || initiator->numeric_decided)
    {
      return -EBUSY;
    }
  initiator->numeric_decided = true;
  initiator->numeric_accepted = accepted;
  return 0;
}

int hci_smp_initiator_uninitialize(struct hci_smp_initiator_s *initiator)
{
  if (!valid(initiator))
    {
      return -ENODEV;
    }
  secure_zero(initiator, sizeof(*initiator));
  return 0;
}
