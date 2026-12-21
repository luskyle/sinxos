/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/smp_initiator.h"

struct rng_s
{
  uint64_t state;
  int failure;
};

static int random_bytes(void *argument, uint8_t *output, size_t length)
{
  struct rng_s *rng = argument;
  if (rng->failure != 0)
    {
      return rng->failure;
    }
  for (size_t i = 0; i < length; i++)
    {
      rng->state ^= rng->state << 13;
      rng->state ^= rng->state >> 7;
      rng->state ^= rng->state << 17;
      output[i] = (uint8_t)(rng->state >> 24);
    }
  return 0;
}

struct fail_second_rng_s
{
  uint64_t state;
  unsigned int calls;
};

static int fail_second_random(void *argument, uint8_t *output, size_t length)
{
  struct fail_second_rng_s *rng = argument;
  rng->calls++;
  if (rng->calls == 2)
    {
      return -EACCES;
    }
  for (size_t i = 0; i < length; i++)
    {
      rng->state ^= rng->state << 13;
      rng->state ^= rng->state >> 7;
      rng->state ^= rng->state << 17;
      output[i] = (uint8_t)(rng->state >> 24);
    }
  return 0;
}

struct reject_rng_s
{
  uint64_t state;
  unsigned int short_calls;
};

static int reject_first_passkey_random(void *argument, uint8_t *output,
                                       size_t length)
{
  struct reject_rng_s *rng = argument;
  if (length == 4)
    {
      rng->short_calls++;
      if (rng->short_calls == 1u)
        {
          memset(output, 0xff, length);
          return 0;
        }
    }
  for (size_t i = 0; i < length; i++)
    {
      rng->state ^= rng->state << 13;
      rng->state ^= rng->state >> 7;
      rng->state ^= rng->state << 17;
      output[i] = (uint8_t)(rng->state >> 24);
    }
  return 0;
}

static void reverse(uint8_t *output, const uint8_t *input, size_t length)
{
  for (size_t i = 0; i < length; i++) output[i] = input[length - 1u - i];
}

static void swap_public(uint8_t output[64], const uint8_t input[64])
{
  reverse(output, input, 32);
  reverse(output + 32, input + 32, 32);
}

static const uint8_t peer_private[32] =
  {0x8d, 0x4a, 0x62, 0x53, 0x18, 0x8c, 0xfb, 0x1c,
   0x8f, 0xb6, 0x43, 0x98, 0x90, 0x33, 0x55, 0x09,
   0xa6, 0x25, 0xea, 0xa3, 0xca, 0x45, 0xe5, 0xb8,
   0xe2, 0x5a, 0x05, 0x5d, 0xac, 0x30, 0x77, 0xed};
static const uint8_t peer_random[16] =
  {0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47,
   0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f};
static uint8_t peer_public[64];

static const struct hci_smp_address_s local_address =
  {0, {1, 2, 3, 4, 5, 6}};
static const struct hci_smp_address_s peer_address =
  {1, {6, 5, 4, 3, 2, 1}};

static void setup_peer_public(void)
{
  uint8_t big_endian[64];
  assert(!hci_smp_p256_public_from_private(peer_private, big_endian));
  swap_public(peer_public, big_endian);
}

static struct hci_smp_initiator_config_s make_config(
  struct rng_s *rng, uint8_t io, uint8_t auth)
{
  struct hci_smp_initiator_config_s config =
  {
    local_address, peer_address, io, auth, 0, random_bytes, rng, false, 0,
    0, NULL, NULL
  };
  return config;
}

static void begin(struct hci_smp_initiator_s *engine, struct rng_s *rng,
                  uint8_t io, uint8_t auth, uint8_t *output,
                  size_t *length)
{
  struct hci_smp_initiator_config_s config = make_config(rng, io, auth);
  memset(engine, 0, sizeof(*engine));
  assert(!hci_smp_initiator_initialize(engine, &config));
  assert(!hci_smp_initiator_start(engine, output, SMP_MAX_PDU, length));
  assert(*length == 7 && output[0] == SMP_OP_PAIRING_REQUEST &&
         output[1] == io && output[2] == 0 && output[3] == auth &&
         output[4] == 16 && output[5] == 0 && output[6] == 0);
}

static int response(struct hci_smp_initiator_s *engine, uint8_t io,
                    uint8_t auth, uint8_t max_key, uint8_t *output,
                    size_t *length)
{
  struct smp_pairing_s pairing = {io, 0, auth, max_key, 0, 0};
  uint8_t encoded[16];
  size_t encoded_length;
  assert(!smp_encode_pairing(SMP_OP_PAIRING_RESPONSE, &pairing, encoded,
                             sizeof(encoded), &encoded_length));
  assert(!hci_smp_initiator_submit(engine, encoded, encoded_length));
  return hci_smp_initiator_step(engine, output, SMP_MAX_PDU, length);
}

static int public_key(struct hci_smp_initiator_s *engine,
                      const uint8_t key[64], uint8_t *output,
                      size_t *length)
{
  struct smp_public_key_s public_key = {key, key + 32};
  uint8_t encoded[65];
  size_t encoded_length;
  assert(!smp_encode_public_key(&public_key, encoded, sizeof(encoded),
                                &encoded_length));
  assert(!hci_smp_initiator_submit(engine, encoded, encoded_length));
  return hci_smp_initiator_step(engine, output, SMP_MAX_PDU, length);
}

static int confirm(struct hci_smp_initiator_s *engine, const uint8_t value[16],
                   uint8_t *output, size_t *length)
{
  uint8_t encoded[17];
  size_t encoded_length;
  assert(!smp_encode_pairing_confirm(value, encoded, sizeof(encoded),
                                     &encoded_length));
  assert(!hci_smp_initiator_submit(engine, encoded, encoded_length));
  return hci_smp_initiator_step(engine, output, SMP_MAX_PDU, length);
}

static int random_value(struct hci_smp_initiator_s *engine,
                        const uint8_t value[16], uint8_t *output,
                        size_t *length)
{
  uint8_t encoded[17];
  size_t encoded_length;
  assert(!smp_encode_pairing_random(value, encoded, sizeof(encoded),
                                    &encoded_length));
  assert(!hci_smp_initiator_submit(engine, encoded, encoded_length));
  return hci_smp_initiator_step(engine, output, SMP_MAX_PDU, length);
}

static int dhkey_check(struct hci_smp_initiator_s *engine,
                       const uint8_t value[16], uint8_t *output,
                       size_t *length)
{
  uint8_t encoded[17];
  size_t encoded_length;
  assert(!smp_encode_dhkey_check(value, encoded, sizeof(encoded),
                                 &encoded_length));
  assert(!hci_smp_initiator_submit(engine, encoded, encoded_length));
  return hci_smp_initiator_step(engine, output, SMP_MAX_PDU, length);
}

static void peer_crypto(struct hci_smp_initiator_s *engine,
                        uint8_t mac_key[16], uint8_t ltk[16])
{
  uint8_t peer_big[64];
  uint8_t secret_big[32];
  uint8_t dhkey[32];
  struct rng_s rng = {0xabcdef0123456789u, 0};
  swap_public(peer_big, engine->local_public);
  assert(!hci_smp_p256_shared_secret(peer_big, peer_private, random_bytes,
                                     &rng, secret_big));
  reverse(dhkey, secret_big, 32);
  assert(!memcmp(dhkey, engine->dhkey, 32));
  assert(!hci_smp_f5(dhkey, engine->local_random, peer_random,
                     &local_address, &peer_address, mac_key, ltk));
}

static int peer_confirm_value(struct hci_smp_initiator_s *engine,
                              uint8_t confirm_value[16])
{
  return hci_smp_f4(peer_public, engine->local_public, peer_random, 0,
                    confirm_value);
}

static void just_works_full_and_derivations(void)
{
  struct rng_s rng = {0x123456789abcdef0u, 0};
  struct hci_smp_initiator_s engine;
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  begin(&engine, &rng, SMP_IO_NO_INPUT_OUTPUT,
        SMP_AUTH_BONDING | SMP_AUTH_SC, output, &length);
  assert(engine.state == HCI_SMP_INITIATOR_WAIT_RESPONSE);
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_WAIT && length == 0);
  assert(response(&engine, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 16,
                  output, &length) == HCI_SMP_INITIATOR_SEND_PDU);
  assert(length == 65 && output[0] == SMP_OP_PAIRING_PUBLIC_KEY &&
         engine.method == HCI_SMP_INITIATOR_METHOD_JUST_WORKS &&
         engine.state == HCI_SMP_INITIATOR_WAIT_PUBLIC_KEY);
  assert(public_key(&engine, peer_public, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
         output[0] == SMP_OP_PAIRING_CONFIRM &&
         engine.state == HCI_SMP_INITIATOR_WAIT_CONFIRM &&
         engine.local_private[0] == 0 && engine.local_private[31] == 0);
  uint8_t local_confirm[16];
  assert(!hci_smp_f4(engine.local_public, engine.peer_public,
                     engine.local_random, 0, local_confirm));
  assert(!memcmp(output + 1, local_confirm, sizeof(local_confirm)));

  uint8_t peer_confirm[16];
  assert(!peer_confirm_value(&engine, peer_confirm));
  assert(confirm(&engine, peer_confirm, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  assert(length == 17 && output[0] == SMP_OP_PAIRING_RANDOM &&
         !memcmp(output + 1, engine.local_random, 16) &&
         engine.state == HCI_SMP_INITIATOR_WAIT_RANDOM);

  uint8_t local_random[16];
  memcpy(local_random, engine.local_random, sizeof(local_random));
  assert(random_value(&engine, peer_random, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  assert(length == 17 && output[0] == SMP_OP_PAIRING_DHKEY_CHECK &&
         engine.state == HCI_SMP_INITIATOR_WAIT_DHKEY_CHECK);
  uint8_t mac[16];
  uint8_t ltk[16];
  peer_crypto(&engine, mac, ltk);
  assert(!memcmp(mac, engine.mac_key, 16) &&
         !memcmp(ltk, engine.ltk, 16));
  uint8_t local_io[3] =
    {SMP_IO_NO_INPUT_OUTPUT, 0, SMP_AUTH_BONDING | SMP_AUTH_SC};
  uint8_t expected_e[16];
  const uint8_t zero[16] = {0};
  assert(!hci_smp_f6(mac, local_random, peer_random, zero, local_io,
                     &local_address, &peer_address, expected_e));
  assert(!memcmp(output + 1, expected_e, 16));

  uint8_t peer_io[3] = {SMP_IO_NO_INPUT_OUTPUT, 0, SMP_AUTH_SC};
  uint8_t peer_e[16];
  assert(!hci_smp_f6(mac, peer_random, local_random, zero, peer_io,
                     &peer_address, &local_address, peer_e));
  assert(dhkey_check(&engine, peer_e, output, &length) ==
         HCI_SMP_INITIATOR_START_ENCRYPTION);
  assert(length == 0 && engine.state == HCI_SMP_INITIATOR_COMPLETE &&
         engine.encryption_key_size == 16 &&
         !memcmp(engine.ltk, ltk, 16) && engine.mac_key[0] == 0 &&
         engine.dhkey[0] == 0 && engine.local_random[0] == 0 &&
         engine.peer_random[0] == 0 && engine.peer_confirm[0] == 0);
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_WAIT && length == 0);
  assert(hci_smp_initiator_submit(&engine, output, 1) == -EINVAL);
  assert(!hci_smp_initiator_uninitialize(&engine) &&
         engine.identity == NULL && engine.ltk[0] == 0);
}

static void numeric_comparison_accept(void)
{
  struct rng_s rng = {0x0f0e0d0c0b0a0908u, 0};
  struct hci_smp_initiator_s engine;
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  begin(&engine, &rng, SMP_IO_DISPLAY_YES_NO, SMP_AUTH_MITM | SMP_AUTH_SC,
        output, &length);
  assert(response(&engine, SMP_IO_KEYBOARD_DISPLAY,
                  SMP_AUTH_MITM | SMP_AUTH_SC, 8, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  assert(engine.method == HCI_SMP_INITIATOR_METHOD_NUMERIC_COMPARISON &&
         engine.encryption_key_size == 8);
  assert(public_key(&engine, peer_public, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
         output[0] == SMP_OP_PAIRING_CONFIRM);
  uint8_t peer_confirm[16];
  assert(!peer_confirm_value(&engine, peer_confirm));
  assert(confirm(&engine, peer_confirm, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  assert(random_value(&engine, peer_random, output, &length) ==
         HCI_SMP_INITIATOR_CONFIRM_NUMERIC);
  assert(length == 0 && engine.state == HCI_SMP_INITIATOR_WAIT_NUMERIC &&
         engine.numeric_requested && !engine.numeric_decided);
  uint32_t expected_passkey;
  assert(!hci_smp_g2(engine.local_public, engine.peer_public,
                     engine.local_random, engine.peer_random,
                     &expected_passkey));
  assert(engine.numeric_passkey == expected_passkey);
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_WAIT);
  assert(hci_smp_initiator_numeric_confirm(&engine, true) == 0);
  assert(hci_smp_initiator_numeric_confirm(&engine, true) == -EBUSY);
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
         output[0] == SMP_OP_PAIRING_DHKEY_CHECK);

  uint8_t mac[16];
  uint8_t ltk[16];
  peer_crypto(&engine, mac, ltk);
  uint8_t peer_io[3] =
    {SMP_IO_KEYBOARD_DISPLAY, 0, SMP_AUTH_MITM | SMP_AUTH_SC};
  uint8_t peer_e[16];
  const uint8_t zero[16] = {0};
  assert(!hci_smp_f6(mac, peer_random, engine.local_random, zero, peer_io,
                     &peer_address, &local_address, peer_e));
  assert(dhkey_check(&engine, peer_e, output, &length) ==
         HCI_SMP_INITIATOR_START_ENCRYPTION);
  assert(engine.state == HCI_SMP_INITIATOR_COMPLETE &&
         engine.encryption_key_size == 8 && !memcmp(engine.ltk, ltk, 16));
  assert(!hci_smp_initiator_uninitialize(&engine));
}

static void numeric_rejection_and_peer_failure(void)
{
  struct rng_s rng = {0x1111222233334444u, 0};
  struct hci_smp_initiator_s engine;
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  begin(&engine, &rng, SMP_IO_DISPLAY_YES_NO, SMP_AUTH_MITM | SMP_AUTH_SC,
        output, &length);
  assert(response(&engine, SMP_IO_DISPLAY_YES_NO,
                  SMP_AUTH_MITM | SMP_AUTH_SC, 16, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  assert(public_key(&engine, peer_public, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
         output[0] == SMP_OP_PAIRING_CONFIRM);
  uint8_t peer_confirm[16];
  assert(!peer_confirm_value(&engine, peer_confirm));
  assert(confirm(&engine, peer_confirm, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  assert(random_value(&engine, peer_random, output, &length) ==
         HCI_SMP_INITIATOR_CONFIRM_NUMERIC);
  assert(hci_smp_initiator_numeric_confirm(&engine, false) == 0);
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && length == 2 &&
         output[0] == SMP_OP_PAIRING_FAILED &&
         output[1] == SMP_ERROR_NUMERIC_COMPARISON_FAILED &&
         engine.state == HCI_SMP_INITIATOR_FAILED &&
         engine.failure_reason == SMP_ERROR_NUMERIC_COMPARISON_FAILED &&
         engine.ltk[0] == 0);

  struct rng_s peer_rng = {0xabcdef0011223344u, 0};
  begin(&engine, &peer_rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, output,
        &length);
  const uint8_t failed[] = {SMP_OP_PAIRING_FAILED,
                            SMP_ERROR_REPEATED_ATTEMPTS};
  assert(!hci_smp_initiator_submit(&engine, failed, sizeof(failed)));
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && length == 0 &&
         engine.state == HCI_SMP_INITIATOR_FAILED &&
         engine.failure_reason == SMP_ERROR_REPEATED_ATTEMPTS);
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_WAIT);
  assert(!hci_smp_initiator_uninitialize(&engine));
}

static int response_failure(uint8_t io, uint8_t auth, uint8_t max_key,
                            uint8_t expected_reason)
{
  struct rng_s rng = {0x9876543210abcdefu, 0};
  struct hci_smp_initiator_s engine;
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  begin(&engine, &rng, SMP_IO_DISPLAY_YES_NO,
        SMP_AUTH_MITM | SMP_AUTH_SC, output, &length);
  int ret = response(&engine, io, auth, max_key, output, &length);
  if (ret != HCI_SMP_INITIATOR_FAILED_ACTION || length != 2 ||
      output[0] != SMP_OP_PAIRING_FAILED || output[1] != expected_reason ||
      engine.state != HCI_SMP_INITIATOR_FAILED)
    {
      return -1;
    }
  return 0;
}

static void response_and_peer_key_failures(void)
{
  assert(response_failure(SMP_IO_DISPLAY_YES_NO, 0, 16,
                          SMP_ERROR_AUTHENTICATION_REQUIREMENTS) == 0);
  struct rng_s rng = {0x1234u, 0};
  struct hci_smp_initiator_s engine;
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  begin(&engine, &rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, output, &length);
  uint8_t with_oob[] = {2, 3, 1, SMP_AUTH_SC, 16, 0, 0};
  assert(!hci_smp_initiator_submit(&engine, with_oob, sizeof(with_oob)));
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && output[1] ==
         SMP_ERROR_OOB_NOT_AVAILABLE);

  begin(&engine, &rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, output, &length);
  uint8_t with_keys[] = {2, 3, 0, SMP_AUTH_SC, 16, 1, 0};
  assert(!hci_smp_initiator_submit(&engine, with_keys, sizeof(with_keys)));
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && output[1] ==
         SMP_ERROR_PAIRING_NOT_SUPPORTED);

  assert(response_failure(SMP_IO_DISPLAY_ONLY,
                          SMP_AUTH_MITM | SMP_AUTH_SC, 16,
                          SMP_ERROR_PAIRING_NOT_SUPPORTED) == 0);
  assert(response_failure(SMP_IO_NO_INPUT_OUTPUT,
                          SMP_AUTH_MITM | SMP_AUTH_SC, 16,
                          SMP_ERROR_AUTHENTICATION_REQUIREMENTS) == 0);

  begin(&engine, &rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, output, &length);
  assert(response(&engine, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 16,
                  output, &length) == HCI_SMP_INITIATOR_SEND_PDU);
  uint8_t invalid_public[64];
  memcpy(invalid_public, peer_public, sizeof(invalid_public));
  invalid_public[63] ^= 1;
  assert(public_key(&engine, invalid_public, output, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && length == 2 &&
         output[1] == SMP_ERROR_INVALID_PARAMETERS &&
         engine.state == HCI_SMP_INITIATOR_FAILED);
}

static void key_distribution_negotiation(void)
{
  struct rng_s rng = {0x1020304050607080u, 0};
  struct hci_smp_initiator_s engine;
  struct hci_smp_initiator_config_s config =
    make_config(&rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC);
  config.responder_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  memset(&engine, 0, sizeof(engine));
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(!hci_smp_initiator_start(&engine, output, SMP_MAX_PDU, &length));
  assert(length == 7 && output[0] == SMP_OP_PAIRING_REQUEST &&
         output[5] == 0 &&
         output[6] == (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY));
  struct smp_pairing_s pairing =
    {SMP_IO_NO_INPUT_OUTPUT, 0, SMP_AUTH_SC, 16, 0, SMP_DIST_IDENTITY_KEY};
  uint8_t encoded[16];
  size_t encoded_length;
  assert(!smp_encode_pairing(SMP_OP_PAIRING_RESPONSE, &pairing, encoded,
                             sizeof(encoded), &encoded_length));
  assert(!hci_smp_initiator_submit(&engine, encoded, encoded_length));
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU &&
         engine.peer_pairing.responder_key_distribution ==
           SMP_DIST_IDENTITY_KEY);
  assert(!hci_smp_initiator_uninitialize(&engine));

  const uint8_t invalid_responses[] =
    {SMP_DIST_ENCRYPTION_KEY, SMP_DIST_SIGNING_KEY};
  for (unsigned int i = 0; i < 2; i++)
    {
      config.responder_key_distribution = i == 0 ?
        (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY) :
        SMP_DIST_IDENTITY_KEY;
      pairing.responder_key_distribution = invalid_responses[i];
      assert(!smp_encode_pairing(SMP_OP_PAIRING_RESPONSE, &pairing, encoded,
                                 sizeof(encoded), &encoded_length));
      memset(&engine, 0, sizeof(engine));
      assert(!hci_smp_initiator_initialize(&engine, &config));
      assert(!hci_smp_initiator_start(&engine, output, SMP_MAX_PDU,
                                      &length));
      assert(!hci_smp_initiator_submit(&engine, encoded, encoded_length));
      assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
             HCI_SMP_INITIATOR_FAILED_ACTION && length == 2 &&
             output[1] == SMP_ERROR_PAIRING_NOT_SUPPORTED);
      assert(!hci_smp_initiator_uninitialize(&engine));
    }

  const uint8_t local_irk[16] = {1, 2, 3};
  const uint8_t local_csrk[16] = {4, 5, 6};
  config.responder_key_distribution = SMP_DIST_IDENTITY_KEY;
  config.initiator_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  config.local_irk = local_irk;
  config.local_csrk = local_csrk;
  pairing.initiator_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  pairing.responder_key_distribution = SMP_DIST_IDENTITY_KEY;
  assert(!smp_encode_pairing(SMP_OP_PAIRING_RESPONSE, &pairing, encoded,
                             sizeof(encoded), &encoded_length));
  memset(&engine, 0, sizeof(engine));
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(!hci_smp_initiator_start(&engine, output, SMP_MAX_PDU, &length) &&
         output[5] == (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY));
  assert(!hci_smp_initiator_submit(&engine, encoded, encoded_length));
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU &&
         engine.peer_pairing.initiator_key_distribution ==
           (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY) &&
         engine.peer_pairing.responder_key_distribution ==
           SMP_DIST_IDENTITY_KEY);
  assert(!hci_smp_initiator_uninitialize(&engine));
}

static void passkey_round_random(uint8_t round, uint8_t value[16])
{
  for (unsigned int i = 0; i < 16; i++)
    {
      value[i] = (uint8_t)(0x30u + round * 11u + i * 3u);
    }
}

static void passkey_exchange(bool display)
{
  struct rng_s rng = {display ? 0x13579bdf2468ace0u :
                               0x2468ace013579bdfu, 0};
  struct hci_smp_initiator_s engine;
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  uint8_t local_io_value = display ? SMP_IO_DISPLAY_ONLY : SMP_IO_KEYBOARD_ONLY;
  uint8_t peer_io_value = display ? SMP_IO_KEYBOARD_ONLY :
                                    SMP_IO_DISPLAY_YES_NO;
  uint8_t auth = SMP_AUTH_MITM | SMP_AUTH_SC | SMP_AUTH_BONDING;
  struct hci_smp_initiator_config_s config =
    make_config(&rng, local_io_value, auth);
  config.passkey_available = !display;
  config.passkey = display ? 0 : 123456u;
  memset(&engine, 0, sizeof(engine));
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(!hci_smp_initiator_start(&engine, output, SMP_MAX_PDU, &length));
  uint32_t expected_generated = 0;
  if (display)
    {
      struct rng_s clone = rng;
      uint8_t bytes[4];
      assert(!random_bytes(&clone, bytes, sizeof(bytes)));
      uint32_t raw = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
      expected_generated = raw % 1000000u;
    }
  assert(response(&engine, peer_io_value, auth, 16, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 65 &&
         engine.method == (display ?
           HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY :
           HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY) &&
         engine.passkey <= 999999u &&
         (display ? engine.passkey == expected_generated :
                    engine.passkey == 123456u));
  uint32_t passkey = engine.passkey;
  assert(public_key(&engine, peer_public, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
         output[0] == SMP_OP_PAIRING_CONFIRM &&
         engine.state == HCI_SMP_INITIATOR_WAIT_CONFIRM &&
         engine.passkey_round == 0 &&
         engine.local_private[0] == 0 && engine.local_private[31] == 0);

  uint8_t last_local[16];
  uint8_t last_peer[16];
  for (uint8_t round = 0; round < 20; round++)
    {
      uint8_t z = (uint8_t)(0x80u | ((passkey >> round) & 1u));
      assert(engine.passkey_round == round);
      if (round != 0)
        {
          assert(memcmp(engine.local_random, last_local, 16) != 0);
        }
      uint8_t expected_confirm[16];
      assert(!hci_smp_f4(engine.local_public, engine.peer_public,
                         engine.local_random, z, expected_confirm));
      assert(!memcmp(output + 1, expected_confirm, 16));
      memcpy(last_local, engine.local_random, sizeof(last_local));

      uint8_t round_random[16];
      passkey_round_random(round, round_random);
      uint8_t peer_confirm[16];
      assert(!hci_smp_f4(engine.peer_public, engine.local_public,
                         round_random, z, peer_confirm));
      assert(confirm(&engine, peer_confirm, output, &length) ==
             HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
             output[0] == SMP_OP_PAIRING_RANDOM &&
             !memcmp(output + 1, last_local, 16) &&
             engine.state == HCI_SMP_INITIATOR_WAIT_RANDOM);
      int action = random_value(&engine, round_random, output, &length);
      memcpy(last_peer, round_random, sizeof(last_peer));
      if (round < 19u)
        {
          assert(action == HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
                 output[0] == SMP_OP_PAIRING_CONFIRM &&
                 engine.state == HCI_SMP_INITIATOR_WAIT_CONFIRM);
        }
      else
        {
          assert(action == HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
                 output[0] == SMP_OP_PAIRING_DHKEY_CHECK &&
                 engine.state == HCI_SMP_INITIATOR_WAIT_DHKEY_CHECK);
        }
    }

  uint8_t mac[16];
  uint8_t ltk[16];
  assert(!hci_smp_f5(engine.dhkey, last_local, last_peer, &local_address,
                     &peer_address, mac, ltk));
  assert(!memcmp(mac, engine.mac_key, 16) &&
         !memcmp(ltk, engine.ltk, 16));
  uint8_t r[16] = {0};
  r[0] = (uint8_t)passkey;
  r[1] = (uint8_t)(passkey >> 8);
  r[2] = (uint8_t)(passkey >> 16);
  r[3] = (uint8_t)(passkey >> 24);
  uint8_t local_io[3] = {local_io_value, 0, auth};
  uint8_t expected_local[16];
  assert(!hci_smp_f6(mac, last_local, last_peer, r, local_io,
                     &local_address, &peer_address, expected_local));
  assert(!memcmp(output + 1, expected_local, 16));
  uint8_t peer_io[3] = {peer_io_value, 0, auth};
  uint8_t expected_peer[16];
  assert(!hci_smp_f6(mac, last_peer, last_local, r, peer_io,
                     &peer_address, &local_address, expected_peer));
  assert(dhkey_check(&engine, expected_peer, output, &length) ==
         HCI_SMP_INITIATOR_START_ENCRYPTION &&
         engine.state == HCI_SMP_INITIATOR_COMPLETE && length == 0 &&
         engine.passkey == 0 && engine.passkey_round == 0 &&
         !memcmp(engine.ltk, ltk, 16));
  assert(!hci_smp_initiator_uninitialize(&engine));
}

static void passkey_selection_and_failures(void)
{
  struct hci_smp_initiator_s engine;
  struct rng_s rng = {0xabcdef1234567890u, 0};
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  struct selection_s
  {
    uint8_t local, peer, method;
    bool passkey_available;
  };
  const struct selection_s cases[] =
    {
      {SMP_IO_KEYBOARD_DISPLAY, SMP_IO_KEYBOARD_ONLY,
       HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY, false},
      {SMP_IO_DISPLAY_ONLY, SMP_IO_KEYBOARD_DISPLAY,
       HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY, false},
      {SMP_IO_KEYBOARD_ONLY, SMP_IO_DISPLAY_ONLY,
       HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY, true},
      {SMP_IO_KEYBOARD_ONLY, SMP_IO_KEYBOARD_DISPLAY,
       HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY, true},
      {SMP_IO_KEYBOARD_DISPLAY, SMP_IO_DISPLAY_ONLY,
       HCI_SMP_INITIATOR_METHOD_PASSKEY_ENTRY, true},
    };
  for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
      struct hci_smp_initiator_config_s config =
        make_config(&rng, cases[i].local, SMP_AUTH_MITM | SMP_AUTH_SC);
      config.passkey_available = cases[i].passkey_available;
      config.passkey = 999999u;
      memset(&engine, 0, sizeof(engine));
      assert(!hci_smp_initiator_initialize(&engine, &config));
      assert(!hci_smp_initiator_start(&engine, output, SMP_MAX_PDU,
                                      &length));
      assert(response(&engine, cases[i].peer,
                      SMP_AUTH_MITM | SMP_AUTH_SC, 16, output, &length) ==
             HCI_SMP_INITIATOR_SEND_PDU &&
             engine.method == cases[i].method &&
             engine.passkey <= 999999u);
      assert(!hci_smp_initiator_uninitialize(&engine));
    }

  struct reject_rng_s reject_rng = {0x1234567890abcdefu, 0};
  struct hci_smp_initiator_config_s config =
    make_config(&rng, SMP_IO_DISPLAY_ONLY, SMP_AUTH_MITM | SMP_AUTH_SC);
  config.rng = reject_first_passkey_random;
  config.rng_argument = &reject_rng;
  memset(&engine, 0, sizeof(engine));
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(!hci_smp_initiator_start(&engine, output, SMP_MAX_PDU, &length));
  assert(response(&engine, SMP_IO_KEYBOARD_ONLY,
                  SMP_AUTH_MITM | SMP_AUTH_SC, 16, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU &&
         engine.method == HCI_SMP_INITIATOR_METHOD_PASSKEY_DISPLAY &&
         reject_rng.short_calls == 2u && engine.passkey <= 999999u);
  assert(!hci_smp_initiator_uninitialize(&engine));

  config =
    make_config(&rng, SMP_IO_KEYBOARD_ONLY, SMP_AUTH_MITM | SMP_AUTH_SC);
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(!hci_smp_initiator_start(&engine, output, SMP_MAX_PDU, &length));
  assert(response(&engine, SMP_IO_DISPLAY_YES_NO,
                  SMP_AUTH_MITM | SMP_AUTH_SC, 16, output, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && length == 2 &&
         output[1] == SMP_ERROR_PAIRING_NOT_SUPPORTED);
  assert(!hci_smp_initiator_uninitialize(&engine));

  config.passkey_available = true;
  config.passkey = 654321u;
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(!hci_smp_initiator_start(&engine, output, SMP_MAX_PDU, &length));
  assert(response(&engine, SMP_IO_DISPLAY_YES_NO,
                  SMP_AUTH_MITM | SMP_AUTH_SC, 16, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  config.passkey = 1000000u;
  memset(&engine, 0, sizeof(engine));
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.passkey = 999999u;
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(!hci_smp_initiator_start(&engine, output, SMP_MAX_PDU, &length));
  assert(response(&engine, SMP_IO_DISPLAY_YES_NO,
                  SMP_AUTH_MITM | SMP_AUTH_SC, 16, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  assert(public_key(&engine, peer_public, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 17);
  uint32_t passkey = engine.passkey;
  uint8_t z = (uint8_t)(0x80u | (passkey & 1u));
  uint8_t peer_random_value[16];
  passkey_round_random(0, peer_random_value);
  uint8_t peer_confirm[16];
  assert(!hci_smp_f4(peer_public, engine.local_public, peer_random_value, z,
                     peer_confirm));
  assert(confirm(&engine, peer_confirm, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU &&
         engine.state == HCI_SMP_INITIATOR_WAIT_RANDOM);
  peer_random_value[0] ^= 1u;
  assert(random_value(&engine, peer_random_value, output, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && length == 2 &&
         output[1] == SMP_ERROR_CONFIRM_VALUE_FAILED &&
         engine.state == HCI_SMP_INITIATOR_FAILED &&
         engine.ltk[0] == 0 && engine.passkey == 0 &&
         engine.passkey_round == 0);
  assert(!hci_smp_initiator_uninitialize(&engine));
}

static void confirm_and_dhkey_tampering(void)
{
  struct rng_s rng = {0xfaceb00c12345678u, 0};
  struct hci_smp_initiator_s engine;
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  begin(&engine, &rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, output, &length);
  assert(response(&engine, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 16,
                  output, &length) == HCI_SMP_INITIATOR_SEND_PDU);
  assert(public_key(&engine, peer_public, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
         output[0] == SMP_OP_PAIRING_CONFIRM);
  uint8_t peer_confirm[16];
  assert(!peer_confirm_value(&engine, peer_confirm));
  peer_confirm[0] ^= 1;
  assert(confirm(&engine, peer_confirm, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  assert(random_value(&engine, peer_random, output, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && length == 2 &&
         output[1] == SMP_ERROR_CONFIRM_VALUE_FAILED);

  struct rng_s rng2 = {0xcafebabedeadbeefu, 0};
  begin(&engine, &rng2, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, output, &length);
  assert(response(&engine, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 16,
                  output, &length) == HCI_SMP_INITIATOR_SEND_PDU);
  assert(public_key(&engine, peer_public, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
         output[0] == SMP_OP_PAIRING_CONFIRM);
  assert(!peer_confirm_value(&engine, peer_confirm));
  assert(confirm(&engine, peer_confirm, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  assert(random_value(&engine, peer_random, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  const uint8_t bad_check[16] = {0};
  assert(dhkey_check(&engine, bad_check, output, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && length == 2 &&
         output[1] == SMP_ERROR_DHKEY_CHECK_FAILED &&
         engine.state == HCI_SMP_INITIATOR_FAILED && engine.ltk[0] == 0);
}

static void validation_rng_and_capacity(void)
{
  struct rng_s rng = {1, 0};
  struct hci_smp_initiator_s engine;
  memset(&engine, 0, sizeof(engine));
  struct hci_smp_initiator_config_s config =
    make_config(&rng, SMP_IO_DISPLAY_YES_NO, SMP_AUTH_SC | SMP_AUTH_MITM);
  assert(hci_smp_initiator_initialize(NULL, &config) == -EINVAL);
  assert(hci_smp_initiator_initialize(&engine, NULL) == -EINVAL);
  config.rng = NULL;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.rng = random_bytes;
  config.auth_req = SMP_AUTH_MITM;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.auth_req = SMP_AUTH_SC | 0x40;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.auth_req = SMP_AUTH_SC | 0x02;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.auth_req = SMP_AUTH_SC;
  config.io_capability = SMP_IO_NO_INPUT_OUTPUT;
  config.auth_req = SMP_AUTH_MITM | SMP_AUTH_SC;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.io_capability = SMP_IO_DISPLAY_YES_NO;
  config.auth_req = SMP_AUTH_MITM | SMP_AUTH_SC;
  config.peer_address.type = 4;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.peer_address.type = 1;
  config.responder_key_distribution = SMP_DIST_ENCRYPTION_KEY;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.responder_key_distribution = 0;
  uint8_t local_key[16] = {1};
  config.initiator_key_distribution = SMP_DIST_ENCRYPTION_KEY;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.initiator_key_distribution = SMP_DIST_IDENTITY_KEY;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.local_irk = local_key;
  config.local_address.type = 2;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.local_address.type = 0;
  config.initiator_key_distribution = SMP_DIST_SIGNING_KEY;
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  config.local_csrk = local_key;
  config.initiator_key_distribution = 0;
  config.local_irk = NULL;
  config.local_csrk = NULL;
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(hci_smp_initiator_initialize(&engine, &config) == -EINVAL);
  uint8_t output[SMP_MAX_PDU];
  size_t length = 77;
  assert(hci_smp_initiator_start(&engine, output, 6, &length) == -ENOSPC &&
         length == 77 && engine.state == HCI_SMP_INITIATOR_IDLE);
  assert(hci_smp_initiator_start(&engine, output, 7, &length) == 0);
  assert(hci_smp_initiator_start(&engine, output, 7, &length) == -EBUSY);
  assert(hci_smp_initiator_submit(&engine, NULL, 1) == -EINVAL);
  assert(hci_smp_initiator_submit(&engine, output, 0) == -EPROTO);
  uint8_t response_pdu[] =
    {2, SMP_IO_DISPLAY_YES_NO, 0, SMP_AUTH_MITM | SMP_AUTH_SC, 16, 0, 0};
  assert(!hci_smp_initiator_submit(&engine, response_pdu,
                                   sizeof(response_pdu)));
  assert(hci_smp_initiator_submit(&engine, response_pdu,
                                  sizeof(response_pdu)) == -EBUSY);
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU - 1, &length) ==
         -ENOSPC && engine.input_pending);
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);

  rng.failure = -EACCES;
  struct rng_s fail_rng = {9, -EACCES};
  config.rng_argument = &fail_rng;
  memset(&engine, 0, sizeof(engine));
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(hci_smp_initiator_start(&engine, output, SMP_MAX_PDU, &length) ==
         -EACCES && engine.state == HCI_SMP_INITIATOR_IDLE &&
         engine.local_private[0] == 0);

  struct fail_second_rng_s second_rng = {0x12345678abcdef01u, 0};
  config.rng = fail_second_random;
  config.rng_argument = &second_rng;
  memset(&engine, 0, sizeof(engine));
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(hci_smp_initiator_start(&engine, output, SMP_MAX_PDU, &length) ==
         -EACCES && second_rng.calls == 2 &&
         engine.state == HCI_SMP_INITIATOR_IDLE &&
         engine.local_private[0] == 0 && engine.local_random[0] == 0);
  config.rng = random_bytes;
  config.auth_req = SMP_AUTH_SC;

  struct rng_s step_rng = {0x55aa55aa12345678u, 0};
  config.rng_argument = &step_rng;
  memset(&engine, 0, sizeof(engine));
  assert(!hci_smp_initiator_initialize(&engine, &config));
  assert(!hci_smp_initiator_start(&engine, output, SMP_MAX_PDU, &length));
  assert(response(&engine, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 16,
                  output, &length) == HCI_SMP_INITIATOR_SEND_PDU);
  step_rng.failure = -EIO;
  assert(public_key(&engine, peer_public, output, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && length == 2 &&
         output[1] == SMP_ERROR_UNSPECIFIED_REASON);
  assert(!hci_smp_initiator_uninitialize(&engine) &&
         engine.identity == NULL && engine.local_public[0] == 0);
  assert(hci_smp_initiator_uninitialize(&engine) == -ENODEV);
  assert(hci_smp_initiator_step(NULL, output, SMP_MAX_PDU, &length) ==
         -ENODEV);
}

static void wrong_command_and_malformed(void)
{
  struct rng_s rng = {0x777788889999aaaau, 0};
  struct hci_smp_initiator_s engine;
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  begin(&engine, &rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, output, &length);
  const uint8_t wrong[] = {SMP_OP_SECURITY_REQUEST, SMP_AUTH_SC};
  assert(!hci_smp_initiator_submit(&engine, wrong, sizeof(wrong)));
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION && length == 2 &&
         output[0] == SMP_OP_PAIRING_FAILED &&
         output[1] == SMP_ERROR_COMMAND_NOT_SUPPORTED);

  begin(&engine, &rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, output, &length);
  const uint8_t short_response[] = {SMP_OP_PAIRING_RESPONSE, 3, 0};
  assert(!hci_smp_initiator_submit(&engine, short_response,
                                   sizeof(short_response)));
  assert(hci_smp_initiator_step(&engine, output, SMP_MAX_PDU, &length) ==
         HCI_SMP_INITIATOR_FAILED_ACTION &&
         output[1] == SMP_ERROR_INVALID_PARAMETERS);
  assert(!hci_smp_initiator_uninitialize(&engine));
}

int main(void)
{
  setup_peer_public();
  just_works_full_and_derivations();
  numeric_comparison_accept();
  numeric_rejection_and_peer_failure();
  response_and_peer_key_failures();
  key_distribution_negotiation();
  passkey_exchange(true);
  passkey_exchange(false);
  passkey_selection_and_failures();
  confirm_and_dhkey_tampering();
  validation_rng_and_capacity();
  wrong_command_and_malformed();
  puts("SMP initiator tests passed.");
  return 0;
}
