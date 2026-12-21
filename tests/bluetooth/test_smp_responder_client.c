/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_events.h"
#include "drivers/bluetooth/smp_initiator.h"
#include "drivers/bluetooth/smp_responder_client.h"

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
  struct write_record_s writes[48];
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

static void append_l2cap(uint16_t cid, const uint8_t *pdu, size_t length)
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
  packet[7] = (uint8_t)cid;
  packet[8] = (uint8_t)(cid >> 8);
  memcpy(packet + 9, pdu, length);
  append_bytes(packet, 9u + length);
}

static void append_smp(const uint8_t *pdu, size_t length)
{
  append_l2cap(SMP_CID_FIXED, pdu, length);
}

static void append_encryption_change(uint16_t handle, uint8_t status,
                                     uint8_t enabled)
{
  const uint8_t event[] =
    {4, 0x08, 4, status, (uint8_t)handle, (uint8_t)(handle >> 8), enabled};
  append_bytes(event, sizeof(event));
}

static void check_smp_write(unsigned int index, const uint8_t *pdu,
                            size_t length)
{
  assert(index < model.write_count && length <= SMP_MAX_PDU);
  const struct write_record_s *write = &model.writes[index];
  assert(write->length == 9u + length && write->bytes[0] == 0x02 &&
         write->bytes[1] == 0x45 && write->bytes[2] == 0x33 &&
         write->bytes[3] == length + 4u && write->bytes[4] == 0 &&
         write->bytes[5] == length && write->bytes[6] == 0 &&
         write->bytes[7] == 6 && write->bytes[8] == 0 &&
         !memcmp(write->bytes + 9, pdu, length));
}

static void sent_smp(unsigned int index, uint8_t pdu[SMP_MAX_PDU],
                     size_t *length)
{
  assert(index < model.write_count);
  const struct write_record_s *write = &model.writes[index];
  assert(write->length > 9 && write->length <= 9 + SMP_MAX_PDU &&
         write->bytes[0] == 0x02 && write->bytes[1] == 0x45 &&
         write->bytes[2] == 0x33 && write->bytes[7] == 6 &&
         write->bytes[8] == 0);
  *length = write->length - 9u;
  memcpy(pdu, write->bytes + 9, *length);
}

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

static const struct hci_smp_address_s initiator_address =
  {0, {1, 2, 3, 4, 5, 6}};
static const struct hci_smp_address_s responder_address =
  {1, {6, 5, 4, 3, 2, 1}};

static void setup(struct hci_transport_s *transport, struct hci_acl_tx_s *tx,
                  struct hci_smp_responder_client_s *client, uint8_t io,
                  uint8_t auth, uint8_t distribution)
{
  memset(&model, 0, sizeof(model));
  memset(transport, 0, sizeof(*transport));
  memset(tx, 0, sizeof(*tx));
  memset(client, 0, sizeof(*client));
  assert(!hci_transport_initialize(transport, &ops));
  assert(!hci_acl_tx_initialize(tx, transport, 128, 4));
  const struct hci_smp_responder_client_config_s config =
    {responder_address, initiator_address, io, auth, distribution, false, 0,
     0, NULL, NULL};
  assert(!hci_smp_responder_client_initialize(client, tx, 0x345, &config));
}

static void setup_peer(struct hci_smp_initiator_s *initiator,
                       struct peer_rng_s *rng, uint8_t io, uint8_t auth)
{
  const struct hci_smp_initiator_config_s config =
    {initiator_address, responder_address, io, auth, 0,
     peer_random_bytes, rng, false, 0, 0, NULL, NULL};
  assert(!hci_smp_initiator_initialize(initiator, &config));
}

static void start_client(struct hci_smp_responder_client_s *client)
{
  for (unsigned int i = 0; i < 10; i++)
    {
      append_rand_response(0, (uint8_t)(i * 23u + 1u));
    }
  assert(!hci_smp_responder_client_start(client, 1000, NULL, NULL));
  assert(client->state == HCI_SMP_RESPONDER_CLIENT_WAITING &&
         model.write_count == 10);
  for (unsigned int i = 0; i < 10; i++)
    {
      const uint8_t random_command[] = {1, 0x18, 0x20, 0};
      assert(model.writes[i].length == sizeof(random_command) &&
             !memcmp(model.writes[i].bytes, random_command,
                     sizeof(random_command)));
    }
  for (unsigned int i = 0; i < 8; i++)
    {
      assert(client->responder.local_random[i] ==
             (uint8_t)(8 * 23u + 1u + i * 17u));
      assert(client->responder.local_random[8 + i] ==
             (uint8_t)(9 * 23u + 1u + i * 17u));
    }
}

static int peer_step(struct hci_smp_initiator_s *initiator,
                     const uint8_t *input, size_t input_length,
                     uint8_t *output, size_t *output_length)
{
  assert(!hci_smp_initiator_submit(initiator, input, input_length));
  return hci_smp_initiator_step(initiator, output, SMP_MAX_PDU,
                                output_length);
}

static void send_client_output(struct hci_smp_responder_client_s *client,
                               unsigned int write_index,
                               struct hci_smp_initiator_s *initiator,
                               uint8_t *output, size_t *output_length,
                               int expected_action)
{
  assert(hci_smp_responder_client_step(client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_SEND_PDU);
  assert(hci_smp_responder_client_step(client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  uint8_t pdu[SMP_MAX_PDU];
  size_t length;
  sent_smp(write_index, pdu, &length);
  assert(peer_step(initiator, pdu, length, output, output_length) ==
         expected_action);
}

static void just_works_to_encryption(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_responder_client_s client;
  struct hci_smp_initiator_s initiator;
  struct peer_rng_s rng = {0x123456789abcdef0u};
  uint8_t request[SMP_MAX_PDU], output[SMP_MAX_PDU], pdu[SMP_MAX_PDU];
  size_t request_length, output_length, length;
  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  setup_peer(&initiator, &rng, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC);
  assert(!hci_smp_initiator_start(&initiator, request, sizeof(request),
                                  &request_length));
  start_client(&client);

  append_smp(request, request_length);
  send_client_output(&client, 10, &initiator, output, &output_length,
                     HCI_SMP_INITIATOR_SEND_PDU);
  assert(output_length == 65 && output[0] == SMP_OP_PAIRING_PUBLIC_KEY);

  append_smp(output, output_length);
  append_completion();
  for (unsigned int i = 0; i < 4; i++) append_rand_response(0, (uint8_t)i);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  send_client_output(&client, 15, &initiator, output, &output_length,
                     HCI_SMP_INITIATOR_SEND_PDU);
  assert(output_length == 17 && output[0] == SMP_OP_PAIRING_CONFIRM);

  append_completion();
  append_smp(output, output_length);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  send_client_output(&client, 16, &initiator, output, &output_length,
                     HCI_SMP_INITIATOR_SEND_PDU);
  assert(output_length == 17 && output[0] == SMP_OP_PAIRING_RANDOM);

  append_completion();
  append_smp(output, output_length);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  send_client_output(&client, 17, &initiator, output, &output_length,
                     HCI_SMP_INITIATOR_SEND_PDU);
  assert(output_length == 17 && output[0] == SMP_OP_PAIRING_DHKEY_CHECK);

  append_completion();
  append_smp(output, output_length);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_SEND_PDU);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT &&
         client.state == HCI_SMP_RESPONDER_CLIENT_WAIT_ENCRYPTION);
  sent_smp(18, pdu, &length);
  assert(peer_step(&initiator, pdu, length, output, &output_length) ==
         HCI_SMP_INITIATOR_START_ENCRYPTION);
  assert(!memcmp(initiator.ltk, client.responder.ltk, 16));

  append_completion();
  append_encryption_change(0x345, 0, 1);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_ENCRYPTED_ACTION &&
         client.state == HCI_SMP_RESPONDER_CLIENT_ENCRYPTED &&
         client.encryption_enabled == 1 && client.encryption_status == 0);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  assert(!hci_smp_initiator_uninitialize(&initiator));
  assert(!hci_smp_responder_client_uninitialize(&client) &&
         client.identity == NULL && client.responder.ltk[0] == 0);
}

static void numeric_accept_and_prompt_gate(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_responder_client_s client;
  struct hci_smp_initiator_s initiator;
  struct peer_rng_s rng = {0x0f0e0d0c0b0a0908u};
  uint8_t request[SMP_MAX_PDU], output[SMP_MAX_PDU], pdu[SMP_MAX_PDU];
  size_t request_length, output_length, length;
  setup(&transport, &tx, &client, SMP_IO_DISPLAY_YES_NO,
        SMP_AUTH_SC | SMP_AUTH_MITM, 0);
  setup_peer(&initiator, &rng, SMP_IO_DISPLAY_YES_NO,
             SMP_AUTH_SC | SMP_AUTH_MITM);
  assert(!hci_smp_initiator_start(&initiator, request, sizeof(request),
                                  &request_length));
  start_client(&client);

  append_smp(request, request_length);
  send_client_output(&client, 10, &initiator, output, &output_length,
                     HCI_SMP_INITIATOR_SEND_PDU);
  append_completion();
  append_smp(output, output_length);
  for (unsigned int i = 0; i < 4; i++)
    append_rand_response(0, (uint8_t)(i + 4));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  send_client_output(&client, 15, &initiator, output, &output_length,
                     HCI_SMP_INITIATOR_SEND_PDU);

  append_completion();
  append_smp(output, output_length);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  send_client_output(&client, 16, &initiator, output, &output_length,
                     HCI_SMP_INITIATOR_SEND_PDU);

  append_completion();
  append_smp(output, output_length);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  send_client_output(&client, 17, &initiator, output, &output_length,
                     HCI_SMP_INITIATOR_CONFIRM_NUMERIC);
  assert(hci_smp_responder_client_numeric_confirm(&client, true) == -EINVAL);
  append_completion();
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_CONFIRM_NUMERIC &&
         client.state == HCI_SMP_RESPONDER_CLIENT_WAIT_NUMERIC &&
         client.responder.numeric_passkey == initiator.numeric_passkey);
  assert(hci_smp_responder_client_numeric_confirm(&client, true) == 0);
  assert(hci_smp_initiator_numeric_confirm(&initiator, true) == 0);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT &&
         client.state == HCI_SMP_RESPONDER_CLIENT_WAITING);
  assert(hci_smp_initiator_step(&initiator, output, SMP_MAX_PDU,
                                &output_length) == HCI_SMP_INITIATOR_SEND_PDU);

  append_smp(output, output_length);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_SEND_PDU);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT &&
         client.state == HCI_SMP_RESPONDER_CLIENT_WAIT_ENCRYPTION);
  sent_smp(18, pdu, &length);
  assert(peer_step(&initiator, pdu, length, output, &output_length) ==
         HCI_SMP_INITIATOR_START_ENCRYPTION);
  assert(!memcmp(initiator.ltk, client.responder.ltk, 16));
  assert(!hci_smp_initiator_uninitialize(&initiator));
  assert(!hci_smp_responder_client_uninitialize(&client));


}

static void distribution_after_encryption(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_responder_client_s client;
  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC,
        SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY);
  for (unsigned int i = 0; i < 10; i++) append_rand_response(0, (uint8_t)i);
  assert(!hci_smp_responder_client_start(&client, 1000, NULL, NULL));
  client.state = HCI_SMP_RESPONDER_CLIENT_WAIT_ENCRYPTION;
  client.responder.local_pairing.initiator_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  append_encryption_change(0x345, 0, 1);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT &&
         client.state == HCI_SMP_RESPONDER_CLIENT_DISTRIBUTING);
  const uint8_t irk[16] =
    {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  const uint8_t identity_address[] =
    {SMP_OP_IDENTITY_ADDRESS_INFORMATION, 1, 6, 5, 4, 3, 2, 1};
  const uint8_t csrk[16] =
    {16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
  uint8_t distribution[17] = {SMP_OP_IDENTITY_INFORMATION};
  memcpy(distribution + 1, irk, 16);
  append_smp(distribution, sizeof(distribution));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT && client.identity_irk_received &&
         client.received_key_mask == 0 && !memcmp(client.peer_irk, irk, 16));
  append_smp(identity_address, sizeof(identity_address));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT && client.received_key_mask ==
           SMP_DIST_IDENTITY_KEY);
  distribution[0] = SMP_OP_SIGNING_INFORMATION;
  memcpy(distribution + 1, csrk, 16);
  append_smp(distribution, sizeof(distribution));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_ENCRYPTED_ACTION &&
         client.state == HCI_SMP_RESPONDER_CLIENT_ENCRYPTED &&
         client.received_key_mask ==
           (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY) &&
         !memcmp(client.peer_csrk, csrk, 16) &&
         client.peer_identity_address_type == 1 &&
         !memcmp(client.peer_identity_address, identity_address + 2, 6));
  assert(!hci_smp_responder_client_uninitialize(&client));
}

static void distribution_failure_erases_partial_keys(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_responder_client_s client;
  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC,
        SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY);
  for (unsigned int i = 0; i < 10; i++) append_rand_response(0, (uint8_t)i);
  assert(!hci_smp_responder_client_start(&client, 1000, NULL, NULL));
  client.state = HCI_SMP_RESPONDER_CLIENT_WAIT_ENCRYPTION;
  client.responder.local_pairing.initiator_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  append_encryption_change(0x345, 0, 1);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT &&
         client.state == HCI_SMP_RESPONDER_CLIENT_DISTRIBUTING);
  uint8_t distribution[17] = {SMP_OP_IDENTITY_INFORMATION};
  memset(distribution + 1, 0x5a, 16);
  append_smp(distribution, sizeof(distribution));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT && client.identity_irk_received &&
         client.peer_irk[0] == 0x5a);
  distribution[0] = SMP_OP_SIGNING_INFORMATION;
  append_smp(distribution, sizeof(distribution));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_SEND_PDU &&
         client.failure_reason == SMP_ERROR_COMMAND_NOT_SUPPORTED &&
         !client.identity_irk_received && client.received_key_mask == 0 &&
         client.peer_irk[0] == 0 && client.peer_csrk[0] == 0 &&
         client.distribution_length == 0 &&
         client.distribution_input[0] == 0);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_FAILED_ACTION &&
         client.state == HCI_SMP_RESPONDER_CLIENT_FAILED);
  assert(!hci_smp_responder_client_uninitialize(&client));
}

struct route_s
{
  struct hci_smp_responder_client_s *client;
  unsigned int calls;
};

static int reentrant_event(void *argument,
                           const struct hci_h4_event_packet_s *event)
{
  struct route_s *route = argument;
  assert(event->event == HCI_EVENT_HARDWARE_ERROR);
  assert(hci_smp_responder_client_step(route->client, 100, NULL, NULL) ==
         -EBUSY);
  route->calls++;
  return 0;
}

static int reject_event(void *argument,
                        const struct hci_h4_event_packet_s *event)
{
  (void)argument;
  (void)event;
  return -EIO;
}

static int log_event(void *argument,
                     const struct hci_h4_event_packet_s *event)
{
  unsigned int *calls = argument;
  assert(event->event == HCI_EVENT_ENCRYPTION_CHANGE);
  (*calls)++;
  return 0;
}

static void failures_routing_and_validation(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_responder_client_s client;
  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  assert(hci_smp_responder_client_start(&client, 0, NULL, NULL) == -EINVAL);
  assert(hci_smp_responder_client_start(&client, 1000001, NULL, NULL) ==
         -EINVAL);
  for (unsigned int i = 0; i < 10; i++) append_rand_response(0, (uint8_t)i);
  assert(!hci_smp_responder_client_start(&client, 1000, NULL, NULL));
  assert(hci_smp_responder_client_start(&client, 1000, NULL, NULL) == -EBUSY);
  assert(hci_smp_responder_client_step(&client, 100, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT && !transport.fault);
  unsigned int forwarded = 0;
  append_encryption_change(0x346, 0, 1);
  assert(hci_smp_responder_client_step(&client, 1000, log_event,
                                       &forwarded) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT && forwarded == 1 &&
         client.state == HCI_SMP_RESPONDER_CLIENT_WAITING &&
         client.encryption_enabled == 0);
  struct route_s route = {&client, 0};
  const uint8_t hardware[] = {4, 0x10, 1, 0x42};
  append_bytes(hardware, sizeof(hardware));
  assert(hci_smp_responder_client_step(&client, 1000, reentrant_event,
                                       &route) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT && route.calls == 1);
  const uint8_t peer_failed[] =
    {SMP_OP_PAIRING_FAILED, SMP_ERROR_REPEATED_ATTEMPTS};
  append_smp(peer_failed, sizeof(peer_failed));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_FAILED_ACTION &&
         client.state == HCI_SMP_RESPONDER_CLIENT_FAILED &&
         client.failure_reason == SMP_ERROR_REPEATED_ATTEMPTS &&
         client.responder.ltk[0] == 0);
  assert(!hci_smp_responder_client_uninitialize(&client));

  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  for (unsigned int i = 0; i < 10; i++) append_rand_response(0, (uint8_t)i);
  assert(!hci_smp_responder_client_start(&client, 1000, NULL, NULL));
  const uint8_t invalid_request[] = {SMP_OP_PAIRING_REQUEST, 3, 0};
  append_smp(invalid_request, sizeof(invalid_request));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_SEND_PDU &&
         client.responder.state == HCI_SMP_RESPONDER_FAILED);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_FAILED_ACTION &&
         client.state == HCI_SMP_RESPONDER_CLIENT_FAILED);
  const uint8_t failed_pdu[] =
    {SMP_OP_PAIRING_FAILED, SMP_ERROR_INVALID_PARAMETERS};
  check_smp_write(model.write_count - 1u, failed_pdu, sizeof(failed_pdu));
  assert(!hci_smp_responder_client_uninitialize(&client));

  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  client.state = HCI_SMP_RESPONDER_CLIENT_WAIT_ENCRYPTION;
  append_encryption_change(0x345, 1, 0);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_FAILED_ACTION &&
         client.state == HCI_SMP_RESPONDER_CLIENT_FAILED &&
         client.encryption_status == 1);
  assert(!hci_smp_responder_client_uninitialize(&client));

  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  for (unsigned int i = 0; i < 10; i++) append_rand_response(0, (uint8_t)i);
  assert(!hci_smp_responder_client_start(&client, 1000, NULL, NULL));
  const uint8_t hardware_error[] = {4, 0x10, 1, 0x42};
  append_bytes(hardware_error, sizeof(hardware_error));
  assert(hci_smp_responder_client_step(&client, 1000, reject_event, NULL) ==
         -EIO && client.state == HCI_SMP_RESPONDER_CLIENT_FAULT &&
         transport.fault);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         -EUCLEAN);
  assert(!hci_smp_responder_client_uninitialize(&client));

  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  append_bytes(hardware, sizeof(hardware));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT && model.input_offset == 0 &&
         !transport.fault);

  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  for (unsigned int i = 0; i < 10; i++) append_rand_response(0, (uint8_t)i);
  assert(!hci_smp_responder_client_start(&client, 1000, NULL, NULL));
  const uint8_t other_cid[] = {1, 2, 3, 4};
  append_l2cap(L2CAP_CID_SIGNALING, other_cid, sizeof(other_cid));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         -EPROTONOSUPPORT &&
         client.state == HCI_SMP_RESPONDER_CLIENT_FAULT && transport.fault);
  assert(!hci_smp_responder_client_uninitialize(&client));

  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  assert(!hci_smp_responder_client_uninitialize(&client));
  const uint8_t queued_frame[] = {4, 0, 6, 0, 1};
  assert(!hci_acl_tx_queue(&tx, 0x345, queued_frame, sizeof(queued_frame)));
  assert(hci_smp_responder_client_initialize(&client, &tx, 0x345,
         &(struct hci_smp_responder_client_config_s)
         {responder_address, initiator_address, SMP_IO_NO_INPUT_OUTPUT,
          SMP_AUTH_SC, 0, false, 0, 0, NULL, NULL}) == -EBUSY);
  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  assert(!hci_acl_tx_queue(&tx, 0x345, queued_frame, sizeof(queued_frame)));
  assert(hci_smp_responder_client_start(&client, 1000, NULL, NULL) ==
         -EBUSY);
  assert(!hci_smp_responder_client_uninitialize(&client));
  setup(&transport, &tx, &client, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0);
  assert(!hci_smp_responder_client_uninitialize(&client));
  assert(!hci_smp_responder_client_initialize(&client, &tx, 0x346,
         &(struct hci_smp_responder_client_config_s)
         {responder_address, initiator_address, SMP_IO_KEYBOARD_ONLY,
          SMP_AUTH_MITM | SMP_AUTH_SC, SMP_DIST_IDENTITY_KEY, true,
          123456, 0, NULL, NULL}));
  assert(client.responder.config.passkey_available &&
         client.responder.config.passkey == 123456u &&
         client.responder.config.io_capability == SMP_IO_KEYBOARD_ONLY &&
         client.responder.config.initiator_key_distribution ==
           SMP_DIST_IDENTITY_KEY);
  assert(!hci_smp_responder_client_uninitialize(&client));

  assert(hci_smp_responder_client_initialize(NULL, &tx, 1, NULL) == -EINVAL);
  assert(hci_smp_responder_client_start(NULL, 1000, NULL, NULL) == -ENODEV);
  assert(hci_smp_responder_client_step(NULL, 1000, NULL, NULL) == -ENODEV);
  assert(hci_smp_responder_client_numeric_confirm(NULL, true) == -ENODEV);
  assert(hci_smp_responder_client_uninitialize(NULL) == -ENODEV);
}

static void local_key_distribution_then_receive(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_smp_responder_client_s client;
  const uint8_t irk[16] =
    {0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78,
     0x79, 0x7a, 0x7b, 0x7c, 0x7d, 0x7e, 0x7f, 0x80};
  const uint8_t csrk[16] =
    {0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88,
     0x89, 0x8a, 0x8b, 0x8c, 0x8d, 0x8e, 0x8f, 0x90};
  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  memset(&tx, 0, sizeof(tx));
  memset(&client, 0, sizeof(client));
  assert(!hci_transport_initialize(&transport, &ops));
  assert(!hci_acl_tx_initialize(&tx, &transport, 128, 4));
  const struct hci_smp_responder_client_config_s config =
    {responder_address, initiator_address, SMP_IO_NO_INPUT_OUTPUT,
     SMP_AUTH_SC, SMP_DIST_IDENTITY_KEY, false, 0,
     SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY, irk, csrk};
  assert(!hci_smp_responder_client_initialize(
           &client, &tx, 0x345, &config));
  client.responder.local_pairing.responder_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  client.responder.local_pairing.initiator_key_distribution =
    SMP_DIST_IDENTITY_KEY;
  client.state = HCI_SMP_RESPONDER_CLIENT_WAIT_ENCRYPTION;
  append_encryption_change(0x345, 0, 1);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT && client.local_distribution_active);

  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_SEND_PDU &&
         hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  uint8_t expected[17] = {SMP_OP_IDENTITY_INFORMATION};
  memcpy(expected + 1, irk, 16);
  check_smp_write(0, expected, sizeof(expected));
  append_completion();
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);

  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_SEND_PDU &&
         hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  const uint8_t address[] =
    {SMP_OP_IDENTITY_ADDRESS_INFORMATION, 1, 6, 5, 4, 3, 2, 1};
  check_smp_write(1, address, sizeof(address));
  append_completion();
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);

  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_SEND_PDU);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT &&
         client.state == HCI_SMP_RESPONDER_CLIENT_DISTRIBUTING);
  memset(expected, 0, sizeof(expected));
  expected[0] = SMP_OP_SIGNING_INFORMATION;
  memcpy(expected + 1, csrk, 16);
  check_smp_write(2, expected, sizeof(expected));

  append_completion();
  uint8_t peer_irk_pdu[17] = {SMP_OP_IDENTITY_INFORMATION};
  memset(peer_irk_pdu + 1, 0x33, 16);
  append_smp(peer_irk_pdu, sizeof(peer_irk_pdu));
  const uint8_t peer_address[] =
    {SMP_OP_IDENTITY_ADDRESS_INFORMATION, 0, 9, 8, 7, 6, 5, 4};
  append_smp(peer_address, sizeof(peer_address));
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_ENCRYPTED_ACTION &&
         client.state == HCI_SMP_RESPONDER_CLIENT_ENCRYPTED &&
         client.identity_irk_received &&
         client.received_key_mask == SMP_DIST_IDENTITY_KEY &&
         client.peer_irk[0] == 0x33 && client.peer_identity_address[0] == 9);
  assert(!hci_smp_responder_client_uninitialize(&client));

  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  memset(&tx, 0, sizeof(tx));
  memset(&client, 0, sizeof(client));
  assert(!hci_transport_initialize(&transport, &ops));
  assert(!hci_acl_tx_initialize(&tx, &transport, 128, 4));
  const struct hci_smp_responder_client_config_s identity_only =
    {responder_address, initiator_address, SMP_IO_NO_INPUT_OUTPUT,
     SMP_AUTH_SC, 0, false, 0, SMP_DIST_IDENTITY_KEY, irk, NULL};
  assert(!hci_smp_responder_client_initialize(
           &client, &tx, 0x345, &identity_only));
  client.responder.local_pairing.responder_key_distribution =
    SMP_DIST_IDENTITY_KEY;
  client.state = HCI_SMP_RESPONDER_CLIENT_WAIT_ENCRYPTION;
  append_encryption_change(0x345, 0, 1);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT &&
         client.receive_after_local_send == false);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_SEND_PDU &&
         hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  append_completion();
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_WAIT);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_SEND_PDU);
  assert(hci_smp_responder_client_step(&client, 1000, NULL, NULL) ==
         HCI_SMP_RESPONDER_CLIENT_ENCRYPTED_ACTION &&
         client.state == HCI_SMP_RESPONDER_CLIENT_ENCRYPTED);
  assert(!hci_smp_responder_client_uninitialize(&client));
}

int main(void)
{
  just_works_to_encryption();
  numeric_accept_and_prompt_gate();
  distribution_after_encryption();
  distribution_failure_erases_partial_keys();
  failures_routing_and_validation();
  local_key_distribution_then_receive();
  puts("SMP responder client tests passed.");
  return 0;
}
