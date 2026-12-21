/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_events.h"
#include "drivers/bluetooth/smp_client.h"

struct write_record_s
{
  uint8_t bytes[300];
  size_t length;
};

struct model_s
{
  uint8_t input[4096];
  size_t input_length;
  size_t input_offset;
  struct write_record_s writes[32];
  unsigned int write_count;
  uint64_t now;
};

static struct model_s model;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && timeout_us >= 1 && timeout_us <= 1000000 &&
         model.write_count < sizeof(model.writes) / sizeof(model.writes[0]));
  assert(count <= sizeof(model.writes[0].bytes));
  memcpy(model.writes[model.write_count].bytes, bytes, count);
  model.writes[model.write_count].length = count;
  model.write_count++;
  return 0;
}

static int mread(void *context, uint8_t *bytes, size_t count,
                 unsigned int timeout_us)
{
  assert(context == &model && count == 1 && timeout_us >= 1 &&
         timeout_us <= 1000000);
  if (model.input_offset == model.input_length)
    {
      return -ETIMEDOUT;
    }
  *bytes = model.input[model.input_offset++];
  model.now++;
  return 0;
}

static uint64_t mnow(void *context)
{
  assert(context == &model);
  return model.now;
}

static const struct hci_transport_ops_s ops = {mwrite, mread, mnow, &model};

static void setup_dist(struct hci_transport_s *transport,
                  struct hci_acl_tx_s *tx, struct hci_smp_client_s *client,
                  uint8_t io, uint8_t auth, uint8_t distribution)
{
  memset(&model, 0, sizeof(model));
  memset(transport, 0, sizeof(*transport));
  memset(tx, 0, sizeof(*tx));
  memset(client, 0, sizeof(*client));
  assert(!hci_transport_initialize(transport, &ops));
  assert(!hci_acl_tx_initialize(tx, transport, 128, 4));
  const struct hci_smp_client_config_s config =
    {{0, {1, 2, 3, 4, 5, 6}}, {1, {6, 5, 4, 3, 2, 1}}, io, auth,
     distribution, false, 0, 0, NULL, NULL};
  assert(!hci_smp_client_initialize(client, tx, 0x345, &config));
}

static void setup(struct hci_transport_s *transport,
                  struct hci_acl_tx_s *tx, struct hci_smp_client_s *client,
                  uint8_t io, uint8_t auth)
{
  setup_dist(transport, tx, client, io, auth, 0);
}

static void append_bytes(const uint8_t *bytes, size_t length)
{
  assert(model.input_length + length <= sizeof(model.input));
  memcpy(model.input + model.input_length, bytes, length);
  model.input_length += length;
}

static void append_rand_response(uint8_t status, uint8_t seed)
{
  uint8_t event[] =
    {4, 0x0e, 12, 1, 0x18, 0x20, status, 0, 1, 2, 3, 4, 5, 6, 7};
  for (unsigned int i = 0; i < 8; i++)
    {
      event[7 + i] = (uint8_t)(seed + i * 17u);
    }
  append_bytes(event, sizeof(event));
}

static void append_completion(void)
{
  const uint8_t event[] = {4, 0x13, 5, 1, 0x45, 0x03, 1, 0};
  append_bytes(event, sizeof(event));
}

static void append_smp(const uint8_t *pdu, size_t length)
{
  uint8_t packet[9 + SMP_MAX_PDU];
  size_t l2cap = 4u + length;
  assert(length <= SMP_MAX_PDU);
  packet[0] = 0x02;
  packet[1] = 0x45;
  packet[2] = 0x33;
  packet[3] = (uint8_t)l2cap;
  packet[4] = (uint8_t)(l2cap >> 8);
  packet[5] = (uint8_t)length;
  packet[6] = (uint8_t)(length >> 8);
  packet[7] = SMP_CID_FIXED;
  packet[8] = 0;
  memcpy(packet + 9, pdu, length);
  append_bytes(packet, 9u + length);
}

static void append_command_status(uint16_t opcode, uint8_t status)
{
  const uint8_t event[] =
    {4, 0x0f, 4, status, 1, (uint8_t)opcode, (uint8_t)(opcode >> 8)};
  append_bytes(event, sizeof(event));
}

static void append_encryption_change(uint8_t status, uint8_t enabled)
{
  const uint8_t event[] = {4, 0x08, 4, status, 0x45, 0x03, enabled};
  append_bytes(event, sizeof(event));
}

static void swap_public(uint8_t output[64], const uint8_t input[64])
{
  for (unsigned int i = 0; i < 32; i++)
    {
      output[i] = input[31 - i];
      output[32 + i] = input[63 - i];
    }
}

static void reverse(uint8_t *output, const uint8_t *input, size_t length)
{
  for (size_t i = 0; i < length; i++) output[i] = input[length - 1u - i];
}

static void check_smp_write(unsigned int index, const uint8_t *pdu,
                            size_t length)
{
  const struct write_record_s *write = &model.writes[index];
  assert(length <= SMP_MAX_PDU && write->length == 9u + length);
  assert(write->bytes[0] == 0x02 && write->bytes[1] == 0x45 &&
         write->bytes[2] == 0x33 && write->bytes[3] == length + 4u &&
         write->bytes[4] == 0 && write->bytes[5] == length &&
         write->bytes[6] == 0 && write->bytes[7] == 6 &&
         write->bytes[8] == 0 && !memcmp(write->bytes + 9, pdu, length));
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

struct peer_rng_s
{
  uint64_t state;
};

static int peer_random_bytes(void *argument, uint8_t *output, size_t length)
{
  struct peer_rng_s *rng = argument;
  for (size_t i = 0; i < length; i++)
    {
      rng->state ^= rng->state << 13;
      rng->state ^= rng->state >> 7;
      rng->state ^= rng->state << 17;
      output[i] = (uint8_t)(rng->state >> 24);
    }
  return 0;
}

static void prepare_peer_public(void)
{
  uint8_t big[64];
  assert(!hci_smp_p256_public_from_private(peer_private, big));
  swap_public(peer_public, big);
}

static void start_with_ten_randoms(struct hci_transport_s *transport,
                                   struct hci_smp_client_s *client)
{
  for (unsigned int i = 0; i < 10; i++)
    {
      append_rand_response(0, (uint8_t)(i * 29u + 1u));
    }
  assert(!hci_smp_client_start(client, 1000, NULL, NULL));
  for (unsigned int i = 0; i < 10; i++)
    {
      const uint8_t random_command[] = {1, 0x18, 0x20, 0};
      assert(model.writes[i].length == sizeof(random_command) &&
             !memcmp(model.writes[i].bytes, random_command,
                     sizeof(random_command)));
    }
  assert(client->state == HCI_SMP_CLIENT_SENDING &&
         model.write_count == 10);
  for (unsigned int i = 0; i < 8; i++)
    {
      assert(client->initiator.local_random[i] ==
             (uint8_t)(8 * 29u + 1u + i * 17u));
      assert(client->initiator.local_random[8 + i] ==
             (uint8_t)(9 * 29u + 1u + i * 17u));
    }
  (void)transport;
}

static void peer_f5(struct hci_smp_client_s *client, uint8_t ltk[16])
{
  uint8_t local_big[64];
  uint8_t secret_big[32];
  uint8_t dhkey[32];
  uint8_t dummy_mac[16];
  const struct hci_smp_address_s local = {0, {1, 2, 3, 4, 5, 6}};
  const struct hci_smp_address_s peer = {1, {6, 5, 4, 3, 2, 1}};
  swap_public(local_big, client->initiator.local_public);
  struct peer_rng_s rng = {0x1122334455667788u};
  assert(!hci_smp_p256_shared_secret(local_big, peer_private,
                                     peer_random_bytes, &rng, secret_big));
  reverse(dhkey, secret_big, 32);
  assert(!hci_smp_f5(dhkey, client->initiator.local_random, peer_random,
                     &local, &peer, dummy_mac, ltk));
}

static void just_works_end_to_end(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_client_s client;
  setup_dist(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC,
             SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY);
  start_with_ten_randoms(&transport, &client);

  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT && client.state == HCI_SMP_CLIENT_WAITING);
  const uint8_t request[] =
    {1, 3, 0, SMP_AUTH_SC, 16, 0,
     SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY};
  check_smp_write(10, request, sizeof(request));

  append_completion();
  const uint8_t response[] =
    {2, 3, 0, SMP_AUTH_SC, 16, 0,
     SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY};
  append_smp(response, sizeof(response));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU && client.state == HCI_SMP_CLIENT_SENDING);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT && client.state == HCI_SMP_CLIENT_WAITING);
  uint8_t public_pdu[65];
  size_t public_length;
  assert(!smp_encode_public_key(&(struct smp_public_key_s)
           {client.initiator.local_public, client.initiator.local_public + 32},
           public_pdu, sizeof(public_pdu), &public_length));
  check_smp_write(11, public_pdu, public_length);

  append_completion();
  struct smp_public_key_s peer_key = {peer_public, peer_public + 32};
  uint8_t encoded[65];
  size_t encoded_length;
  assert(!smp_encode_public_key(&peer_key, encoded, sizeof(encoded),
                                &encoded_length));
  append_smp(encoded, encoded_length);
  for (unsigned int i = 0; i < 4; i++) append_rand_response(0, (uint8_t)i);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU && client.state == HCI_SMP_CLIENT_SENDING);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT && client.state == HCI_SMP_CLIENT_WAITING);
  assert(client.initiator.dhkey[0] != 0 ||
         client.initiator.dhkey[1] != 0 ||
         client.initiator.dhkey[31] != 0);

  uint8_t local_confirm[16];
  assert(!hci_smp_f4(client.initiator.local_public,
                     client.initiator.peer_public,
                     client.initiator.local_random, 0, local_confirm));
  uint8_t encoded_confirm[17];
  assert(!smp_encode_pairing_confirm(local_confirm, encoded_confirm,
                                     sizeof(encoded_confirm), &encoded_length));
  check_smp_write(16, encoded_confirm, encoded_length);

  uint8_t confirm[16];
  assert(!hci_smp_f4(peer_public, client.initiator.local_public, peer_random,
                     0, confirm));
  assert(!smp_encode_pairing_confirm(confirm, encoded_confirm,
                                     sizeof(encoded_confirm), &encoded_length));
  append_completion();
  append_smp(encoded_confirm, encoded_length);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT && client.state == HCI_SMP_CLIENT_WAITING);
  uint8_t encoded_random[17];
  assert(!smp_encode_pairing_random(client.initiator.local_random,
                                    encoded_random, sizeof(encoded_random),
                                    &encoded_length));
  check_smp_write(17, encoded_random, encoded_length);

  append_completion();
  uint8_t peer_random_pdu[17];
  assert(!smp_encode_pairing_random(peer_random, peer_random_pdu,
                                    sizeof(peer_random_pdu), &encoded_length));
  append_smp(peer_random_pdu, encoded_length);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT && client.state == HCI_SMP_CLIENT_WAITING);

  uint8_t peer_ltk[16];
  peer_f5(&client, peer_ltk);
  assert(!memcmp(peer_ltk, client.initiator.ltk, 16));
  const struct hci_smp_address_s local = {0, {1, 2, 3, 4, 5, 6}};
  const struct hci_smp_address_s peer = {1, {6, 5, 4, 3, 2, 1}};
  const uint8_t local_io[3] =
    {SMP_IO_NO_INPUT_OUTPUT, 0, SMP_AUTH_SC};
  const uint8_t peer_io[3] = {SMP_IO_NO_INPUT_OUTPUT, 0, SMP_AUTH_SC};
  const uint8_t zero[16] = {0};
  uint8_t local_check[16];
  assert(!hci_smp_f6(client.initiator.mac_key,
                     client.initiator.local_random, peer_random, zero,
                     local_io, &local, &peer, local_check));
  uint8_t local_check_pdu[17];
  assert(!smp_encode_dhkey_check(local_check, local_check_pdu,
                                 sizeof(local_check_pdu), &encoded_length));
  check_smp_write(18, local_check_pdu, encoded_length);
  uint8_t peer_check[16];
  assert(!hci_smp_f6(client.initiator.mac_key, peer_random,
                     client.initiator.local_random, zero, peer_io, &peer,
                     &local, peer_check));
  uint8_t encoded_check[17];
  assert(!smp_encode_dhkey_check(peer_check, encoded_check,
                                 sizeof(encoded_check), &encoded_length));
  append_smp(encoded_check, encoded_length);
  append_completion();
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_START_ENCRYPTION &&
         client.state == HCI_SMP_CLIENT_WAIT_ENCRYPTION &&
         model.write_count == 20);
  const struct write_record_s *start = &model.writes[19];
  assert(start->length == 32 && start->bytes[0] == 1 &&
         start->bytes[1] == 0x19 && start->bytes[2] == 0x20 &&
         start->bytes[3] == 28 && start->bytes[4] == 0x45 &&
         start->bytes[5] == 0x03);
  for (unsigned int i = 0; i < 8; i++) assert(start->bytes[6 + i] == 0);
  assert(start->bytes[14] == 0 && start->bytes[15] == 0 &&
         !memcmp(start->bytes + 16, client.initiator.ltk, 16));

  append_encryption_change(0, 1);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT &&
         client.state == HCI_SMP_CLIENT_DISTRIBUTING &&
         client.encryption_enabled == 1 && client.encryption_status == 0);
  const uint8_t irk[16] =
    {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  uint8_t distribution[17] = {SMP_OP_IDENTITY_INFORMATION};
  memcpy(distribution + 1, irk, 16);
  append_smp(distribution, sizeof(distribution));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT &&
         client.identity_irk_received && client.received_key_mask == 0);
  const uint8_t identity_address[6] = {6, 5, 4, 3, 2, 1};
  const uint8_t address_pdu[] =
    {SMP_OP_IDENTITY_ADDRESS_INFORMATION, 1, 6, 5, 4, 3, 2, 1};
  append_smp(address_pdu, sizeof(address_pdu));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT &&
         client.received_key_mask == SMP_DIST_IDENTITY_KEY);
  const uint8_t csrk[16] =
    {16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
  distribution[0] = SMP_OP_SIGNING_INFORMATION;
  memcpy(distribution + 1, csrk, 16);
  append_smp(distribution, sizeof(distribution));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_ENCRYPTED_ACTION &&
         client.state == HCI_SMP_CLIENT_ENCRYPTED &&
         !memcmp(client.peer_irk, irk, 16) &&
         !memcmp(client.peer_csrk, csrk, 16) &&
         client.peer_identity_address_type == 1 &&
         !memcmp(client.peer_identity_address, identity_address, 6));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(!hci_smp_client_uninitialize(&client) && client.identity == NULL);
}

static void distribution_variants_and_failures(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_client_s client;
  const uint8_t irk[16] =
    {0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37,
     0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f};
  const uint8_t identity_address[] =
    {SMP_OP_IDENTITY_ADDRESS_INFORMATION, 0, 1, 2, 3, 4, 5, 6};
  const uint8_t csrk[16] =
    {0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47,
     0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f};
  uint8_t message[17] = {SMP_OP_IDENTITY_INFORMATION};
  memcpy(message + 1, irk, sizeof(irk));

  setup_dist(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC,
             SMP_DIST_IDENTITY_KEY);
  client.state = HCI_SMP_CLIENT_DISTRIBUTING;
  client.initiator.peer_pairing.responder_key_distribution =
    SMP_DIST_IDENTITY_KEY;
  append_smp(message, sizeof(message));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT && client.identity_irk_received &&
         client.received_key_mask == 0 && !memcmp(client.peer_irk, irk, 16));
  append_smp(identity_address, sizeof(identity_address));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_ENCRYPTED_ACTION &&
         client.state == HCI_SMP_CLIENT_ENCRYPTED &&
         client.received_key_mask == SMP_DIST_IDENTITY_KEY &&
         client.peer_identity_address_type == 0 &&
         !memcmp(client.peer_identity_address, identity_address + 2, 6));
  assert(!hci_smp_client_uninitialize(&client));

  setup_dist(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC,
             SMP_DIST_SIGNING_KEY);
  client.state = HCI_SMP_CLIENT_DISTRIBUTING;
  client.initiator.peer_pairing.responder_key_distribution =
    SMP_DIST_SIGNING_KEY;
  message[0] = SMP_OP_SIGNING_INFORMATION;
  memcpy(message + 1, csrk, sizeof(csrk));
  append_smp(message, sizeof(message));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_ENCRYPTED_ACTION &&
         client.state == HCI_SMP_CLIENT_ENCRYPTED &&
         client.received_key_mask == SMP_DIST_SIGNING_KEY &&
         !memcmp(client.peer_csrk, csrk, 16) && client.peer_irk[0] == 0);
  assert(!hci_smp_client_uninitialize(&client));

  setup_dist(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC,
             SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY);
  client.state = HCI_SMP_CLIENT_DISTRIBUTING;
  client.initiator.peer_pairing.responder_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  message[0] = SMP_OP_IDENTITY_INFORMATION;
  memcpy(message + 1, irk, sizeof(irk));
  append_smp(message, sizeof(message));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT && client.identity_irk_received);
  message[0] = SMP_OP_SIGNING_INFORMATION;
  memcpy(message + 1, csrk, sizeof(csrk));
  append_smp(message, sizeof(message));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU &&
         client.failure_reason == SMP_ERROR_COMMAND_NOT_SUPPORTED &&
         !client.identity_irk_received && client.received_key_mask == 0 &&
         client.peer_identity_address_type == 0 &&
         client.peer_identity_address[0] == 0 && client.peer_irk[0] == 0 &&
         client.peer_csrk[0] == 0 && client.distribution_length == 0 &&
         client.distribution_input[0] == 0);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_FAILED_ACTION &&
         client.state == HCI_SMP_CLIENT_FAILED);
  const uint8_t failed[] =
    {SMP_OP_PAIRING_FAILED, SMP_ERROR_COMMAND_NOT_SUPPORTED};
  check_smp_write(model.write_count - 1u, failed, sizeof(failed));
  assert(!hci_smp_client_uninitialize(&client));

  setup_dist(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC,
             SMP_DIST_IDENTITY_KEY);
  client.state = HCI_SMP_CLIENT_DISTRIBUTING;
  client.initiator.peer_pairing.responder_key_distribution =
    SMP_DIST_IDENTITY_KEY;
  const uint8_t remote_failed[] =
    {SMP_OP_PAIRING_FAILED, SMP_ERROR_REPEATED_ATTEMPTS};
  append_smp(remote_failed, sizeof(remote_failed));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_FAILED_ACTION &&
         client.state == HCI_SMP_CLIENT_FAILED &&
         client.failure_reason == SMP_ERROR_REPEATED_ATTEMPTS &&
         client.received_key_mask == 0 && model.write_count == 0);
  assert(!hci_smp_client_uninitialize(&client));
}

static void numeric_and_rejection_paths(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_client_s client;
  setup(&transport, &tx, &client, SMP_IO_DISPLAY_YES_NO,
        SMP_AUTH_SC | SMP_AUTH_MITM);
  start_with_ten_randoms(&transport, &client);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  append_completion();
  const uint8_t response[] =
    {2, SMP_IO_DISPLAY_YES_NO, 0, SMP_AUTH_SC | SMP_AUTH_MITM, 16, 0, 0};
  append_smp(response, sizeof(response));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  append_completion();
  struct smp_public_key_s peer_key = {peer_public, peer_public + 32};
  uint8_t encoded[65];
  size_t length;
  assert(!smp_encode_public_key(&peer_key, encoded, sizeof(encoded),
                                &length));
  append_smp(encoded, length);
  for (unsigned int i = 0; i < 4; i++) append_rand_response(0, (uint8_t)i);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  uint8_t local_confirm[16];
  assert(!hci_smp_f4(client.initiator.local_public,
                     client.initiator.peer_public,
                     client.initiator.local_random, 0, local_confirm));
  uint8_t local_confirm_pdu[17];
  assert(!smp_encode_pairing_confirm(local_confirm, local_confirm_pdu,
                                     sizeof(local_confirm_pdu), &length));
  check_smp_write(16, local_confirm_pdu, length);
  uint8_t confirm[16];
  assert(!hci_smp_f4(peer_public, client.initiator.local_public, peer_random,
                     0, confirm));
  uint8_t pdu[17];
  assert(!smp_encode_pairing_confirm(confirm, pdu, sizeof(pdu), &length));
  append_completion();
  append_smp(pdu, length);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  append_completion();
  assert(!smp_encode_pairing_random(peer_random, pdu, sizeof(pdu), &length));
  append_smp(pdu, length);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_CONFIRM_NUMERIC &&
         client.state == HCI_SMP_CLIENT_WAIT_NUMERIC);
  assert(hci_smp_client_numeric_confirm(&client, false) == 0);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU &&
         client.initiator.state == HCI_SMP_INITIATOR_FAILED);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_FAILED_ACTION &&
         client.state == HCI_SMP_CLIENT_FAILED);
  uint8_t failed_pdu[2] =
    {SMP_OP_PAIRING_FAILED, SMP_ERROR_NUMERIC_COMPARISON_FAILED};
  check_smp_write(model.write_count - 1u, failed_pdu, sizeof(failed_pdu));
  assert(!hci_smp_client_uninitialize(&client));
}

struct callback_s
{
  struct hci_smp_client_s *client;
  unsigned int calls;
};

struct event_log_s
{
  unsigned int calls;
  uint8_t event;
};

static int log_event(void *argument, const struct hci_h4_event_packet_s *event)
{
  struct event_log_s *log = argument;
  log->calls++;
  log->event = event->event;
  return 0;
}

static int reentrant_event(void *argument,
                           const struct hci_h4_event_packet_s *event)
{
  struct callback_s *callback = argument;
  assert(event->event == HCI_EVENT_HARDWARE_ERROR);
  assert(hci_smp_client_step(callback->client, 100, NULL, NULL) == -EBUSY);
  callback->calls++;
  return 0;
}

static void failures_routing_and_reentry(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_client_s client;
  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC);
  assert(hci_smp_client_start(&client, 0, NULL, NULL) == -EINVAL);
  assert(hci_smp_client_numeric_confirm(&client, true) == -EINVAL);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  append_rand_response(7, 0);
  assert(hci_smp_client_start(&client, 1000, NULL, NULL) == -EIO &&
         client.state == HCI_SMP_CLIENT_IDLE &&
         client.initiator.state == HCI_SMP_INITIATOR_IDLE);

  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC);
  start_with_ten_randoms(&transport, &client);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  append_completion();
  const uint8_t peer_failed[] =
    {SMP_OP_PAIRING_FAILED, SMP_ERROR_REPEATED_ATTEMPTS};
  append_smp(peer_failed, sizeof(peer_failed));
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_FAILED_ACTION &&
         client.state == HCI_SMP_CLIENT_FAILED &&
         client.failure_reason == SMP_ERROR_REPEATED_ATTEMPTS &&
         client.initiator.ltk[0] == 0);

  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC);
  start_with_ten_randoms(&transport, &client);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  const uint8_t other_change[] = {4, 0x08, 4, 0, 0x46, 0x03, 1};
  append_bytes(other_change, sizeof(other_change));
  struct event_log_s event_log = {0, 0};
  assert(hci_smp_client_step(&client, 1000, log_event, &event_log) ==
         HCI_SMP_CLIENT_WAIT && event_log.calls == 1 &&
         event_log.event == HCI_EVENT_ENCRYPTION_CHANGE &&
         client.state == HCI_SMP_CLIENT_WAITING);
  struct callback_s callback = {&client, 0};
  const uint8_t hardware[] = {4, 0x10, 1, 0x42};
  append_bytes(hardware, sizeof(hardware));
  assert(hci_smp_client_step(&client, 1000, reentrant_event, &callback) ==
         HCI_SMP_CLIENT_WAIT && callback.calls == 1 &&
         client.state == HCI_SMP_CLIENT_WAITING);
  assert(hci_smp_client_step(&client, 0, NULL, NULL) == -EINVAL);
  assert(hci_smp_client_step(NULL, 1000, NULL, NULL) == -ENODEV);
  assert(!hci_smp_client_uninitialize(&client));

  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC);
  client.state = HCI_SMP_CLIENT_WAIT_ENCRYPTION;
  append_encryption_change(5, 0);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_FAILED_ACTION &&
         client.state == HCI_SMP_CLIENT_FAILED &&
         client.encryption_status == 5 && client.encryption_enabled == 0);
  assert(!hci_smp_client_uninitialize(&client));
}

static void local_key_distribution(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_client_s client;
  const uint8_t irk[16] =
    {0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
     0x59, 0x5a, 0x5b, 0x5c, 0x5d, 0x5e, 0x5f, 0x60};
  const uint8_t csrk[16] =
    {0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68,
     0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f, 0x70};
  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  memset(&tx, 0, sizeof(tx));
  memset(&client, 0, sizeof(client));
  assert(!hci_transport_initialize(&transport, &ops));
  assert(!hci_acl_tx_initialize(&tx, &transport, 128, 4));
  const struct hci_smp_client_config_s config =
    {{0, {1, 2, 3, 4, 5, 6}}, {1, {6, 5, 4, 3, 2, 1}},
     SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0,
     SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY, irk, csrk};
  assert(!hci_smp_client_initialize(&client, &tx, 0x345, &config));
  client.initiator.peer_pairing.initiator_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  client.state = HCI_SMP_CLIENT_WAIT_ENCRYPTION;
  append_encryption_change(0, 1);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT && client.local_distribution_active);

  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU &&
         hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  uint8_t expected[17] = {SMP_OP_IDENTITY_INFORMATION};
  memcpy(expected + 1, irk, 16);
  check_smp_write(0, expected, sizeof(expected));
  append_completion();
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);

  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU &&
         hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  const uint8_t address[] =
    {SMP_OP_IDENTITY_ADDRESS_INFORMATION, 0, 1, 2, 3, 4, 5, 6};
  check_smp_write(1, address, sizeof(address));
  append_completion();
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);

  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_SEND_PDU);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_ENCRYPTED_ACTION &&
         client.state == HCI_SMP_CLIENT_ENCRYPTED &&
         !client.local_distribution_active);
  memset(expected, 0, sizeof(expected));
  expected[0] = SMP_OP_SIGNING_INFORMATION;
  memcpy(expected + 1, csrk, 16);
  check_smp_write(2, expected, sizeof(expected));
  assert(!hci_smp_client_uninitialize(&client));
}

static void initialization_and_queue_conflicts(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_client_s client;
  struct hci_smp_client_config_s config =
    {{0, {1, 2, 3, 4, 5, 6}}, {1, {6, 5, 4, 3, 2, 1}},
     SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0, 0, NULL, NULL};
  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  memset(&tx, 0, sizeof(tx));
  memset(&client, 0, sizeof(client));
  assert(!hci_transport_initialize(&transport, &ops));
  assert(!hci_acl_tx_initialize(&tx, &transport, 128, 4));
  assert(hci_smp_client_initialize(NULL, &tx, 1, &config) == -EINVAL);
  assert(hci_smp_client_initialize(&client, NULL, 1, &config) == -EINVAL);
  assert(hci_smp_client_initialize(&client, &tx, 0x1000, &config) == -EINVAL);
  assert(hci_smp_client_initialize(&client, &tx, 1, NULL) == -EINVAL);
  config.auth_req = SMP_AUTH_MITM;
  assert(hci_smp_client_initialize(&client, &tx, 1, &config) == -EINVAL);
  config.auth_req = SMP_AUTH_SC;
  config.responder_key_distribution = SMP_DIST_ENCRYPTION_KEY;
  assert(hci_smp_client_initialize(&client, &tx, 1, &config) == -EINVAL);
  config.responder_key_distribution = 0;
  config.passkey_available = true;
  config.passkey = 999999u;
  assert(!hci_smp_client_initialize(&client, &tx, 0x122, &config) &&
         client.initiator.config.passkey_available &&
         client.initiator.config.passkey == 999999u);
  assert(!hci_smp_client_uninitialize(&client));
  config.passkey = 1000000u;
  assert(hci_smp_client_initialize(&client, &tx, 0x122, &config) == -EINVAL);
  config.passkey = 0;
  config.passkey_available = false;
  const uint8_t byte = 1;
  assert(!hci_acl_tx_queue(&tx, 0x345, &byte, 1));
  assert(hci_smp_client_initialize(&client, &tx, 0x345, &config) == -EBUSY);
  assert(!hci_smp_client_initialize(&client, &tx, 0x123, &config));
  for (unsigned int i = 0; i < 10; i++) append_rand_response(0, (uint8_t)i);
  assert(hci_smp_client_start(&client, 1000, NULL, NULL) == 0);
  assert(hci_smp_client_start(&client, 1000, NULL, NULL) == -EBUSY);
  assert(!hci_smp_client_uninitialize(&client));
  assert(hci_smp_client_uninitialize(&client) == -ENODEV);

  for (unsigned int mode = 0; mode < 2; mode++)
    {
      memset(&model, 0, sizeof(model));
      memset(&transport, 0, sizeof(transport));
      memset(&tx, 0, sizeof(tx));
      memset(&client, 0, sizeof(client));
      assert(!hci_transport_initialize(&transport, &ops));
      assert(!hci_acl_tx_initialize(&tx, &transport, 128, 4));
      assert(!hci_smp_client_initialize(&client, &tx, 0x123, &config));
      const uint8_t byte = 1;
      if (mode == 0)
        {
          assert(!hci_acl_tx_queue(&tx, 0x123, &byte, 1));
        }
      else
        {
          for (uint16_t handle = 1; handle <= 4; handle++)
            assert(!hci_acl_tx_queue(&tx, handle, &byte, 1));
        }
      assert(hci_smp_client_start(&client, 1000, NULL, NULL) == -EBUSY);
      assert(!hci_smp_client_uninitialize(&client));
    }

  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  memset(&tx, 0, sizeof(tx));
  memset(&client, 0, sizeof(client));
  assert(!hci_transport_initialize(&transport, &ops));
  assert(!hci_acl_tx_initialize(&tx, &transport, 128, 4));
  assert(!hci_smp_client_initialize(&client, &tx, 0x123, &config));
  const uint8_t idle_event[] = {4, 0x10, 1, 0x42};
  append_bytes(idle_event, sizeof(idle_event));
  struct event_log_s idle_log = {0, 0};
  assert(hci_smp_client_step(&client, 1000, log_event, &idle_log) ==
         HCI_SMP_CLIENT_WAIT && idle_log.calls == 0 &&
         model.input_offset == 0);
  assert(!hci_smp_client_uninitialize(&client));

  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC);
  start_with_ten_randoms(&transport, &client);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  append_completion();
  size_t packet_offset = model.input_length;
  const uint8_t response[] = {2, 3, 0, SMP_AUTH_SC, 16, 0, 0};
  append_smp(response, sizeof(response));
  model.input[packet_offset + 7] = 5;
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_CLIENT_WAIT);
  assert(hci_smp_client_step(&client, 1000, NULL, NULL) ==
         -EPROTONOSUPPORT && client.state == HCI_SMP_CLIENT_FAULT &&
         tx.fault);
}

int main(void)
{
  prepare_peer_public();
  just_works_end_to_end();
  distribution_variants_and_failures();
  numeric_and_rejection_paths();
  failures_routing_and_reentry();
  local_key_distribution();
  initialization_and_queue_conflicts();
  puts("SMP client tests passed.");
  return 0;
}
