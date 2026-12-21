/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/smp_initiator.h"
#include "drivers/bluetooth/smp_responder.h"

struct rng_s
{
  uint64_t state;
  int failure;
  unsigned int calls;
};

static int random_bytes(void *argument, uint8_t *output, size_t length)
{
  struct rng_s *rng = argument;
  rng->calls++;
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

static uint32_t predicted_passkey(const struct rng_s *source)
{
  struct rng_s rng = *source;
  for (unsigned int attempt = 0; attempt < 16; attempt++)
    {
      uint8_t bytes[4];
      assert(random_bytes(&rng, bytes, sizeof(bytes)) == 0);
      uint32_t raw = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
      if (raw < 4294000000u)
        {
          return raw % 1000000u;
        }
    }
  assert(0);
  return 0;
}

static const struct hci_smp_address_s initiator_address =
  {0, {1, 2, 3, 4, 5, 6}};
static const struct hci_smp_address_s responder_address =
  {1, {6, 5, 4, 3, 2, 1}};

struct pair_s
{
  struct rng_s initiator_rng;
  struct rng_s responder_rng;
  struct hci_smp_initiator_s initiator;
  struct hci_smp_responder_s responder;
};

static struct hci_smp_initiator_config_s initiator_config(
  struct rng_s *rng, uint8_t io, uint8_t auth, uint8_t distribution,
  bool passkey_available, uint32_t passkey)
{
  struct hci_smp_initiator_config_s config =
    {initiator_address, responder_address, io, auth, distribution,
     random_bytes, rng, passkey_available, passkey, 0, NULL, NULL};
  return config;
}

static struct hci_smp_responder_config_s responder_config(
  struct rng_s *rng, uint8_t io, uint8_t auth, uint8_t distribution,
  bool passkey_available, uint32_t passkey)
{
  struct hci_smp_responder_config_s config =
    {responder_address, initiator_address, io, auth, distribution,
     random_bytes, rng, passkey_available, passkey, 0, NULL, NULL};
  return config;
}

static void reset_pair(struct pair_s *pair, uint64_t initiator_seed,
                       uint64_t responder_seed)
{
  memset(pair, 0, sizeof(*pair));
  pair->initiator_rng.state = initiator_seed;
  pair->responder_rng.state = responder_seed;
}

static void initiator_begin(struct pair_s *pair, uint8_t io, uint8_t auth,
                            uint8_t distribution, bool passkey_available,
                            uint32_t passkey, uint8_t request[SMP_MAX_PDU],
                            size_t *request_length)
{
  struct hci_smp_initiator_config_s config = initiator_config(
    &pair->initiator_rng, io, auth, distribution,
    passkey_available, passkey);
  assert(!hci_smp_initiator_initialize(&pair->initiator, &config));
  assert(!hci_smp_initiator_start(&pair->initiator, request, SMP_MAX_PDU,
                                  request_length));
  assert(*request_length == 7 && request[0] == SMP_OP_PAIRING_REQUEST);
}

static void responder_begin(struct pair_s *pair, uint8_t io, uint8_t auth,
                            uint8_t distribution, bool passkey_available,
                            uint32_t passkey)
{
  struct hci_smp_responder_config_s config = responder_config(
    &pair->responder_rng, io, auth, distribution,
    passkey_available, passkey);
  assert(!hci_smp_responder_initialize(&pair->responder, &config));
  assert(!hci_smp_responder_start(&pair->responder));
}

static int responder_input(struct hci_smp_responder_s *responder,
                           const uint8_t *input, size_t input_length,
                           uint8_t output[SMP_MAX_PDU], size_t *output_length)
{
  assert(!hci_smp_responder_submit(responder, input, input_length));
  return hci_smp_responder_step(responder, output, SMP_MAX_PDU,
                                output_length);
}

static int initiator_input(struct hci_smp_initiator_s *initiator,
                           const uint8_t *input, size_t input_length,
                           uint8_t output[SMP_MAX_PDU], size_t *output_length)
{
  assert(!hci_smp_initiator_submit(initiator, input, input_length));
  return hci_smp_initiator_step(initiator, output, SMP_MAX_PDU,
                                output_length);
}

static void reach_initial_confirm(
  struct pair_s *pair, const uint8_t request[SMP_MAX_PDU],
  size_t request_length, uint8_t confirm[SMP_MAX_PDU],
  size_t *confirm_length)
{
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  assert(responder_input(&pair->responder, request, request_length,
                         output, &length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(length == 7 && output[0] == SMP_OP_PAIRING_RESPONSE);
  assert(initiator_input(&pair->initiator, output, length, confirm,
                         confirm_length) == HCI_SMP_INITIATOR_SEND_PDU);
  assert(*confirm_length == 65 && confirm[0] == SMP_OP_PAIRING_PUBLIC_KEY);
  assert(responder_input(&pair->responder, confirm, *confirm_length,
                         output, &length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(length == 65 && output[0] == SMP_OP_PAIRING_PUBLIC_KEY &&
         pair->responder.local_private[0] == 0 &&
         pair->responder.local_private[31] == 0);
  assert(initiator_input(&pair->initiator, output, length, confirm,
                         confirm_length) == HCI_SMP_INITIATOR_SEND_PDU);
  assert(*confirm_length == 17 && confirm[0] == SMP_OP_PAIRING_CONFIRM);
}

static void finish_pair(
  struct pair_s *pair, const uint8_t initiator_check[SMP_MAX_PDU],
  size_t check_length)
{
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  assert(responder_input(&pair->responder, initiator_check, check_length,
                         output, &length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(length == 17 && output[0] == SMP_OP_PAIRING_DHKEY_CHECK &&
         pair->responder.state == HCI_SMP_RESPONDER_COMPLETE);
  assert(pair->responder.local_private[0] == 0 &&
         pair->responder.local_random[0] == 0 &&
         pair->responder.peer_random[0] == 0 &&
         pair->responder.peer_confirm[0] == 0 &&
         pair->responder.dhkey[0] == 0 &&
         pair->responder.mac_key[0] == 0 && pair->responder.passkey == 0);
  assert(initiator_input(&pair->initiator, output, length, output,
                         &length) == HCI_SMP_INITIATOR_START_ENCRYPTION);
  assert(length == 0 && pair->initiator.state == HCI_SMP_INITIATOR_COMPLETE &&
         pair->initiator.encryption_key_size ==
           pair->responder.encryption_key_size &&
         !memcmp(pair->initiator.ltk, pair->responder.ltk, 16) &&
         pair->responder.ltk[0] != 0);
  assert(hci_smp_responder_step(&pair->responder, output, SMP_MAX_PDU,
                                &length) == HCI_SMP_RESPONDER_WAIT &&
         length == 0);
}

static void just_works_end_to_end(void)
{
  struct pair_s pair;
  uint8_t request[SMP_MAX_PDU], confirm[SMP_MAX_PDU];
  size_t request_length, confirm_length;
  reset_pair(&pair, 0x123456789abcdef0u, 0x0fedcba987654321u);
  initiator_begin(&pair, SMP_IO_NO_INPUT_OUTPUT,
                  SMP_AUTH_BONDING | SMP_AUTH_SC, 0, false, 0,
                  request, &request_length);
  responder_begin(&pair, SMP_IO_NO_INPUT_OUTPUT,
                  SMP_AUTH_BONDING | SMP_AUTH_SC, 0, false, 0);
  reach_initial_confirm(&pair, request, request_length, confirm,
                        &confirm_length);
  assert(pair.responder.method == HCI_SMP_RESPONDER_METHOD_JUST_WORKS &&
         pair.initiator.method == HCI_SMP_INITIATOR_METHOD_JUST_WORKS);

  uint8_t output[SMP_MAX_PDU];
  size_t length;
  assert(responder_input(&pair.responder, confirm, confirm_length,
                         output, &length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(length == 17 && output[0] == SMP_OP_PAIRING_CONFIRM);
  assert(initiator_input(&pair.initiator, output, length, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
         output[0] == SMP_OP_PAIRING_RANDOM &&
         !memcmp(output + 1, pair.initiator.local_random, 16));
  assert(responder_input(&pair.responder, output, length, output, &length) ==
         HCI_SMP_RESPONDER_SEND_PDU && length == 17 &&
         output[0] == SMP_OP_PAIRING_RANDOM &&
         !memcmp(output + 1, pair.responder.local_random, 16) &&
         pair.responder.state == HCI_SMP_RESPONDER_WAIT_DHKEY_CHECK);
  assert(initiator_input(&pair.initiator, output, length, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 17 &&
         output[0] == SMP_OP_PAIRING_DHKEY_CHECK);
  finish_pair(&pair, output, length);
  assert(!hci_smp_initiator_uninitialize(&pair.initiator));
  assert(!hci_smp_responder_uninitialize(&pair.responder) &&
         pair.responder.ltk[0] == 0 && pair.responder.identity == NULL);
}

static void reach_numeric_prompts(struct pair_s *pair, uint8_t output[65],
                                  size_t *length)
{
  uint8_t request[65];
  size_t request_length;
  initiator_begin(pair, SMP_IO_DISPLAY_YES_NO,
                  SMP_AUTH_MITM | SMP_AUTH_SC, 0, false, 0,
                  request, &request_length);
  responder_begin(pair, SMP_IO_DISPLAY_YES_NO,
                  SMP_AUTH_MITM | SMP_AUTH_SC, 0, false, 0);
  reach_initial_confirm(pair, request, request_length, output, length);
  assert(responder_input(&pair->responder, output, *length, output,
                         length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(initiator_input(&pair->initiator, output, *length, output,
                         length) == HCI_SMP_INITIATOR_SEND_PDU);
  assert(responder_input(&pair->responder, output, *length, output,
                         length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(pair->responder.state == HCI_SMP_RESPONDER_WAIT_NUMERIC);
  assert(hci_smp_responder_numeric_confirm(&pair->responder, true) == -EBUSY);
  assert(initiator_input(&pair->initiator, output, *length, output,
                         length) == HCI_SMP_INITIATOR_CONFIRM_NUMERIC);
  assert(hci_smp_responder_step(&pair->responder, output, SMP_MAX_PDU,
                                length) == HCI_SMP_RESPONDER_CONFIRM_NUMERIC &&
         pair->responder.numeric_passkey ==
           pair->initiator.numeric_passkey);
}

static void numeric_accept_and_reject(void)
{
  struct pair_s pair;
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  reset_pair(&pair, 0x1111222233334444u, 0xaaaabbbbccccddddU);
  reach_numeric_prompts(&pair, output, &length);
  assert(hci_smp_initiator_numeric_confirm(&pair.initiator, true) == 0);
  assert(hci_smp_responder_numeric_confirm(&pair.responder, true) == 0);
  assert(hci_smp_responder_numeric_confirm(&pair.responder, false) == -EBUSY);
  assert(hci_smp_initiator_step(&pair.initiator, output, SMP_MAX_PDU,
                                &length) == HCI_SMP_INITIATOR_SEND_PDU);
  uint8_t responder_output[SMP_MAX_PDU];
  size_t responder_length;
  assert(hci_smp_responder_step(&pair.responder, responder_output,
                                SMP_MAX_PDU, &responder_length) ==
         HCI_SMP_RESPONDER_WAIT && responder_length == 0 &&
         pair.responder.state == HCI_SMP_RESPONDER_WAIT_DHKEY_CHECK);
  finish_pair(&pair, output, length);
  assert(!hci_smp_initiator_uninitialize(&pair.initiator));
  assert(!hci_smp_responder_uninitialize(&pair.responder));

  reset_pair(&pair, 0x5555666677778888u, 0x99990000aaaabbbbU);
  reach_numeric_prompts(&pair, output, &length);
  assert(hci_smp_initiator_numeric_confirm(&pair.initiator, false) == 0);
  assert(hci_smp_responder_numeric_confirm(&pair.responder, false) == 0);
  assert(hci_smp_responder_step(&pair.responder, output, SMP_MAX_PDU,
                                &length) == HCI_SMP_RESPONDER_FAILED_ACTION);
  assert(length == 2 && output[0] == SMP_OP_PAIRING_FAILED &&
         output[1] == SMP_ERROR_NUMERIC_COMPARISON_FAILED &&
         pair.responder.state == HCI_SMP_RESPONDER_FAILED &&
         pair.responder.ltk[0] == 0);
  assert(hci_smp_initiator_step(&pair.initiator, output, SMP_MAX_PDU,
                                &length) == HCI_SMP_INITIATOR_FAILED_ACTION &&
         output[1] == SMP_ERROR_NUMERIC_COMPARISON_FAILED);
  assert(!hci_smp_initiator_uninitialize(&pair.initiator));
  assert(!hci_smp_responder_uninitialize(&pair.responder));
}

static void passkey_end_to_end(bool responder_displays)
{
  struct pair_s pair;
  uint8_t request[SMP_MAX_PDU], confirm[SMP_MAX_PDU];
  size_t request_length, confirm_length;
  reset_pair(&pair, 0x1020304050607080u, 0x8070605040302010u);
  if (responder_displays)
    {
      responder_begin(&pair, SMP_IO_DISPLAY_ONLY,
                      SMP_AUTH_MITM | SMP_AUTH_SC, 0, false, 0);
      uint32_t passkey = predicted_passkey(&pair.responder_rng);
      initiator_begin(&pair, SMP_IO_KEYBOARD_ONLY,
                      SMP_AUTH_MITM | SMP_AUTH_SC, 0, true, passkey,
                      request, &request_length);
    }
  else
    {
      initiator_begin(&pair, SMP_IO_DISPLAY_ONLY,
                      SMP_AUTH_MITM | SMP_AUTH_SC, 0, false, 0,
                      request, &request_length);
      uint32_t passkey = predicted_passkey(&pair.initiator_rng);
      responder_begin(&pair, SMP_IO_KEYBOARD_ONLY,
                      SMP_AUTH_MITM | SMP_AUTH_SC, 0, true, passkey);
    }
  reach_initial_confirm(&pair, request, request_length, confirm,
                        &confirm_length);
  assert(pair.responder.passkey == pair.initiator.passkey);

  uint8_t output[SMP_MAX_PDU];
  size_t length;
  uint8_t previous_random[16];
  bool have_previous = false;
  for (uint8_t round = 0; round < 20; round++)
    {
      assert(pair.responder.passkey_round == round &&
             pair.initiator.passkey_round == round &&
             confirm[0] == SMP_OP_PAIRING_CONFIRM);
      uint8_t z = (uint8_t)(0x80u |
        ((pair.responder.passkey >> round) & 1u));
      uint8_t expected[16];
      assert(!hci_smp_f4(pair.initiator.local_public,
                         pair.initiator.peer_public,
                         pair.initiator.local_random, z, expected));
      assert(!memcmp(confirm + 1, expected, 16));
      assert(responder_input(&pair.responder, confirm, confirm_length,
                             output, &length) == HCI_SMP_RESPONDER_SEND_PDU);
      assert(length == 17 && output[0] == SMP_OP_PAIRING_CONFIRM);
      if (have_previous)
        {
          assert(memcmp(previous_random, pair.responder.local_random,
                        sizeof(previous_random)) != 0);
        }
      memcpy(previous_random, pair.responder.local_random,
             sizeof(previous_random));
      have_previous = true;
      assert(!hci_smp_f4(pair.responder.local_public,
                         pair.responder.peer_public,
                         pair.responder.local_random, z, expected));
      assert(!memcmp(output + 1, expected, 16));
      assert(initiator_input(&pair.initiator, output, length, confirm,
                             &confirm_length) == HCI_SMP_INITIATOR_SEND_PDU);
      assert(confirm_length == 17 && confirm[0] == SMP_OP_PAIRING_RANDOM &&
             !memcmp(confirm + 1, pair.initiator.local_random, 16));
      assert(responder_input(&pair.responder, confirm, confirm_length,
                             output, &length) == HCI_SMP_RESPONDER_SEND_PDU);
      assert(length == 17 && output[0] == SMP_OP_PAIRING_RANDOM &&
             !memcmp(output + 1, pair.responder.local_random, 16));
      assert(initiator_input(&pair.initiator, output, length, confirm,
                             &confirm_length) == HCI_SMP_INITIATOR_SEND_PDU);
      assert(confirm_length == 17);
      if (round < 19)
        {
          assert(confirm[0] == SMP_OP_PAIRING_CONFIRM &&
                 pair.responder.state == HCI_SMP_RESPONDER_WAIT_CONFIRM);
        }
      else
        {
          assert(confirm[0] == SMP_OP_PAIRING_DHKEY_CHECK &&
                 pair.responder.state == HCI_SMP_RESPONDER_WAIT_DHKEY_CHECK);
        }
    }
  finish_pair(&pair, confirm, confirm_length);
  assert(!hci_smp_initiator_uninitialize(&pair.initiator));
  assert(!hci_smp_responder_uninitialize(&pair.responder));
}

static void distribution_negotiation(void)
{
  struct rng_s rng = {0x2222333344445555u, 0, 0};
  struct hci_smp_responder_s responder;
  struct hci_smp_responder_config_s config = responder_config(
    &rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC,
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY, false, 0);
  const uint8_t local_irk[16] = {1, 2, 3};
  const uint8_t local_csrk[16] = {4, 5, 6};
  config.responder_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  config.local_irk = local_irk;
  config.local_csrk = local_csrk;
  memset(&responder, 0, sizeof(responder));
  assert(!hci_smp_responder_initialize(&responder, &config));
  assert(!hci_smp_responder_start(&responder));
  struct smp_pairing_s request =
    {SMP_IO_NO_INPUT_OUTPUT, 0, SMP_AUTH_SC, 8,
     SMP_DIST_ENCRYPTION_KEY | SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY,
     SMP_DIST_ENCRYPTION_KEY | SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY};
  uint8_t pdu[65], output[65];
  size_t length, output_length;
  assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &request, pdu,
                             sizeof(pdu), &length));
  assert(!hci_smp_responder_submit(&responder, pdu, length));
  assert(hci_smp_responder_step(&responder, output, sizeof(output),
                                &output_length) ==
         HCI_SMP_RESPONDER_SEND_PDU && output_length == 7 &&
         output[0] == SMP_OP_PAIRING_RESPONSE);
  assert(responder.local_pairing.initiator_key_distribution ==
           (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY) &&
         responder.local_pairing.responder_key_distribution ==
           (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY) &&
         responder.encryption_key_size == 8 && output[5] ==
           (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY) && output[6] ==
           (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY));
  assert(!hci_smp_responder_uninitialize(&responder));
}

static void request_failures(void)
{
  struct rng_s rng = {0x3333444455556666u, 0, 0};
  struct hci_smp_responder_s responder;
  uint8_t pdu[65], output[65];
  size_t length, output_length;
  struct smp_pairing_s request =
    {SMP_IO_NO_INPUT_OUTPUT, 0, SMP_AUTH_SC, 16, 0, 0};

  struct hci_smp_responder_config_s config = responder_config(
    &rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0);
  memset(&responder, 0, sizeof(responder));
  assert(!hci_smp_responder_initialize(&responder, &config));
  assert(!hci_smp_responder_start(&responder));
  request.oob_flag = SMP_OOB_PRESENT;
  assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &request, pdu,
                             sizeof(pdu), &length));
  assert(!hci_smp_responder_submit(&responder, pdu, length));
  assert(hci_smp_responder_step(&responder, output, sizeof(output),
                                &output_length) ==
         HCI_SMP_RESPONDER_FAILED_ACTION &&
         output[1] == SMP_ERROR_OOB_NOT_AVAILABLE);
  assert(!hci_smp_responder_uninitialize(&responder));

  request = (struct smp_pairing_s)
    {SMP_IO_DISPLAY_YES_NO, 0, SMP_AUTH_BONDING, 16, 0, 0};
  memset(&responder, 0, sizeof(responder));
  assert(!hci_smp_responder_initialize(&responder, &config));
  assert(!hci_smp_responder_start(&responder));
  assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &request, pdu,
                             sizeof(pdu), &length));
  assert(!hci_smp_responder_submit(&responder, pdu, length));
  assert(hci_smp_responder_step(&responder, output, sizeof(output),
                                &output_length) ==
         HCI_SMP_RESPONDER_FAILED_ACTION &&
         output[1] == SMP_ERROR_AUTHENTICATION_REQUIREMENTS);
  assert(!hci_smp_responder_uninitialize(&responder));

  config.io_capability = SMP_IO_DISPLAY_YES_NO;
  config.auth_req = SMP_AUTH_MITM | SMP_AUTH_SC;
  request = (struct smp_pairing_s)
    {SMP_IO_NO_INPUT_OUTPUT, 0, SMP_AUTH_MITM | SMP_AUTH_SC, 16, 0, 0};
  memset(&responder, 0, sizeof(responder));
  assert(!hci_smp_responder_initialize(&responder, &config));
  assert(!hci_smp_responder_start(&responder));
  assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &request, pdu,
                             sizeof(pdu), &length));
  assert(!hci_smp_responder_submit(&responder, pdu, length));
  assert(hci_smp_responder_step(&responder, output, sizeof(output),
                                &output_length) ==
         HCI_SMP_RESPONDER_FAILED_ACTION &&
         output[1] == SMP_ERROR_AUTHENTICATION_REQUIREMENTS);
  assert(!hci_smp_responder_uninitialize(&responder));

  config.io_capability = SMP_IO_KEYBOARD_ONLY;
  config.auth_req = SMP_AUTH_MITM | SMP_AUTH_SC;
  request = (struct smp_pairing_s)
    {SMP_IO_DISPLAY_ONLY, 0, SMP_AUTH_MITM | SMP_AUTH_SC, 16, 0, 0};
  memset(&responder, 0, sizeof(responder));
  assert(!hci_smp_responder_initialize(&responder, &config));
  assert(!hci_smp_responder_start(&responder));
  assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &request, pdu,
                             sizeof(pdu), &length));
  assert(!hci_smp_responder_submit(&responder, pdu, length));
  assert(hci_smp_responder_step(&responder, output, sizeof(output),
                                &output_length) ==
         HCI_SMP_RESPONDER_FAILED_ACTION &&
         output[1] == SMP_ERROR_PAIRING_NOT_SUPPORTED);
  assert(!hci_smp_responder_uninitialize(&responder));

  config.io_capability = SMP_IO_DISPLAY_YES_NO;
  request = (struct smp_pairing_s)
    {SMP_IO_KEYBOARD_ONLY, 0, SMP_AUTH_MITM | SMP_AUTH_SC, 16, 0, 0};
  memset(&responder, 0, sizeof(responder));
  assert(!hci_smp_responder_initialize(&responder, &config));
  assert(!hci_smp_responder_start(&responder));
  assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &request, pdu,
                             sizeof(pdu), &length));
  assert(!hci_smp_responder_submit(&responder, pdu, length));
  assert(hci_smp_responder_step(&responder, output, sizeof(output),
                                &output_length) ==
         HCI_SMP_RESPONDER_SEND_PDU &&
         responder.method == HCI_SMP_RESPONDER_METHOD_PASSKEY_DISPLAY &&
         responder.passkey <= 999999u);
  assert(!hci_smp_responder_uninitialize(&responder));
}

struct reject_rng_s
{
  struct rng_s base;
  unsigned int short_calls;
};

static int reject_random_bytes(void *argument, uint8_t *output,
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
      memset(output, 0, length);
      return 0;
    }
  return random_bytes(&rng->base, output, length);
}

static void passkey_rejection_sampling(void)
{
  struct reject_rng_s rng = {{0x1234abcd5678ef90u, 0, 0}, 0};
  struct hci_smp_responder_s responder;
  memset(&responder, 0, sizeof(responder));
  struct hci_smp_responder_config_s config =
    {responder_address, initiator_address, SMP_IO_DISPLAY_ONLY,
     SMP_AUTH_MITM | SMP_AUTH_SC, 0, reject_random_bytes, &rng, false, 0,
     0, NULL, NULL};
  assert(!hci_smp_responder_initialize(&responder, &config));
  assert(!hci_smp_responder_start(&responder));
  struct smp_pairing_s request =
    {SMP_IO_KEYBOARD_ONLY, 0, SMP_AUTH_MITM | SMP_AUTH_SC, 16, 0, 0};
  uint8_t pdu[65], output[65];
  size_t length, output_length;
  assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &request, pdu,
                             sizeof(pdu), &length));
  assert(!hci_smp_responder_submit(&responder, pdu, length));
  assert(hci_smp_responder_step(&responder, output, sizeof(output),
                                &output_length) ==
         HCI_SMP_RESPONDER_SEND_PDU &&
         responder.method == HCI_SMP_RESPONDER_METHOD_PASSKEY_DISPLAY &&
         responder.passkey == 0 && rng.short_calls == 2);
  assert(!hci_smp_responder_uninitialize(&responder));
}

static void protocol_tampering_and_peer_failure(void)
{
  struct pair_s pair;
  uint8_t request[65], confirm[65], output[65];
  size_t request_length, confirm_length, length;

  reset_pair(&pair, 0x4444555566667777u, 0x88889999aaaabbbbU);
  initiator_begin(&pair, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0,
                  request, &request_length);
  responder_begin(&pair, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0);
  reach_initial_confirm(&pair, request, request_length, confirm,
                        &confirm_length);
  assert(responder_input(&pair.responder, confirm, confirm_length,
                         output, &length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(initiator_input(&pair.initiator, output, length, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  output[1] ^= 1u;
  assert(responder_input(&pair.responder, output, length, output, &length) ==
         HCI_SMP_RESPONDER_FAILED_ACTION &&
         output[1] == SMP_ERROR_CONFIRM_VALUE_FAILED &&
         pair.responder.state == HCI_SMP_RESPONDER_FAILED &&
         pair.responder.ltk[0] == 0);
  assert(!hci_smp_initiator_uninitialize(&pair.initiator));
  assert(!hci_smp_responder_uninitialize(&pair.responder));

  reset_pair(&pair, 0x0102030405060708u, 0x8877665544332211u);
  initiator_begin(&pair, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0,
                  request, &request_length);
  responder_begin(&pair, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0);
  reach_initial_confirm(&pair, request, request_length, confirm,
                        &confirm_length);
  assert(responder_input(&pair.responder, confirm, confirm_length,
                         output, &length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(initiator_input(&pair.initiator, output, length, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  assert(responder_input(&pair.responder, output, length, output, &length) ==
         HCI_SMP_RESPONDER_SEND_PDU);
  assert(initiator_input(&pair.initiator, output, length, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU);
  output[1] ^= 1u;
  assert(responder_input(&pair.responder, output, length, output, &length) ==
         HCI_SMP_RESPONDER_FAILED_ACTION &&
         output[1] == SMP_ERROR_DHKEY_CHECK_FAILED &&
         pair.responder.ltk[0] == 0);
  assert(!hci_smp_initiator_uninitialize(&pair.initiator));
  assert(!hci_smp_responder_uninitialize(&pair.responder));

  reset_pair(&pair, 0x9999111122223333u, 0x4444555566667777U);
  responder_begin(&pair, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0);
  const uint8_t failed[] =
    {SMP_OP_PAIRING_FAILED, SMP_ERROR_REPEATED_ATTEMPTS};
  assert(responder_input(&pair.responder, failed, sizeof(failed),
                         output, &length) ==
         HCI_SMP_RESPONDER_FAILED_ACTION && length == 0 &&
         pair.responder.failure_reason == SMP_ERROR_REPEATED_ATTEMPTS &&
         pair.responder.ltk[0] == 0);
  assert(!hci_smp_responder_uninitialize(&pair.responder));
}

static void invalid_public_and_shared_secret_rng(void)
{
  struct pair_s pair;
  uint8_t request[65], output[65];
  size_t request_length, length;
  reset_pair(&pair, 0x1212121234343434u, 0x5656565678787878u);
  initiator_begin(&pair, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0,
                  request, &request_length);
  responder_begin(&pair, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0);
  assert(responder_input(&pair.responder, request, request_length,
                         output, &length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(initiator_input(&pair.initiator, output, length, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 65 &&
         output[0] == SMP_OP_PAIRING_PUBLIC_KEY);
  uint8_t invalid[65] = {SMP_OP_PAIRING_PUBLIC_KEY};
  assert(responder_input(&pair.responder, invalid, sizeof(invalid),
                         output, &length) == HCI_SMP_RESPONDER_FAILED_ACTION &&
         length == 2 && output[1] == SMP_ERROR_INVALID_PARAMETERS &&
         pair.responder.state == HCI_SMP_RESPONDER_FAILED &&
         pair.responder.local_private[0] == 0 &&
         pair.responder.ltk[0] == 0);
  assert(!hci_smp_initiator_uninitialize(&pair.initiator));
  assert(!hci_smp_responder_uninitialize(&pair.responder));

  reset_pair(&pair, 0x3131313142424242u, 0x5353535364646464u);
  initiator_begin(&pair, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0,
                  request, &request_length);
  responder_begin(&pair, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0);
  assert(responder_input(&pair.responder, request, request_length,
                         output, &length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(initiator_input(&pair.initiator, output, length, output, &length) ==
         HCI_SMP_INITIATOR_SEND_PDU && length == 65);
  pair.responder_rng.failure = -EIO;
  assert(responder_input(&pair.responder, output, length, output, &length) ==
         HCI_SMP_RESPONDER_FAILED_ACTION && length == 2 &&
         output[1] == SMP_ERROR_UNSPECIFIED_REASON &&
         pair.responder.state == HCI_SMP_RESPONDER_FAILED &&
         pair.responder.local_private[0] == 0 &&
         pair.responder.dhkey[0] == 0 && pair.responder.ltk[0] == 0);
  assert(!hci_smp_initiator_uninitialize(&pair.initiator));
  assert(!hci_smp_responder_uninitialize(&pair.responder));
}

static void validation_rng_capacity_and_wrong_command(void)
{
  struct rng_s rng = {0x5555666677778888u, 0, 0};
  struct hci_smp_responder_s responder;
  memset(&responder, 0, sizeof(responder));
  struct hci_smp_responder_config_s config = responder_config(
    &rng, SMP_IO_DISPLAY_YES_NO, SMP_AUTH_MITM | SMP_AUTH_SC,
    SMP_DIST_IDENTITY_KEY, false, 0);
  assert(hci_smp_responder_initialize(NULL, &config) == -EINVAL);
  assert(hci_smp_responder_initialize(&responder, NULL) == -EINVAL);
  config.rng = NULL;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.rng = random_bytes;
  config.io_capability = 5;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.io_capability = SMP_IO_DISPLAY_YES_NO;
  config.local_address.type = 4;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.local_address.type = responder_address.type;
  config.peer_address.type = 4;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.peer_address.type = initiator_address.type;
  config.auth_req = SMP_AUTH_MITM;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.auth_req = SMP_AUTH_SC | 0x40;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.auth_req = SMP_AUTH_SC | 0x02;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.auth_req = SMP_AUTH_SC | SMP_AUTH_KEYPRESS;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.auth_req = SMP_AUTH_SC | SMP_AUTH_CT2;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.auth_req = SMP_AUTH_MITM | SMP_AUTH_SC;
  config.io_capability = SMP_IO_NO_INPUT_OUTPUT;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.io_capability = SMP_IO_DISPLAY_YES_NO;
  config.initiator_key_distribution = SMP_DIST_ENCRYPTION_KEY;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.initiator_key_distribution = 0;
  uint8_t local_key[16] = {1};
  config.responder_key_distribution = SMP_DIST_ENCRYPTION_KEY;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.responder_key_distribution = SMP_DIST_IDENTITY_KEY;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.local_irk = local_key;
  config.local_address.type = 2;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.local_address.type = responder_address.type;
  config.responder_key_distribution = SMP_DIST_SIGNING_KEY;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.local_csrk = local_key;
  config.responder_key_distribution = 0;
  config.local_irk = NULL;
  config.local_csrk = NULL;
  config.passkey_available = true;
  config.passkey = 1000000;
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  config.passkey_available = false;
  config.passkey = 0;
  assert(!hci_smp_responder_initialize(&responder, &config));
  assert(hci_smp_responder_initialize(&responder, &config) == -EINVAL);
  assert(hci_smp_responder_start(&responder) == 0);
  assert(hci_smp_responder_start(&responder) == -EBUSY);

  uint8_t request[65], output[65];
  size_t request_length, length = 99;
  struct smp_pairing_s pairing =
    {SMP_IO_DISPLAY_YES_NO, 0, SMP_AUTH_SC, 16, 0, 0};
  assert(!smp_encode_pairing(SMP_OP_PAIRING_REQUEST, &pairing, request,
                             sizeof(request), &request_length));
  assert(!hci_smp_responder_submit(&responder, request, request_length));
  assert(hci_smp_responder_submit(&responder, request, request_length) ==
         -EBUSY);
  assert(hci_smp_responder_step(&responder, output, SMP_MAX_PDU - 1,
                                &length) == -ENOSPC && length == 99 &&
         responder.input_pending);
  assert(hci_smp_responder_step(&responder, output, SMP_MAX_PDU,
                                &length) == HCI_SMP_RESPONDER_SEND_PDU);
  assert(hci_smp_responder_numeric_confirm(&responder, true) == -EBUSY);
  assert(!hci_smp_responder_uninitialize(&responder) &&
         responder.identity == NULL);
  assert(hci_smp_responder_uninitialize(&responder) == -ENODEV);
  assert(hci_smp_responder_step(NULL, output, SMP_MAX_PDU, &length) ==
         -ENODEV);

  struct rng_s fail = {1, -EACCES, 0};
  config.rng_argument = &fail;
  memset(&responder, 0, sizeof(responder));
  assert(!hci_smp_responder_initialize(&responder, &config));
  assert(hci_smp_responder_start(&responder) == -EACCES && fail.calls == 1 &&
         responder.state == HCI_SMP_RESPONDER_IDLE &&
         responder.local_private[0] == 0);

  struct rng_s second = {0x777788889999aaaau, 0, 0};
  config.rng_argument = &second;
  memset(&responder, 0, sizeof(responder));
  assert(!hci_smp_responder_initialize(&responder, &config));
  assert(!hci_smp_responder_start(&responder));
  const uint8_t security[] =
    {SMP_OP_SECURITY_REQUEST, SMP_AUTH_SC};
  assert(responder_input(&responder, security, sizeof(security), output,
                         &length) == HCI_SMP_RESPONDER_FAILED_ACTION &&
         output[1] == SMP_ERROR_COMMAND_NOT_SUPPORTED);
  assert(!hci_smp_responder_uninitialize(&responder));
}

int main(void)
{
  just_works_end_to_end();
  numeric_accept_and_reject();
  passkey_end_to_end(true);
  passkey_end_to_end(false);
  distribution_negotiation();
  request_failures();
  passkey_rejection_sampling();
  protocol_tampering_and_peer_failure();
  invalid_public_and_shared_secret_rng();
  validation_rng_capacity_and_wrong_command();
  puts("SMP responder tests passed.");
  return 0;
}
