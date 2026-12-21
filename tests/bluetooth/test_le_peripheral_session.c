/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_le_peripheral_session.h"
#include "drivers/bluetooth/smp_initiator.h"

struct write_record_s
{
  uint8_t bytes[300];
  size_t length;
};

struct model_s
{
  uint8_t input[4096];
  size_t input_length, input_offset;
  struct write_record_s writes[64];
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

static size_t append(uint8_t *output, size_t offset,
                     const uint8_t *packet, size_t length)
{
  memcpy(output + offset, packet, length);
  return offset + length;
}

static size_t initialization(uint8_t *output)
{
  const uint8_t reset[] =
    {4, 0x0e, 4, 1, 0x03, 0x0c, 0};
  const uint8_t version[] =
    {4, 0x0e, 12, 1, 1, 0x10, 0, 9, 0x34, 0x12, 9, 0x0f, 0, 0x56, 0x78};
  uint8_t commands[71];
  memset(commands, 0, sizeof(commands));
  commands[0] = 4; commands[1] = 0x0e; commands[2] = 68;
  commands[3] = 1; commands[4] = 2; commands[5] = 0x10; commands[6] = 0;
  const uint8_t features[] =
    {4, 0x0e, 12, 1, 3, 0x10, 0, 0, 0, 0, 0, 0x40, 0, 0, 0};
  const uint8_t buffer[] =
    {4, 0x0e, 11, 1, 5, 0x10, 0, 0xfd, 3, 0, 8, 0, 0, 0};
  const uint8_t address[] =
    {4, 0x0e, 10, 1, 9, 0x10, 0, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
  const uint8_t set_mask[] = {4, 0x0e, 4, 1, 1, 0x0c, 0};
  const uint8_t le_mask[] = {4, 0x0e, 4, 1, 1, 0x20, 0};
  const uint8_t le_host[] = {4, 0x0e, 4, 1, 0x6d, 0x0c, 0};
  size_t length = 0;
  length = append(output, length, reset, sizeof(reset));
  length = append(output, length, version, sizeof(version));
  length = append(output, length, commands, sizeof(commands));
  length = append(output, length, features, sizeof(features));
  length = append(output, length, buffer, sizeof(buffer));
  length = append(output, length, address, sizeof(address));
  length = append(output, length, set_mask, sizeof(set_mask));
  length = append(output, length, le_mask, sizeof(le_mask));
  return append(output, length, le_host, sizeof(le_host));
}

static size_t advertising_replies(uint8_t *output, size_t length)
{
  const uint8_t opcodes[] = {0x06, 0x08, 0x09, 0x0a};
  for (unsigned int i = 0; i < sizeof(opcodes); i++)
    {
      const uint8_t reply[] = {4, 0x0e, 4, 1, opcodes[i], 0x20, 0};
      length = append(output, length, reply, sizeof(reply));
    }
  return length;
}

static size_t connection_event(uint8_t *output, size_t length, uint8_t status,
                               uint8_t role)
{
  const uint8_t event[] =
    {4, 0x3e, 19, 1, status, 0x45, 0x03, role, 0,
     1, 2, 3, 4, 5, 6, 0x18, 0, 0, 0, 0xfa, 0, 0};
  return append(output, length, event, sizeof(event));
}

static size_t rand_events(uint8_t *output, size_t length, unsigned int count)
{
  for (unsigned int i = 0; i < count; i++)
    {
      uint8_t event[] =
        {4, 0x0e, 12, 1, 0x18, 0x20, 0, 0, 1, 2, 3, 4, 5, 6, 7};
      for (unsigned int j = 0; j < 8; j++)
        {
          event[7 + j] = (uint8_t)(i * 19u + j * 13u + 1u);
        }
      length = append(output, length, event, sizeof(event));
    }
  return length;
}

static size_t completion_event(uint8_t *output, size_t length)
{
  const uint8_t event[] = {4, 0x13, 5, 1, 0x45, 0x03, 1, 0};
  return append(output, length, event, sizeof(event));
}

static size_t encryption_event(uint8_t *output, size_t length)
{
  const uint8_t event[] = {4, 0x08, 4, 0, 0x45, 0x03, 1};
  return append(output, length, event, sizeof(event));
}

static size_t disconnection_event(uint8_t *output, size_t length)
{
  const uint8_t event[] = {4, 0x05, 4, 0, 0x45, 0x03, 0x13};
  return append(output, length, event, sizeof(event));
}

static size_t command_status(uint8_t *output, size_t length, uint16_t opcode)
{
  const uint8_t event[] =
    {4, 0x0f, 4, 0, 1, (uint8_t)opcode, (uint8_t)(opcode >> 8)};
  return append(output, length, event, sizeof(event));
}

static size_t smp_packet(uint8_t *output, size_t offset,
                         const uint8_t *pdu, size_t length)
{
  uint8_t packet[9 + SMP_MAX_PDU];
  size_t l2cap = length + 4u;
  assert(length <= SMP_MAX_PDU && offset + sizeof(packet) <= 4096);
  packet[0] = 0x02; packet[1] = 0x45; packet[2] = 0x33;
  packet[3] = (uint8_t)l2cap; packet[4] = (uint8_t)(l2cap >> 8);
  packet[5] = (uint8_t)length; packet[6] = (uint8_t)(length >> 8);
  packet[7] = 6; packet[8] = 0;
  memcpy(packet + 9, pdu, length);
  memcpy(output + offset, packet, 9u + length);
  return 9u + length;
}

static size_t att_packet(uint8_t *output, size_t offset,
                         const uint8_t *pdu, size_t length)
{
  uint8_t packet[9 + ATT_MAX_PDU];
  size_t l2cap = length + 4u;
  assert(length <= ATT_MAX_PDU && offset + sizeof(packet) <= 4096);
  packet[0] = 0x02; packet[1] = 0x45; packet[2] = 0x33;
  packet[3] = (uint8_t)l2cap; packet[4] = (uint8_t)(l2cap >> 8);
  packet[5] = (uint8_t)length; packet[6] = (uint8_t)(length >> 8);
  packet[7] = 4; packet[8] = 0;
  memcpy(packet + 9, pdu, length);
  memcpy(output + offset, packet, 9u + length);
  return 9u + length;
}

static void sent_smp(unsigned int index, uint8_t *pdu, size_t *length)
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

struct peer_rng_s { uint64_t state; };

static int peer_random(void *argument, uint8_t *output, size_t length)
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

static const uint8_t event_mask[8] = {0x14, 0, 4, 2, 0, 0, 0, 0x20};
static const uint8_t le_event_mask[8] = {0x01, 0, 0, 0, 0, 0, 0, 0};
static const struct hci_controller_policy_s policy =
  {event_mask, le_event_mask, HCI_LE_HOST_SIMULTANEOUS};
static const struct hci_le_peripheral_session_config_s session_config =
  {SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC, 0, false, 0, 0, NULL, NULL};
static const struct hci_le_advertising_parameters_s advertising =
  {.interval_min = 0x20, .interval_max = 0x40,
   .type = HCI_LE_ADV_TYPE_CONNECTABLE_UNDIRECTED,
   .own_address_type = HCI_LE_OWN_ADDRESS_PUBLIC,
   .peer_address_type = HCI_LE_ADDRESS_PUBLIC,
   .peer_address = {0},
   .channel_map = HCI_LE_ADV_CHANNELS_ALL,
   .filter_policy = HCI_LE_ADV_FILTER_ACCEPT_ALL};

static void setup_transport(struct hci_transport_s *transport,
                            const uint8_t *input, size_t length)
{
  memset(&model, 0, sizeof(model));
  memset(transport, 0, sizeof(*transport));
  assert(length <= sizeof(model.input));
  memcpy(model.input, input, length);
  model.input_length = length;
  assert(!hci_transport_initialize(transport, &ops));
}

static int peer_step(struct hci_smp_initiator_s *initiator,
                     const uint8_t *input, size_t length, uint8_t *output,
                     size_t *output_length)
{
  assert(!hci_smp_initiator_submit(initiator, input, length));
  return hci_smp_initiator_step(initiator, output, SMP_MAX_PDU,
                                output_length);
}

static void start_session(
  struct hci_transport_s *transport,
  struct hci_le_peripheral_session_s *session)
{
  assert(!hci_le_peripheral_session_initialize(
           session, transport, &policy, &session_config, 1000, NULL, NULL));
  assert(!hci_le_peripheral_session_start(
           session, &advertising, NULL, 0, NULL, 0, 1000, NULL, NULL));
  assert(session->state == HCI_LE_PERIPHERAL_SESSION_ADVERTISING &&
         model.write_count == 13);
}

static void advance_to_connected(
  struct hci_transport_s *transport,
  struct hci_le_peripheral_session_s *session,
  const uint8_t *initial_input, size_t initial_length)
{
  uint8_t input[4096];
  memcpy(input, initial_input, initial_length);
  size_t length = advertising_replies(input, initial_length);
  length = connection_event(input, length, 0,
                                   HCI_LE_ROLE_PERIPHERAL);
  length = rand_events(input, length, 10);
  setup_transport(transport, input, length);
  start_session(transport, session);
  assert(hci_le_peripheral_session_step(session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_CONNECTED_ACTION &&
         session->state == HCI_LE_PERIPHERAL_SESSION_PAIRING &&
         session->handle == 0x345 && model.write_count == 23);
}

static void full_peripheral_lifecycle(void)
{
  uint8_t input[4096], output[SMP_MAX_PDU], pdu[SMP_MAX_PDU];
  size_t initial_length = initialization(input);
  struct hci_transport_s transport;
  struct hci_le_peripheral_session_s session;
  struct hci_smp_initiator_s initiator;
  struct peer_rng_s rng = {0x123456789abcdef0u};
  const struct hci_smp_address_s initiator_address =
    {0, {1, 2, 3, 4, 5, 6}};
  const struct hci_smp_address_s peer_address =
    {0, {0x66, 0x55, 0x44, 0x33, 0x22, 0x11}};
  const struct hci_smp_initiator_config_s peer_config =
    {initiator_address, peer_address, SMP_IO_NO_INPUT_OUTPUT, SMP_AUTH_SC,
     0, peer_random, &rng, false, 0, 0, NULL, NULL};
  assert(!hci_smp_initiator_initialize(&initiator, &peer_config));
  uint8_t request[SMP_MAX_PDU];
  size_t request_length, output_length, length;
  assert(!hci_smp_initiator_start(&initiator, request, sizeof(request),
                                  &request_length));
  advance_to_connected(&transport, &session, input, initial_length);

  size_t appended = smp_packet(input, 0, request, request_length);
  memcpy(model.input + model.input_length, input, appended);
  model.input_length += appended;
  int action = hci_le_peripheral_session_step(&session, 1000, NULL, NULL);
  assert(action == HCI_LE_PERIPHERAL_SESSION_SEND_PDU);
  action = hci_le_peripheral_session_step(&session, 1000, NULL, NULL);
  assert(action == HCI_LE_PERIPHERAL_SESSION_WAIT);
  sent_smp(23, pdu, &length);
  assert(peer_step(&initiator, pdu, length, output, &output_length) ==
         HCI_SMP_INITIATOR_SEND_PDU && output_length == 65);

  uint8_t input_tail[512];
  size_t tail = completion_event(input_tail, 0);
  tail += smp_packet(input_tail, tail, output, output_length);
  tail = rand_events(input_tail, tail, 4);
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_WAIT);
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_SEND_PDU &&
         hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_WAIT);
  sent_smp(28, pdu, &length);
  assert(peer_step(&initiator, pdu, length, output, &output_length) ==
         HCI_SMP_INITIATOR_SEND_PDU);

  tail = completion_event(input_tail, 0);
  tail += smp_packet(input_tail, tail, output, output_length);
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_WAIT);
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_SEND_PDU &&
         hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_WAIT);
  sent_smp(29, pdu, &length);
  assert(peer_step(&initiator, pdu, length, output, &output_length) ==
         HCI_SMP_INITIATOR_SEND_PDU);

  tail = completion_event(input_tail, 0);
  tail += smp_packet(input_tail, tail, output, output_length);
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_WAIT);
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_SEND_PDU &&
         hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_WAIT);
  sent_smp(30, pdu, &length);
  assert(peer_step(&initiator, pdu, length, output, &output_length) ==
         HCI_SMP_INITIATOR_SEND_PDU);

  tail = completion_event(input_tail, 0);
  tail += smp_packet(input_tail, tail, output, output_length);
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_WAIT);
  action = hci_le_peripheral_session_step(&session, 1000, NULL, NULL);
  assert(action == HCI_LE_PERIPHERAL_SESSION_SEND_PDU);
  action = hci_le_peripheral_session_step(&session, 1000, NULL, NULL);
  assert(action == HCI_LE_PERIPHERAL_SESSION_WAIT);
  sent_smp(31, pdu, &length);
  assert(peer_step(&initiator, pdu, length, output, &output_length) ==
         HCI_SMP_INITIATOR_START_ENCRYPTION);
  assert(!memcmp(initiator.ltk, session.smp.responder.ltk, 16));

  tail = completion_event(input_tail, 0);
  tail = encryption_event(input_tail, tail);
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_WAIT);
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_PAIRED_ACTION &&
         session.state == HCI_LE_PERIPHERAL_SESSION_ENCRYPTED);

  uint8_t service_uuid[2] = {0x34, 0x12};
  uint8_t declaration[] = {0x1a, 3, 0, 0x01, 0x12};
  uint8_t gatt_value[8] = "abc";
  struct hci_gatt_server_attribute_s gatt_attributes[3] =
    {
      {1, 2, {0x00, 0x28}, HCI_GATT_SERVER_PERMISSION_READ,
       service_uuid, 2, 2, 0, 0},
      {2, 2, {0x03, 0x28}, HCI_GATT_SERVER_PERMISSION_READ,
       declaration, sizeof(declaration), sizeof(declaration), 0, 0},
      {3, 2, {0x01, 0x12},
       HCI_GATT_SERVER_PERMISSION_READ | HCI_GATT_SERVER_PERMISSION_WRITE,
       gatt_value, 3, sizeof(gatt_value), 0, 0}
    };
  assert(!hci_le_peripheral_session_gatt_initialize(
           &session, 64, gatt_attributes, 3));
  uint8_t gatt_security;
  uint8_t gatt_key_size;
  assert(!hci_gatt_server_get_security(&session.gatt, &gatt_security,
                                       &gatt_key_size) &&
         gatt_security == HCI_GATT_SERVER_SECURITY_ENCRYPTED &&
         gatt_key_size == session.smp.responder.encryption_key_size);
  const uint8_t att_read[] = {ATT_OP_READ_REQUEST, 3, 0};
  tail = att_packet(input_tail, 0, att_read, sizeof(att_read));
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_GATT_ACTION &&
         session.gatt.result == HCI_GATT_SERVER_READ_COMPLETE &&
         session.gatt.state == HCI_GATT_SERVER_SENDING);
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_GATT_ACTION &&
         session.gatt.state == HCI_GATT_SERVER_WAITING);
  const struct write_record_s *reply =
    &model.writes[model.write_count - 1u];
  assert(reply->length == 13 && reply->bytes[7] == ATT_CID_FIXED &&
         reply->bytes[8] == 0 && reply->bytes[9] == ATT_OP_READ_RESPONSE &&
         reply->bytes[10] == 'a' && reply->bytes[12] == 'c');
  tail = completion_event(input_tail, 0);
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_GATT_ACTION &&
         session.gatt.state == HCI_GATT_SERVER_WAITING);
  const uint8_t notification = 0x7a;
  assert(!hci_le_peripheral_session_notify(
           &session, 3, &notification, 1, false));
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_GATT_ACTION);
  reply = &model.writes[model.write_count - 1u];
  assert(reply->bytes[7] == ATT_CID_FIXED && reply->bytes[9] ==
         ATT_OP_NOTIFICATION && reply->bytes[10] == 3 &&
         reply->bytes[12] == 0x7a);
  tail = completion_event(input_tail, 0);
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_GATT_ACTION);

  tail = command_status(input_tail, 0, HCI_OP_DISCONNECT);
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(!hci_le_peripheral_session_disconnect(&session, 0x13, 1000, NULL,
                                               NULL));
  tail = disconnection_event(input_tail, 0);
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_DISCONNECTED_ACTION &&
         session.state == HCI_LE_PERIPHERAL_SESSION_IDLE &&
         session.acl_tx.identity == NULL && session.smp.identity == NULL &&
         session.gatt.identity == NULL &&
         session.smp.responder.ltk[0] == 0 && session.handle == 0);

  tail = advertising_replies(input_tail, 0);
  memcpy(model.input + model.input_length, input_tail, tail);
  model.input_length += tail;
  assert(!hci_le_peripheral_session_start(&session, &advertising, NULL, 0,
                                          NULL, 0, 1000, NULL, NULL));
  assert(hci_le_peripheral_session_uninitialize(&session) == -EBUSY);
  const uint8_t failed_stop[] = {4, 0x0e, 4, 1, 0x0a, 0x20, 0x0c};
  memcpy(model.input + model.input_length, failed_stop,
         sizeof(failed_stop));
  model.input_length += sizeof(failed_stop);
  assert(hci_le_peripheral_session_stop(&session, 1000, NULL, NULL) ==
         -EIO && session.state == HCI_LE_PERIPHERAL_SESSION_ADVERTISING);
  const uint8_t stop_reply[] = {4, 0x0e, 4, 1, 0x0a, 0x20, 0};
  memcpy(model.input + model.input_length, stop_reply, sizeof(stop_reply));
  model.input_length += sizeof(stop_reply);
  assert(!hci_le_peripheral_session_stop(&session, 1000, NULL, NULL) &&
         session.state == HCI_LE_PERIPHERAL_SESSION_IDLE);
  assert(!hci_le_peripheral_session_stop(&session, 1000, NULL, NULL));
  assert(!hci_smp_initiator_uninitialize(&initiator));
  assert(!hci_le_peripheral_session_uninitialize(&session) &&
         session.identity == NULL);
}

static void connection_failure_and_validation(void)
{
  uint8_t input[4096];
  size_t length = initialization(input);
  length = advertising_replies(input, length);
  length = connection_event(input, length, 0x3c, HCI_LE_ROLE_CENTRAL);
  struct hci_transport_s transport;
  struct hci_le_peripheral_session_s session;
  setup_transport(&transport, input, length);
  start_session(&transport, &session);
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_CONNECTION_FAILED_ACTION &&
         session.state == HCI_LE_PERIPHERAL_SESSION_IDLE &&
         session.connection_status == 0x3c &&
         session.acl_tx.identity == NULL);
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_WAIT &&
         session.state == HCI_LE_PERIPHERAL_SESSION_IDLE &&
         !transport.fault);
  assert(hci_le_peripheral_session_disconnect(&session, 0x13, 1000, NULL,
                                               NULL) == -EINVAL);
  assert(hci_le_peripheral_session_step(&session, 0, NULL, NULL) == -EINVAL);
  assert(!hci_le_peripheral_session_uninitialize(&session));

  assert(hci_le_peripheral_session_initialize(NULL, &transport, &policy,
         &session_config, 1000, NULL, NULL) == -EINVAL);
  memset(&session, 0, sizeof(session));
  struct hci_le_peripheral_session_config_s bad = session_config;
  bad.auth_req = SMP_AUTH_BONDING;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  bad = session_config; bad.io_capability = 5;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  bad = session_config; bad.auth_req = SMP_AUTH_SC | 0x40;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  bad = session_config; bad.auth_req = SMP_AUTH_SC | 2;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  bad = session_config; bad.auth_req = SMP_AUTH_SC | SMP_AUTH_KEYPRESS;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  bad = session_config; bad.auth_req = SMP_AUTH_SC | SMP_AUTH_CT2;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  bad = session_config;
  bad.initiator_key_distribution = SMP_DIST_ENCRYPTION_KEY;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  bad = session_config;
  bad.responder_key_distribution = SMP_DIST_ENCRYPTION_KEY;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  bad = session_config;
  bad.responder_key_distribution = SMP_DIST_IDENTITY_KEY;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  bad = session_config;
  bad.responder_key_distribution = SMP_DIST_SIGNING_KEY;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  const uint8_t local_irk[16] = {1};
  const uint8_t local_csrk[16] = {2};
  bad = session_config;
  bad.responder_key_distribution =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  bad.local_irk = local_irk;
  bad.local_csrk = local_csrk;
  length = initialization(input);
  setup_transport(&transport, input, length);
  assert(!hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL));
  assert(!hci_le_peripheral_session_uninitialize(&session));
  bad = session_config; bad.passkey_available = true; bad.passkey = 1000000;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  bad = session_config;
  bad.auth_req = SMP_AUTH_SC | SMP_AUTH_MITM;
  bad.io_capability = SMP_IO_NO_INPUT_OUTPUT;
  assert(hci_le_peripheral_session_initialize(&session, &transport, &policy,
         &bad, 1000, NULL, NULL) == -EINVAL);
  assert(hci_le_peripheral_session_step(NULL, 1000, NULL, NULL) == -ENODEV);
  assert(hci_le_peripheral_session_numeric_confirm(NULL, true) == -ENODEV);
  assert(hci_le_peripheral_session_uninitialize(NULL) == -ENODEV);

  size_t idle_length = initialization(input);
  idle_length = advertising_replies(input, idle_length);
  setup_transport(&transport, input, idle_length);
  start_session(&transport, &session);
  assert(hci_le_peripheral_session_step(&session, 100, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_WAIT &&
         session.state == HCI_LE_PERIPHERAL_SESSION_ADVERTISING &&
         !transport.fault);
  struct hci_le_advertising_parameters_s bad_advertising = advertising;
  bad_advertising.own_address_type = HCI_LE_OWN_ADDRESS_RANDOM;
  assert(hci_le_peripheral_session_uninitialize(&session) == -EBUSY);
  /* Stop through the normal command before trying the rejected start mode. */
  const uint8_t stop_reply[] = {4, 0x0e, 4, 1, 0x0a, 0x20, 0};
  memcpy(model.input + model.input_length, stop_reply, sizeof(stop_reply));
  model.input_length += sizeof(stop_reply);
  assert(!hci_le_peripheral_session_stop(&session, 1000, NULL, NULL));
  assert(hci_le_peripheral_session_start(&session, &bad_advertising, NULL, 0,
                                         NULL, 0, 1000, NULL, NULL) ==
         -EINVAL);
  assert(!hci_le_peripheral_session_uninitialize(&session));
}

static void pairing_failure_maps_to_failed(void)
{
  uint8_t input[4096];
  size_t initial_length = initialization(input);
  struct hci_transport_s transport;
  struct hci_le_peripheral_session_s session;
  advance_to_connected(&transport, &session, input, initial_length);
  const uint8_t malformed[] = {SMP_OP_PAIRING_REQUEST, 3, 0};
  size_t packet_length = smp_packet(input, 0, malformed, sizeof(malformed));
  memcpy(model.input + model.input_length, input, packet_length);
  model.input_length += packet_length;
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_SEND_PDU);
  assert(hci_le_peripheral_session_step(&session, 1000, NULL, NULL) ==
         HCI_LE_PERIPHERAL_SESSION_FAILED_ACTION &&
         session.state == HCI_LE_PERIPHERAL_SESSION_FAILED &&
         session.smp.failure_reason == SMP_ERROR_INVALID_PARAMETERS);
}

static void gatt_security_projection(void)
{
  struct hci_transport_s transport;
  struct hci_le_peripheral_session_s session;
  uint8_t value[1] = {1};
  const struct hci_gatt_server_attribute_s attribute =
    {1, 2, {0x00, 0x28}, HCI_GATT_SERVER_PERMISSION_READ,
     value, 1, 1, 0, 0};
  static const uint8_t methods[] =
    {HCI_SMP_RESPONDER_METHOD_JUST_WORKS,
     HCI_SMP_RESPONDER_METHOD_NUMERIC_COMPARISON,
     HCI_SMP_RESPONDER_METHOD_PASSKEY_DISPLAY,
     HCI_SMP_RESPONDER_METHOD_PASSKEY_ENTRY};
  static const uint8_t levels[] =
    {HCI_GATT_SERVER_SECURITY_ENCRYPTED,
     HCI_GATT_SERVER_SECURITY_AUTHENTICATED,
     HCI_GATT_SERVER_SECURITY_AUTHENTICATED,
     HCI_GATT_SERVER_SECURITY_AUTHENTICATED};
  uint8_t dummy = 0;
  setup_transport(&transport, &dummy, 0);
  memset(&session, 0, sizeof(session));
  assert(!hci_acl_tx_initialize(&session.acl_tx, &transport, 128, 4));
  session.identity = &session;
  session.transport = &transport;
  session.handle = 0x345;
  session.state = HCI_LE_PERIPHERAL_SESSION_ENCRYPTED;
  for (unsigned int i = 0; i < sizeof(methods); i++)
    {
      session.smp.responder.method = methods[i];
      session.smp.responder.encryption_key_size = 16;
      assert(!hci_le_peripheral_session_gatt_initialize(
               &session, 64, &attribute, 1));
      uint8_t level;
      uint8_t key_size;
      assert(!hci_gatt_server_get_security(&session.gatt, &level, &key_size) &&
             level == levels[i] && key_size == 16);
      assert(!hci_gatt_server_uninitialize(&session.gatt));
    }
  session.smp.responder.method = HCI_SMP_RESPONDER_METHOD_NONE;
  session.smp.responder.encryption_key_size = 16;
  assert(hci_le_peripheral_session_gatt_initialize(
           &session, 64, &attribute, 1) == -EPROTO &&
         session.gatt.identity == NULL);
  session.smp.responder.method = HCI_SMP_RESPONDER_METHOD_JUST_WORKS;
  session.smp.responder.encryption_key_size = 6;
  assert(hci_le_peripheral_session_gatt_initialize(
           &session, 64, &attribute, 1) == -EINVAL &&
         session.gatt.identity == NULL);
  assert(!hci_acl_tx_uninitialize(&session.acl_tx));
}

int main(void)
{
  full_peripheral_lifecycle();
  connection_failure_and_validation();
  gatt_security_projection();
  pairing_failure_maps_to_failed();
  puts("HCI LE peripheral session tests passed.");
  return 0;
}
