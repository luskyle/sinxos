/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/gatt_client.h"

struct write_record_s
{
  uint8_t bytes[600];
  size_t length;
};

struct model_s
{
  const uint8_t *input;
  size_t input_length, input_offset;
  struct write_record_s writes[16];
  unsigned int write_count;
  uint64_t now;
};

static struct model_s model;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && timeout_us >= 1 && timeout_us <= 1000000);
  assert(model.write_count < sizeof(model.writes) / sizeof(model.writes[0]));
  assert(count <= sizeof(model.writes[0].bytes));
  memcpy(model.writes[model.write_count].bytes, bytes, count);
  model.writes[model.write_count].length = count;
  model.write_count++;
  return 0;
}

static int mread(void *context, uint8_t *bytes, size_t count,
                 unsigned int timeout_us)
{
  assert(context == &model && bytes != NULL && count == 1 &&
         timeout_us >= 1 && timeout_us <= 1000000);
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

static void setup(struct hci_transport_s *transport,
                  struct hci_acl_tx_s *tx,
                  struct hci_gatt_client_s *client,
                  uint16_t tx_mtu, uint16_t credits, uint16_t local_mtu,
                  const uint8_t *input, size_t input_length)
{
  memset(&model, 0, sizeof(model));
  model.input = input;
  model.input_length = input_length;
  memset(transport, 0, sizeof(*transport));
  memset(tx, 0, sizeof(*tx));
  memset(client, 0, sizeof(*client));
  assert(!hci_transport_initialize(transport, &ops));
  assert(!hci_acl_tx_initialize(tx, transport, tx_mtu, credits));
  assert(!hci_gatt_client_initialize(client, tx, 0x123, local_mtu));
}

static void check_write(unsigned int index, uint8_t pb, uint16_t length,
                        const uint8_t *payload)
{
  const struct write_record_s *write = &model.writes[index];
  uint16_t header = (uint16_t)(0x123u | ((uint16_t)pb << 12));
  assert(write->length == HCI_H4_ACL_HEADER_SIZE + length);
  assert(write->bytes[0] == 0x02 && write->bytes[1] == (uint8_t)header &&
         write->bytes[2] == (uint8_t)(header >> 8) &&
         write->bytes[3] == (uint8_t)length &&
         write->bytes[4] == (uint8_t)(length >> 8));
  assert(!memcmp(write->bytes + 5, payload, length));
}

static void successful_exchange(void)
{
  const uint8_t input[] =
    {4, 0x13, 5, 1, 0x23, 1, 2, 0,
     2, 0x23, 0x21, 5, 0, 3, 0, 4, 0, 3,
     2, 0x23, 0x11, 2, 0, 0x30, 0};
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 5, 2, 64, input, sizeof(input));
  assert(hci_gatt_client_pump(&client, 100) == 0);
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         client.result == HCI_GATT_CLIENT_NONE);
  assert(hci_gatt_client_exchange_mtu(&client) == -EBUSY);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(client.state == HCI_GATT_CLIENT_SENDING);
  const uint8_t first[] = {3, 0, 4, 0, 2};
  check_write(0, HCI_ACL_PB_FIRST_FLUSHABLE, 5, first);
  assert(hci_gatt_client_pump(&client, 100) == 1 &&
         client.state == HCI_GATT_CLIENT_WAITING);
  const uint8_t second[] = {0x40, 0};
  check_write(1, HCI_ACL_PB_CONTINUATION, 2, second);

  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.state == HCI_GATT_CLIENT_WAITING &&
         tx.flow.available_packets == 2 && tx.slots[0].active == false);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.state == HCI_GATT_CLIENT_WAITING);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_MTU_COMPLETE &&
         client.peer_mtu == 48 && client.mtu == 48 &&
         client.error_code == 0);
  assert(hci_gatt_client_receive(&client, 100, NULL, NULL, &received) ==
         -ETIMEDOUT);
}

static void error_response_and_restart(void)
{
  const uint8_t input[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0,
     2, 0x23, 0x31, 9, 0, 5, 0, 4, 0, 1, 2, 0, 0, 0x12};
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, input, sizeof(input));
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1 &&
         client.state == HCI_GATT_CLIENT_WAITING);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         client.error_code == 0x12 && client.peer_mtu == 0 &&
         client.mtu == ATT_MIN_MTU);
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         client.result == HCI_GATT_CLIENT_NONE && client.error_code == 0);
}

static unsigned int event_calls;

static int event_callback(void *argument,
                          const struct hci_h4_event_packet_s *event)
{
  assert(argument == &model && event->event == 0x10);
  event_calls++;
  return 0;
}

static void credit_stall_and_events(void)
{
  const uint8_t completion[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0};
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received;
  setup(&transport, &tx, &client, 3, 1, 64, completion,
        sizeof(completion));
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1 &&
         client.state == HCI_GATT_CLIENT_SENDING);
  const uint8_t first[] = {3, 0, 4};
  check_write(0, HCI_ACL_PB_FIRST_FLUSHABLE, 3, first);
  assert(hci_gatt_client_pump(&client, 100) == 0 &&
         client.state == HCI_GATT_CLIENT_SENDING &&
         model.write_count == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.state == HCI_GATT_CLIENT_SENDING &&
         tx.flow.available_packets == 1);
  assert(hci_gatt_client_pump(&client, 100) == 1 &&
         client.state == HCI_GATT_CLIENT_SENDING);
  const uint8_t second[] = {0, 2, 0x40};
  check_write(1, HCI_ACL_PB_CONTINUATION, 3, second);
  model.input = completion;
  model.input_length = sizeof(completion);
  model.input_offset = 0;
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_pump(&client, 100) == 1 &&
         client.state == HCI_GATT_CLIENT_WAITING);
  const uint8_t third[] = {0};
  check_write(2, HCI_ACL_PB_CONTINUATION, 1, third);

  const uint8_t hardware[] = {4, 0x10, 1, 0x42};
  model.input = hardware;
  model.input_length = sizeof(hardware);
  model.input_offset = 0;
  event_calls = 0;
  assert(!hci_gatt_client_receive(&client, 1000, event_callback, &model,
                                  &received));
  assert(received && event_calls == 1 &&
         client.state == HCI_GATT_CLIENT_WAITING && !tx.fault);
  model.input_length = 0;
  model.input_offset = 0;
  assert(hci_gatt_client_receive(&client, 100, NULL, NULL, &received) ==
         -ETIMEDOUT && !received &&
         client.state == HCI_GATT_CLIENT_WAITING);
}

static void run_bad_response(const uint8_t *frame, size_t frame_length,
                             int expected)
{
  uint8_t packet[128];
  assert(sizeof(packet) >= 15 + frame_length);
  size_t length = 0;
  const uint8_t completion[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0};
  memcpy(packet + length, completion, sizeof(completion));
  length += sizeof(completion);
  packet[length++] = 0x02;
  packet[length++] = 0x23;
  packet[length++] = 0x31;
  packet[length++] = (uint8_t)frame_length;
  packet[length++] = (uint8_t)(frame_length >> 8);
  memcpy(packet + length, frame, frame_length);
  length += frame_length;
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, packet, length);
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         expected);
  assert(client.state == HCI_GATT_CLIENT_FAULT && tx.fault);
}

static void protocol_faults(void)
{
  const uint8_t unexpected[] = {3, 0, 4, 0, 0x0a, 1, 0};
  const uint8_t wrong_cid[] = {3, 0, 0x40, 0, 3, 0x30, 0};
  const uint8_t low_mtu[] = {3, 0, 4, 0, 3, 0x16, 0};
  const uint8_t wrong_error[] = {5, 0, 4, 0, 1, 0x0a, 0, 0, 0x12};
  const uint8_t bad_length[] = {4, 0, 4, 0, 1, 2, 0, 0, 0x12};
  run_bad_response(unexpected, sizeof(unexpected), -EPROTO);
  run_bad_response(wrong_cid, sizeof(wrong_cid), -EPROTONOSUPPORT);
  run_bad_response(low_mtu, sizeof(low_mtu), -EPROTO);
  run_bad_response(wrong_error, sizeof(wrong_error), -EPROTO);
  run_bad_response(bad_length, sizeof(bad_length), -EPROTO);

  const uint8_t hardware[] = {4, 0x10, 1, 0x42};
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, hardware, sizeof(hardware));
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -ENOMSG && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);
  assert(hci_gatt_client_exchange_mtu(&client) == -EUCLEAN);

  const uint8_t continuation[] = {2, 0x23, 0x11, 2, 0, 0, 0};
  setup(&transport, &tx, &client, 9, 2, 64, NULL, 0);
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  model.input = continuation;
  model.input_length = sizeof(continuation);
  model.input_offset = 0;
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);
}

static size_t service_input(uint8_t *output, const uint8_t *att,
                            size_t att_length)
{
  const uint8_t completion[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0};
  memcpy(output, completion, sizeof(completion));
  size_t offset = sizeof(completion);
  size_t l2cap_length = 4u + att_length;
  assert(l2cap_length <= 125u);
  output[offset++] = 2;
  output[offset++] = 0x23;
  output[offset++] = 0x31;
  output[offset++] = (uint8_t)l2cap_length;
  output[offset++] = (uint8_t)(l2cap_length >> 8);
  output[offset++] = (uint8_t)att_length;
  output[offset++] = (uint8_t)(att_length >> 8);
  output[offset++] = 4;
  output[offset++] = 0;
  memcpy(output + offset, att, att_length);
  return offset + att_length;
}

static size_t append_att_response(uint8_t *output, size_t offset,
                                  const uint8_t *att, size_t att_length)
{
  const uint8_t completion[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0};
  assert(att_length <= ATT_MAX_PDU);
  size_t l2cap_length = L2CAP_BASIC_HEADER_SIZE + att_length;
  assert(l2cap_length <= HCI_H4_ACL_MAX_PAYLOAD);
  memcpy(output + offset, completion, sizeof(completion));
  offset += sizeof(completion);
  output[offset++] = 0x02;
  output[offset++] = 0x23;
  output[offset++] = 0x31;
  output[offset++] = (uint8_t)l2cap_length;
  output[offset++] = (uint8_t)(l2cap_length >> 8);
  output[offset++] = (uint8_t)att_length;
  output[offset++] = (uint8_t)(att_length >> 8);
  output[offset++] = 4;
  output[offset++] = 0;
  memcpy(output + offset, att, att_length);
  return offset + att_length;
}

static void check_att_write(unsigned int index, const uint8_t *att,
                            size_t att_length)
{
  uint8_t frame[L2CAP_BASIC_HEADER_SIZE + ATT_MAX_PDU];
  size_t frame_length;
  assert(!l2cap_basic_encode(ATT_CID_FIXED, att, att_length, frame,
                             sizeof(frame), &frame_length));
  check_write(index, HCI_ACL_PB_COMPLETE, (uint16_t)frame_length, frame);
}

static void service_discovery_success(void)
{
  const uint8_t att[] =
    {9, 4, 1, 0, 0, 0x18, 0x10, 0, 1, 0x18};
  uint8_t input[128];
  size_t input_length = service_input(input, att, sizeof(att));
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 11, 2, 64, input, input_length);
  assert(!hci_gatt_client_discover_primary_services(&client, 1, 0x20));
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         client.transaction == 2 && client.result == HCI_GATT_CLIENT_NONE);
  assert(hci_gatt_client_discover_primary_services(&client, 1, 0x20) ==
         -EBUSY);
  assert(hci_gatt_client_pump(&client, 100) == 1 &&
         client.state == HCI_GATT_CLIENT_WAITING);
  const uint8_t request[] =
    {7, 0, 4, 0, 8, 1, 0, 0x20, 0, 0, 0x28};
  check_write(0, HCI_ACL_PB_COMPLETE, sizeof(request), request);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_SERVICES_COMPLETE &&
         client.service_count == 2);
  assert(client.services[0].start_handle == 1 &&
         client.services[0].end_handle == 0x000f &&
         client.services[0].uuid_length == 2 &&
         client.services[0].uuid[0] == 0x00 &&
         client.services[0].uuid[1] == 0x18);
  assert(client.services[1].start_handle == 0x10 &&
         client.services[1].end_handle == 0x20 &&
         client.services[1].uuid[0] == 0x01 &&
         client.services[1].uuid[1] == 0x18);

  uint8_t uuid128[20] = {9, 18, 5, 0};
  for (unsigned int i = 0; i < 16; i++) uuid128[4 + i] = (uint8_t)i;
  input_length = service_input(input, uuid128, sizeof(uuid128));
  setup(&transport, &tx, &client, 11, 2, 64, input, input_length);
  assert(!hci_gatt_client_discover_primary_services(&client, 1, 0x30));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE && client.service_count == 1 &&
         client.services[0].start_handle == 5 &&
         client.services[0].end_handle == 0x30 &&
         client.services[0].uuid_length == 16 &&
         client.services[0].uuid[15] == 15);

  const uint8_t not_found[] = {1, 8, 0, 0, 0x0a};
  input_length = service_input(input, not_found, sizeof(not_found));
  setup(&transport, &tx, &client, 11, 2, 64, input, input_length);
  assert(!hci_gatt_client_discover_primary_services(&client, 1, 0x20));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         client.error_code == 0x0a && client.service_count == 0);
}

static void run_bad_service_response(const uint8_t *att, size_t att_length,
                                     int expected)
{
  uint8_t input[128];
  size_t length = service_input(input, att, att_length);
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 11, 2, 64, input, length);
  assert(!hci_gatt_client_discover_primary_services(&client, 1, 0x20));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         expected);
  assert(client.state == HCI_GATT_CLIENT_FAULT &&
         client.service_count == 0 && tx.fault);
}

static void service_discovery_faults(void)
{
  const uint8_t bad_entry_length[] =
    {9, 5, 1, 0, 0, 0x18, 0, 0x10, 0, 1, 0x18, 0};
  const uint8_t unordered[] =
    {9, 4, 0x10, 0, 0, 0x18, 1, 0, 1, 0x18};
  const uint8_t outside[] =
    {9, 4, 0x30, 0, 0, 0x18};
  const uint8_t wrong_opcode[] = {3, 0x30, 0};
  const uint8_t wrong_error[] = {1, 0x0a, 0, 0, 0x12};
  uint8_t too_many[2 + 9 * 4];
  too_many[0] = 9; too_many[1] = 4;
  for (unsigned int i = 0; i < 9; i++)
    {
      too_many[2 + i * 4] = (uint8_t)(i + 1);
      too_many[3 + i * 4] = 0;
      too_many[4 + i * 4] = 0;
      too_many[5 + i * 4] = 0x18;
    }
  run_bad_service_response(bad_entry_length, sizeof(bad_entry_length),
                           -EPROTO);
  run_bad_service_response(unordered, sizeof(unordered), -EPROTO);
  run_bad_service_response(outside, sizeof(outside), -EPROTO);
  run_bad_service_response(wrong_opcode, sizeof(wrong_opcode), -EPROTO);
  run_bad_service_response(wrong_error, sizeof(wrong_error), -EPROTO);
  run_bad_service_response(too_many, sizeof(too_many), -ENOSPC);

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  setup(&transport, &tx, &client, 9, 2, 64, NULL, 0);
  assert(hci_gatt_client_discover_primary_services(&client, 0, 1) ==
         -EINVAL);
  assert(hci_gatt_client_discover_primary_services(&client, 2, 1) ==
         -EINVAL);
}

static void characteristic_discovery_success(void)
{
  const uint8_t att[] =
    {9, 7, 2, 0, 0x0a, 3, 0, 0, 0x2a,
     5, 0, 0x10, 6, 0, 1, 0x2a};
  uint8_t input[160];
  size_t input_length = service_input(input, att, sizeof(att));
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 11, 2, 64, input, input_length);
  assert(!hci_gatt_client_discover_characteristics(&client, 1, 0x20));
  assert(hci_gatt_client_discover_characteristics(&client, 1, 0x20) ==
         -EBUSY);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  const uint8_t request[] =
    {7, 0, 4, 0, 8, 1, 0, 0x20, 0, 3, 0x28};
  check_write(0, HCI_ACL_PB_COMPLETE, sizeof(request), request);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_CHARACTERISTICS_COMPLETE &&
         client.characteristic_count == 2 && client.service_count == 0);
  assert(client.characteristics[0].declaration_handle == 2 &&
         client.characteristics[0].value_handle == 3 &&
         client.characteristics[0].properties == 0x0a &&
         client.characteristics[0].uuid_length == 2 &&
         client.characteristics[0].uuid[0] == 0 &&
         client.characteristics[0].uuid[1] == 0x2a);
  assert(client.characteristics[1].declaration_handle == 5 &&
         client.characteristics[1].value_handle == 6 &&
         client.characteristics[1].properties == 0x10 &&
         client.characteristics[1].uuid[0] == 1);

  uint8_t uuid128[23] = {9, 21, 0x10, 0, 0x12, 0x11, 0};
  for (unsigned int i = 0; i < 16; i++) uuid128[7 + i] = (uint8_t)i;
  input_length = service_input(input, uuid128, sizeof(uuid128));
  setup(&transport, &tx, &client, 11, 2, 64, input, input_length);
  assert(!hci_gatt_client_discover_characteristics(&client, 1, 0x30));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.characteristic_count == 1 &&
         client.characteristics[0].declaration_handle == 0x10 &&
         client.characteristics[0].value_handle == 0x11 &&
         client.characteristics[0].uuid_length == 16 &&
         client.characteristics[0].uuid[15] == 15);

  const uint8_t not_found[] = {1, 8, 0, 0, 0x0a};
  input_length = service_input(input, not_found, sizeof(not_found));
  setup(&transport, &tx, &client, 11, 2, 64, input, input_length);
  assert(!hci_gatt_client_discover_characteristics(&client, 1, 0x20));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         client.error_code == 0x0a && client.characteristic_count == 0);
}

static void run_bad_characteristic_response(const uint8_t *att,
                                             size_t att_length,
                                             uint16_t start_handle,
                                             int expected)
{
  uint8_t input[256];
  size_t length = service_input(input, att, att_length);
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 11, 2, 64, input, length);
  assert(!hci_gatt_client_discover_characteristics(&client, start_handle,
                                                   0x20));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         expected);
  assert(client.state == HCI_GATT_CLIENT_FAULT &&
         client.characteristic_count == 0 && tx.fault);
}

static void characteristic_discovery_faults(void)
{
  const uint8_t bad_entry_length[] =
    {9, 6, 2, 0, 0x0a, 3, 0, 0};
  const uint8_t bad_value_handle[] =
    {9, 7, 2, 0, 0x0a, 4, 0, 0, 0x2a};
  const uint8_t value_outside[] =
    {9, 7, 0x20, 0, 0x0a, 0x21, 0, 0, 0x2a};
  const uint8_t outside[] =
    {9, 7, 2, 0, 0x0a, 3, 0, 0, 0x2a};
  const uint8_t unordered[] =
    {9, 7, 5, 0, 0x0a, 6, 0, 0, 0x2a,
     2, 0, 0x0a, 3, 0, 1, 0x2a};
  const uint8_t wrong_opcode[] = {3, 0x30, 0};
  const uint8_t wrong_error[] = {1, 0x0a, 0, 0, 0x12};
  uint8_t too_many[2 + 17 * 7];
  too_many[0] = 9; too_many[1] = 7;
  for (unsigned int i = 0; i < 17; i++)
    {
      uint16_t handle = (uint16_t)(2u + i * 3u);
      too_many[2 + i * 7] = (uint8_t)handle;
      too_many[3 + i * 7] = (uint8_t)(handle >> 8);
      too_many[4 + i * 7] = 2;
      too_many[5 + i * 7] = (uint8_t)(handle + 1u);
      too_many[6 + i * 7] = (uint8_t)((handle + 1u) >> 8);
      too_many[7 + i * 7] = 0;
      too_many[8 + i * 7] = 0x2a;
    }
  run_bad_characteristic_response(bad_entry_length,
                                  sizeof(bad_entry_length), 1, -EPROTO);
  run_bad_characteristic_response(bad_value_handle,
                                  sizeof(bad_value_handle), 1, -EPROTO);
  run_bad_characteristic_response(value_outside, sizeof(value_outside), 1,
                                  -EPROTO);
  run_bad_characteristic_response(outside, sizeof(outside), 5, -EPROTO);
  run_bad_characteristic_response(unordered, sizeof(unordered), 1, -EPROTO);
  run_bad_characteristic_response(wrong_opcode, sizeof(wrong_opcode),
                                  1, -EPROTO);
  run_bad_characteristic_response(wrong_error, sizeof(wrong_error), 1,
                                  -EPROTO);
  run_bad_characteristic_response(too_many, sizeof(too_many), 1, -ENOSPC);

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  setup(&transport, &tx, &client, 9, 2, 64, NULL, 0);
  assert(hci_gatt_client_discover_characteristics(&client, 0, 1) ==
         -EINVAL);
  assert(hci_gatt_client_discover_characteristics(&client, 2, 1) ==
         -EINVAL);
}

static void descriptor_discovery_success(void)
{
  const uint8_t att[] =
    {5, 1, 11, 0, 2, 0x29, 12, 0, 1, 0x29};
  uint8_t input[160];
  size_t input_length = service_input(input, att, sizeof(att));
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(!hci_gatt_client_discover_descriptors(&client, 11, 15));
  assert(hci_gatt_client_discover_descriptors(&client, 11, 15) == -EBUSY);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  const uint8_t request[] =
    {5, 0, 4, 0, 4, 11, 0, 15, 0};
  check_write(0, HCI_ACL_PB_COMPLETE, sizeof(request), request);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_DESCRIPTORS_COMPLETE &&
         client.descriptor_count == 2 && client.characteristic_count == 0);
  assert(client.descriptors[0].handle == 11 &&
         client.descriptors[0].uuid_length == 2 &&
         client.descriptors[0].uuid[0] == 2 &&
         client.descriptors[0].uuid[1] == 0x29 &&
         client.descriptors[1].handle == 12 &&
         client.descriptors[1].uuid[1] == 0x29);

  uint8_t format2[20] = {5, 2, 0x20, 0};
  for (unsigned int i = 0; i < 16; i++) format2[4 + i] = (uint8_t)i;
  input_length = service_input(input, format2, sizeof(format2));
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(!hci_gatt_client_discover_descriptors(&client, 0x10, 0x30));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE && client.descriptor_count == 1 &&
         client.descriptors[0].handle == 0x20 &&
         client.descriptors[0].uuid_length == 16 &&
         client.descriptors[0].uuid[15] == 15);

  const uint8_t not_found[] = {1, 4, 0, 0, 0x0a};
  input_length = service_input(input, not_found, sizeof(not_found));
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(!hci_gatt_client_discover_descriptors(&client, 11, 15));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         client.error_code == 0x0a && client.descriptor_count == 0);
}

static void run_bad_descriptor_response(const uint8_t *att,
                                        size_t att_length, uint16_t start,
                                        int expected)
{
  uint8_t input[256];
  size_t length = service_input(input, att, att_length);
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, input, length);
  assert(!hci_gatt_client_discover_descriptors(&client, start, 15));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         expected);
  assert(client.state == HCI_GATT_CLIENT_FAULT &&
         client.descriptor_count == 0 && tx.fault);
}

static void descriptor_discovery_faults(void)
{
  const uint8_t bad_format[] = {5, 3, 11, 0, 2, 0x29};
  const uint8_t below_start[] = {5, 1, 3, 0, 2, 0x29};
  const uint8_t unordered[] =
    {5, 1, 12, 0, 2, 0x29, 11, 0, 1, 0x29};
  const uint8_t wrong_opcode[] = {3, 4, 0};
  const uint8_t wrong_error[] = {1, 8, 0, 0, 0x12};
  uint8_t too_many[2 + 17 * 4];
  too_many[0] = 5; too_many[1] = 1;
  for (unsigned int i = 0; i < 17; i++)
    {
      too_many[2 + i * 4] = (uint8_t)(i + 1);
      too_many[3 + i * 4] = 0;
      too_many[4 + i * 4] = 2;
      too_many[5 + i * 4] = 0x29;
    }
  run_bad_descriptor_response(bad_format, sizeof(bad_format), 11, -EPROTO);
  run_bad_descriptor_response(below_start, sizeof(below_start), 5, -EPROTO);
  run_bad_descriptor_response(unordered, sizeof(unordered), 5, -EPROTO);
  run_bad_descriptor_response(too_many, sizeof(too_many), 1, -ENOSPC);
  run_bad_descriptor_response(wrong_opcode, sizeof(wrong_opcode), 11,
                              -EPROTO);
  run_bad_descriptor_response(wrong_error, sizeof(wrong_error), 11, -EPROTO);

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  setup(&transport, &tx, &client, 9, 2, 64, NULL, 0);
  assert(hci_gatt_client_discover_descriptors(&client, 0, 1) == -EINVAL);
  assert(hci_gatt_client_discover_descriptors(&client, 2, 1) == -EINVAL);
}

static void read_attribute_basic_and_error(void)
{
  const uint8_t read_response[] = {0x0b, 0x11, 0x22};
  uint8_t input[128];
  size_t input_length = service_input(input, read_response,
                                       sizeof(read_response));
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(client.mtu == ATT_MIN_MTU);
  assert(hci_gatt_client_read_attribute(&client, 0) == -EINVAL);
  assert(!hci_gatt_client_read_attribute(&client, 0x12));
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         client.value_handle == 0x12);
  assert(hci_gatt_client_read_attribute(&client, 0x12) == -EBUSY);
  assert(hci_gatt_client_pump(&client, 100) == 1 &&
         client.state == HCI_GATT_CLIENT_WAITING);
  const uint8_t request[] = {3, 0, 4, 0, 0x0a, 0x12, 0};
  check_write(0, HCI_ACL_PB_COMPLETE, sizeof(request), request);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_READ_COMPLETE &&
         client.value_handle == 0x12 && client.value_length == 2 &&
         client.value[0] == 0x11 && client.value[1] == 0x22);

  const uint8_t error[] = {1, 0x0a, 0x12, 0, 0x01};
  input_length = service_input(input, error, sizeof(error));
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(!hci_gatt_client_read_attribute(&client, 0x12));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         client.error_code == 1 && client.value_length == 0);

  const uint8_t wrong_response[] = {3, 0x30, 0};
  input_length = service_input(input, wrong_response, sizeof(wrong_response));
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(!hci_gatt_client_read_attribute(&client, 1));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);
}

static void read_negotiated_mtu_and_limit(void)
{
  uint8_t input[128];
  size_t offset = 0;
  const uint8_t mtu_completion[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0};
  const uint8_t mtu_response[] =
    {2, 0x23, 0x31, 7, 0, 3, 0, 4, 0, 3, 0x30, 0};
  memcpy(input + offset, mtu_completion, sizeof(mtu_completion));
  offset += sizeof(mtu_completion);
  memcpy(input + offset, mtu_response, sizeof(mtu_response));
  offset += sizeof(mtu_response);
  memcpy(input + offset, mtu_completion, sizeof(mtu_completion));
  offset += sizeof(mtu_completion);
  uint8_t att[48];
  att[0] = ATT_OP_READ_RESPONSE;
  for (unsigned int i = 0; i < 47; i++) att[1 + i] = (uint8_t)(i + 1);
  input[offset++] = 2;
  input[offset++] = 0x23;
  input[offset++] = 0x31;
  input[offset++] = 52;
  input[offset++] = 0;
  input[offset++] = 48;
  input[offset++] = 0;
  input[offset++] = 4;
  input[offset++] = 0;
  memcpy(input + offset, att, sizeof(att));
  offset += sizeof(att);

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 7, 2, 64, input, offset);
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.mtu == 48 &&
         client.result == HCI_GATT_CLIENT_MTU_COMPLETE);
  assert(!hci_gatt_client_read_attribute(&client, 0x2345));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_READ_COMPLETE &&
         client.value_handle == 0x2345 && client.value_length == 47 &&
         client.value[0] == 1 && client.value[46] == 47);

  uint8_t too_large[49];
  too_large[0] = ATT_OP_READ_RESPONSE;
  memset(too_large + 1, 0x5a, 48);
  size_t input_length = service_input(input, too_large, sizeof(too_large));
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  client.mtu = 48;
  assert(!hci_gatt_client_read_attribute(&client, 1));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);
}

static void read_blob_basic_and_faults(void)
{
  const uint8_t response[] = {0x0d, 0xaa, 0xbb};
  uint8_t input[128];
  size_t input_length = service_input(input, response, sizeof(response));
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(hci_gatt_client_read_blob(&client, 0, 1) == -EINVAL);
  assert(!hci_gatt_client_read_blob(&client, 0x12, 0x0014));
  assert(client.state == HCI_GATT_CLIENT_SENDING);
  assert(hci_gatt_client_read_blob(&client, 0x12, 0x15) == -EBUSY);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  const uint8_t request[] =
    {5, 0, 4, 0, 0x0c, 0x12, 0, 0x14, 0};
  check_write(0, HCI_ACL_PB_COMPLETE, sizeof(request), request);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_READ_BLOB_COMPLETE &&
         client.value_handle == 0x12 && client.value_offset == 0x14 &&
         client.value_length == 2 && client.value[0] == 0xaa &&
         client.value[1] == 0xbb);

  const uint8_t error[] = {1, 0x0c, 0x12, 0, 0x07};
  input_length = service_input(input, error, sizeof(error));
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(!hci_gatt_client_read_blob(&client, 0x12, 0x14));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         client.error_code == 7 && client.value_length == 0);

  const uint8_t wrong[] = {0x0b, 1};
  input_length = service_input(input, wrong, sizeof(wrong));
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(!hci_gatt_client_read_blob(&client, 1, 0));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);

  uint8_t large[24];
  large[0] = ATT_OP_READ_BLOB_RESPONSE;
  memset(large + 1, 0x5a, 23);
  input_length = service_input(input, large, sizeof(large));
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(!hci_gatt_client_read_blob(&client, 1, 0));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);
}

static void write_attribute_basic_and_limits(void)
{
  const uint8_t response[] = {0x13};
  uint8_t input[128];
  size_t input_length = service_input(input, response, sizeof(response));
  const uint8_t value[] = {0xaa, 0xbb};
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, input, input_length);
  assert(client.mtu == ATT_MIN_MTU);
  assert(hci_gatt_client_write_attribute(&client, 0, value, 1) == -EINVAL);
  assert(hci_gatt_client_write_attribute(&client, 1, NULL, 1) == -EINVAL);
  assert(!hci_gatt_client_write_attribute(&client, 0x12, value,
                                          sizeof(value)));
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         client.write_handle == 0 && client.write_length == 0 &&
         client.pending_write_handle == 0x12 &&
         client.pending_write_length == 2);
  assert(hci_gatt_client_write_attribute(&client, 0x12, value, 1) == -EBUSY);
  assert(hci_gatt_client_pump(&client, 100) == 1 &&
         client.state == HCI_GATT_CLIENT_WAITING);
  const uint8_t request[] =
    {5, 0, 4, 0, 0x12, 0x12, 0, 0xaa, 0xbb};
  check_write(0, HCI_ACL_PB_COMPLETE, sizeof(request), request);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_WRITE_COMPLETE &&
         client.write_handle == 0x12 && client.write_length == 2);

  uint8_t large[46];
  memset(large, 0x5a, sizeof(large));
  setup(&transport, &tx, &client, 9, 2, 64, NULL, 0);
  assert(client.mtu == ATT_MIN_MTU);
  assert(!hci_gatt_client_write_attribute(&client, 1, large, 20));
  assert(hci_gatt_client_write_attribute(&client, 1, large, 21) == -EBUSY &&
         client.state == HCI_GATT_CLIENT_SENDING);
  setup(&transport, &tx, &client, 9, 2, 64, NULL, 0);
  assert(hci_gatt_client_write_attribute(&client, 1, large, 21) == -ENOSPC &&
         client.state == HCI_GATT_CLIENT_IDLE);
  client.mtu = 48;
  assert(!hci_gatt_client_write_attribute(&client, 1, large, 45));
  setup(&transport, &tx, &client, 9, 2, 64, NULL, 0);
  client.mtu = 48;
  assert(hci_gatt_client_write_attribute(&client, 1, large, 46) == -ENOSPC &&
         client.state == HCI_GATT_CLIENT_IDLE);
}

static void write_attribute_faults(void)
{
  const uint8_t error[] = {1, 0x12, 0x12, 0, 0x03};
  const uint8_t wrong[] = {0x0b};
  const uint8_t malformed[] = {0x13, 0};
  uint8_t input[128];
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  const uint8_t value = 0xaa;

  size_t length = service_input(input, error, sizeof(error));
  setup(&transport, &tx, &client, 9, 2, 64, input, length);
  assert(!hci_gatt_client_write_attribute(&client, 0x12, &value, 1));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         client.error_code == 3 && client.write_handle == 0 &&
         client.write_length == 0);

  length = service_input(input, wrong, sizeof(wrong));
  setup(&transport, &tx, &client, 9, 2, 64, input, length);
  assert(!hci_gatt_client_write_attribute(&client, 1, &value, 1));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);

  length = service_input(input, malformed, sizeof(malformed));
  setup(&transport, &tx, &client, 9, 2, 64, input, length);
  assert(!hci_gatt_client_write_attribute(&client, 1, &value, 1));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);
}

static void notifications_and_confirmations(void)
{
  const uint8_t notification[] =
    {2, 0x23, 0x31, 9, 0, 5, 0, 4, 0, 0x1b, 0x22, 0, 0xaa, 0xbb};
  const uint8_t indication[] =
    {2, 0x23, 0x31, 9, 0, 5, 0, 4, 0, 0x1d, 0x22, 0, 0xaa, 0xbb};
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, notification,
        sizeof(notification));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(received && client.notification_valid &&
         !client.notification.indication &&
         client.notification.handle == 0x22 &&
         client.notification.value_length == 2 &&
         client.notification.value[0] == 0xaa &&
         client.notification.value[1] == 0xbb);
  model.input = notification;
  model.input_length = sizeof(notification);
  model.input_offset = 0;
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EBUSY && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);

  setup(&transport, &tx, &client, 9, 2, 64, notification,
        sizeof(notification));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_clear_notification(&client) &&
         !client.notification_valid &&
         client.notification.handle == 0);

  setup(&transport, &tx, &client, 9, 2, 64, indication,
        sizeof(indication));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.notification_valid && client.notification.indication);
  assert(hci_gatt_client_confirm_indication(&client) == 0);
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         !client.notification_valid);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_CONFIRMATION_SENT);
  const uint8_t confirmation[] = {1, 0, 4, 0, 0x1e};
  check_write(0, HCI_ACL_PB_COMPLETE, sizeof(confirmation), confirmation);
  assert(hci_gatt_client_confirm_indication(&client) == -EINVAL);

  const uint8_t sequence[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0,
     2, 0x23, 0x31, 9, 0, 5, 0, 4, 0, 0x1d, 0x22, 0, 0xaa, 0xbb,
     2, 0x23, 0x31, 6, 0, 2, 0, 4, 0, 0x0b, 0x33};
  setup(&transport, &tx, &client, 9, 2, 64, sequence, sizeof(sequence));
  assert(!hci_gatt_client_read_attribute(&client, 1));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_WAITING &&
         client.notification_valid && client.notification.indication &&
         hci_gatt_client_confirm_indication(&client) == -EBUSY);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_READ_COMPLETE);
  assert(!hci_gatt_client_confirm_indication(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1 &&
         client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_CONFIRMATION_SENT);

  uint8_t oversized[33] =
    {2, 0x23, 0x31, 28, 0, 24, 0, 4, 0, 0x1b, 0x22, 0};
  memset(oversized + 12, 0x5a, 21);
  setup(&transport, &tx, &client, 9, 2, 64, oversized,
        sizeof(oversized));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);

  const uint8_t zero_handle[] =
    {2, 0x23, 0x31, 7, 0, 3, 0, 4, 0, 0x1b, 0, 0};
  setup(&transport, &tx, &client, 9, 2, 64, zero_handle,
        sizeof(zero_handle));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO && client.state == HCI_GATT_CLIENT_FAULT && tx.fault);

  assert(hci_gatt_client_clear_notification(NULL) == -ENODEV);
  assert(hci_gatt_client_confirm_indication(NULL) == -ENODEV);
}

static void subscription_write_and_preservation(void)
{
  const uint8_t response[] = {0x13};
  uint8_t input[128];
  size_t saved = service_input(input, response, sizeof(response));
  size_t offset = saved;
  const uint8_t completion[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0};
  const uint8_t error[] =
    {2, 0x23, 0x31, 9, 0, 5, 0, 4, 0, 1, 0x12, 0x29, 0, 3};
  memcpy(input + offset, completion, sizeof(completion));
  offset += sizeof(completion);
  memcpy(input + offset, error, sizeof(error));
  offset += sizeof(error);
  memcpy(input + offset, input, saved);
  offset += saved;

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, input, offset);
  assert(hci_gatt_client_subscribe(&client, 0, true, false) == -EINVAL);
  assert(!hci_gatt_client_subscribe(&client, 0x29, true, false));
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         !client.subscription_active);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  const uint8_t request[] =
    {5, 0, 4, 0, 0x12, 0x29, 0, 1, 0};
  check_write(0, HCI_ACL_PB_COMPLETE, sizeof(request), request);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.subscription_active && client.subscription_handle == 0x29 &&
         client.subscription_mask == 1);

  assert(!hci_gatt_client_subscribe(&client, 0x29, true, true));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         client.error_code == 3 && client.subscription_active &&
         client.subscription_handle == 0x29 && client.subscription_mask == 1);

  assert(!hci_gatt_client_subscribe(&client, 0x29, false, false));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         !client.subscription_active && client.subscription_handle == 0x29 &&
         client.subscription_mask == 0);

  uint8_t indication_input[128];
  size_t indication_length = service_input(indication_input, response,
                                            sizeof(response));
  setup(&transport, &tx, &client, 9, 2, 64, indication_input,
        indication_length);
  assert(!hci_gatt_client_subscribe(&client, 0x29, false, true));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.subscription_active && client.subscription_mask == 2);
}

static void long_read_two_chunks_and_errors(void)
{
  const uint8_t completion[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0};
  uint8_t input[160];
  size_t offset = 0;
  memcpy(input + offset, completion, sizeof(completion)); offset += 8;
  input[offset++] = 2; input[offset++] = 0x23; input[offset++] = 0x31;
  input[offset++] = 27; input[offset++] = 0;
  input[offset++] = 23; input[offset++] = 0;
  input[offset++] = 4; input[offset++] = 0;
  input[offset++] = ATT_OP_READ_RESPONSE;
  for (unsigned int i = 1; i <= 22; i++) input[offset++] = (uint8_t)i;
  memcpy(input + offset, completion, sizeof(completion)); offset += 8;
  input[offset++] = 2; input[offset++] = 0x23; input[offset++] = 0x31;
  input[offset++] = 8; input[offset++] = 0;
  input[offset++] = 4; input[offset++] = 0;
  input[offset++] = 4; input[offset++] = 0;
  input[offset++] = ATT_OP_READ_BLOB_RESPONSE;
  input[offset++] = 23; input[offset++] = 24; input[offset++] = 25;

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, input, offset);
  assert(hci_gatt_client_read_long_start(&client, 0) == -EINVAL);
  assert(hci_gatt_client_read_long_continue(&client) == -EINVAL);
  assert(!hci_gatt_client_read_long_start(&client, 0x44));
  assert(client.long_read_active && client.long_read_handle == 0x44);
  assert(hci_gatt_client_read_long_continue(&client) == -EBUSY);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  const uint8_t first_request[] = {3, 0, 4, 0, 0x0a, 0x44, 0};
  check_write(0, HCI_ACL_PB_COMPLETE, sizeof(first_request), first_request);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_LONG_READ_CONTINUE &&
         client.long_read_active && client.long_read_length == 22 &&
         client.value_length == 0);
  assert(!hci_gatt_client_read_long_continue(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  const uint8_t blob_request[] =
    {5, 0, 4, 0, 0x0c, 0x44, 0, 22, 0};
  check_write(1, HCI_ACL_PB_COMPLETE, sizeof(blob_request), blob_request);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_LONG_READ_COMPLETE &&
         !client.long_read_active && client.value_handle == 0x44 &&
         client.value_length == 25 && client.value_offset == 0 &&
         client.value[0] == 1 && client.value[21] == 22 &&
         client.value[22] == 23 && client.value[24] == 25);
  assert(hci_gatt_client_read_long_continue(&client) == -EINVAL);

  uint8_t short_input[64];
  offset = 0;
  memcpy(short_input + offset, completion, sizeof(completion)); offset += 8;
  short_input[offset++] = 2; short_input[offset++] = 0x23;
  short_input[offset++] = 0x31; short_input[offset++] = 8;
  short_input[offset++] = 0; short_input[offset++] = 4;
  short_input[offset++] = 0; short_input[offset++] = 4;
  short_input[offset++] = 0; short_input[offset++] = 0x0b;
  short_input[offset++] = 1; short_input[offset++] = 2;
  short_input[offset++] = 3;
  setup(&transport, &tx, &client, 9, 2, 64, short_input, offset);
  assert(!hci_gatt_client_read_long_start(&client, 0x44));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.result == HCI_GATT_CLIENT_LONG_READ_COMPLETE &&
         client.value_length == 3 && client.value[2] == 3 &&
         !client.long_read_active);
}

static void long_write_reliable_busy_and_complete(void)
{
  uint8_t value[25];
  for (unsigned int i = 0; i < sizeof(value); i++)
    {
      value[i] = (uint8_t)(i + 1);
    }
  uint8_t input[1024];
  size_t input_length = 0;
  uint8_t response[ATT_MAX_PDU];
  size_t response_length;
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x44, 0,
                                   value, 18, response, sizeof(response),
                                   &response_length));
  input_length = append_att_response(input, input_length, response,
                                     response_length);
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x44, 18,
                                   value + 18, 7, response, sizeof(response),
                                   &response_length));
  input_length = append_att_response(input, input_length, response,
                                     response_length);
  assert(!att_encode_execute_write_response(response, sizeof(response),
                                            &response_length));
  input_length = append_att_response(input, input_length, response,
                                     response_length);

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 128, 2, 64, input, input_length);
  assert(hci_gatt_client_write_long_start(&client, 0, value, 1) == -EINVAL);
  assert(hci_gatt_client_write_long_start(&client, 0x44, NULL, 1) == -EINVAL);
  assert(hci_gatt_client_write_long_start(&client, 0x44, value, 0) == -EINVAL);
  assert(hci_gatt_client_write_long_start(&client, 0x44, value, 517) ==
         -ENOSPC);
  assert(hci_gatt_client_write_long_continue(&client) == -EINVAL);
  assert(hci_gatt_client_write_long_cancel(&client) == -EINVAL);
  client.long_read_active = true;
  assert(hci_gatt_client_write_long_start(&client, 0x44, value,
                                          sizeof(value)) == -EBUSY);
  client.long_read_active = false;

  assert(!hci_gatt_client_write_long_start(&client, 0x44, value,
                                           sizeof(value)));
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         client.transaction == 11 && client.long_write_active &&
         client.long_write_handle == 0x44 &&
         client.long_write_offset == 0 && client.long_write_length == 25 &&
         client.long_write_chunk_offset == 0 &&
         client.long_write_chunk_length == 18 &&
         !memcmp(client.long_write_value, value, sizeof(value)));
  assert(hci_gatt_client_write_long_continue(&client) == -EBUSY);
  assert(hci_gatt_client_write_long_cancel(&client) == -EBUSY);
  assert(hci_gatt_client_write_long_start(&client, 0x44, value,
                                          sizeof(value)) == -EBUSY);
  assert(hci_gatt_client_pump(&client, 100) == 1 &&
         client.state == HCI_GATT_CLIENT_WAITING);
  uint8_t request[ATT_MAX_PDU];
  size_t request_length;
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, 0x44, 0,
                                   value, 18, request, sizeof(request),
                                   &request_length));
  check_att_write(0, request, request_length);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_LONG_WRITE_CONTINUE &&
         client.long_write_active && client.long_write_offset == 18 &&
         client.long_write_chunk_offset == 0 &&
         client.long_write_chunk_length == 18 &&
         client.long_write_length == 25);

  const uint8_t one = 9;
  assert(hci_gatt_client_exchange_mtu(&client) == -EBUSY);
  assert(hci_gatt_client_discover_primary_services(&client, 1, 0x20) ==
         -EBUSY);
  assert(hci_gatt_client_discover_characteristics(&client, 1, 0x20) ==
         -EBUSY);
  assert(hci_gatt_client_discover_descriptors(&client, 1, 0x20) == -EBUSY);
  assert(hci_gatt_client_read_attribute(&client, 0x44) == -EBUSY);
  assert(hci_gatt_client_read_blob(&client, 0x44, 0) == -EBUSY);
  assert(hci_gatt_client_read_long_start(&client, 0x44) == -EBUSY);
  assert(hci_gatt_client_write_attribute(&client, 0x44, &one, 1) == -EBUSY);
  assert(hci_gatt_client_subscribe(&client, 0x29, true, false) == -EBUSY);
  assert(hci_gatt_client_write_long_start(&client, 0x44, value,
                                          sizeof(value)) == -EBUSY);
  client.notification_valid = true;
  client.notification.indication = true;
  assert(hci_gatt_client_confirm_indication(&client) == -EBUSY &&
         client.notification_valid);
  assert(!hci_gatt_client_clear_notification(&client));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.long_write_active && client.long_write_offset == 18 &&
         !client.pending_subscription && !client.subscription_active);

  assert(!hci_gatt_client_write_long_continue(&client));
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         client.transaction == 11 && client.long_write_chunk_offset == 18 &&
         client.long_write_chunk_length == 7);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, 0x44, 18,
                                   value + 18, 7, request, sizeof(request),
                                   &request_length));
  check_att_write(1, request, request_length);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_LONG_WRITE_READY_EXECUTE &&
         client.long_write_active && client.long_write_offset == 25 &&
         client.long_write_length == 25);

  assert(!hci_gatt_client_write_long_continue(&client));
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         client.transaction == 12 && client.long_write_execute_pending &&
         !client.long_write_cancel_pending);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  uint8_t execute[2] = {ATT_OP_EXECUTE_WRITE_REQUEST, 1};
  check_att_write(2, execute, sizeof(execute));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_LONG_WRITE_COMPLETE &&
         !client.long_write_active &&
         !client.long_write_execute_pending &&
         !client.long_write_cancel_pending &&
         client.long_write_handle == 0 && client.long_write_length == 0 &&
         client.long_write_value[0] == 0);
  assert(hci_gatt_client_write_long_continue(&client) == -EINVAL);
  assert(hci_gatt_client_write_long_cancel(&client) == -EINVAL);
  assert(!hci_gatt_client_exchange_mtu(&client) &&
         client.state == HCI_GATT_CLIENT_SENDING);
}

static void long_write_cancel(void)
{
  uint8_t value[25];
  for (unsigned int i = 0; i < sizeof(value); i++)
    {
      value[i] = (uint8_t)i;
    }
  uint8_t input[1024];
  size_t input_length = 0;
  uint8_t response[ATT_MAX_PDU];
  size_t response_length;
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x55, 0,
                                   value, 18, response, sizeof(response),
                                   &response_length));
  input_length = append_att_response(input, input_length, response,
                                     response_length);
  assert(!att_encode_execute_write_response(response, sizeof(response),
                                            &response_length));
  input_length = append_att_response(input, input_length, response,
                                     response_length);

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 128, 2, 64, input, input_length);
  assert(!hci_gatt_client_write_long_start(&client, 0x55, value,
                                           sizeof(value)));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.result == HCI_GATT_CLIENT_LONG_WRITE_CONTINUE &&
         client.long_write_active);
  assert(!hci_gatt_client_write_long_cancel(&client));
  assert(client.state == HCI_GATT_CLIENT_SENDING &&
         client.transaction == 12 && client.long_write_cancel_pending &&
         !client.long_write_execute_pending);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  const uint8_t execute[] = {ATT_OP_EXECUTE_WRITE_REQUEST, 0};
  check_att_write(1, execute, sizeof(execute));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_LONG_WRITE_CANCELLED &&
         !client.long_write_active && !client.long_write_cancel_pending &&
         client.long_write_handle == 0 && client.long_write_length == 0);
}

static void run_bad_prepare_echo(const uint8_t *att, size_t att_length)
{
  uint8_t value[25];
  for (unsigned int i = 0; i < sizeof(value); i++)
    {
      value[i] = (uint8_t)(i + 1);
    }
  uint8_t input[1024];
  size_t input_length = append_att_response(input, 0, att, att_length);
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 128, 2, 64, input, input_length);
  assert(!hci_gatt_client_write_long_start(&client, 0x44, value,
                                           sizeof(value)));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO);
  assert(client.state == HCI_GATT_CLIENT_FAULT && tx.fault &&
         client.result == HCI_GATT_CLIENT_NONE && !client.long_write_active &&
         !client.long_write_execute_pending &&
         !client.long_write_cancel_pending && client.long_write_handle == 0 &&
         client.long_write_value[0] == 0);
  assert(hci_gatt_client_write_long_continue(&client) == -EUCLEAN);
}

static void long_write_echo_and_execute_faults(void)
{
  uint8_t value[25];
  for (unsigned int i = 0; i < sizeof(value); i++)
    {
      value[i] = (uint8_t)(i + 1);
    }
  uint8_t response[ATT_MAX_PDU];
  size_t response_length;
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x44, 0,
                                   value, 18, response, sizeof(response),
                                   &response_length));
  assert(response_length == 23);
  response[1] ^= 1;
  run_bad_prepare_echo(response, response_length);
  response[1] ^= 1;
  response[3] ^= 1;
  run_bad_prepare_echo(response, response_length);
  response[3] ^= 1;
  response[response_length - 1] ^= 1;
  run_bad_prepare_echo(response, response_length);
  response[response_length - 1] ^= 1;
  response[0] = ATT_OP_WRITE_RESPONSE;
  run_bad_prepare_echo(response, response_length);
  response[0] = ATT_OP_PREPARE_WRITE_RESPONSE;
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x44, 0,
                                   value, 17, response, sizeof(response),
                                   &response_length));
  run_bad_prepare_echo(response, response_length);
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x44, 0,
                                   value, 19, response, sizeof(response),
                                   &response_length));
  run_bad_prepare_echo(response, response_length);
  const uint8_t short_response[] = {ATT_OP_PREPARE_WRITE_RESPONSE, 0x44};
  run_bad_prepare_echo(short_response, sizeof(short_response));
  const uint8_t unexpected[] = {ATT_OP_EXECUTE_WRITE_RESPONSE};
  run_bad_prepare_echo(unexpected, sizeof(unexpected));

  uint8_t small_value[5] = {1, 2, 3, 4, 5};
  uint8_t input[256];
  size_t input_length = 0;
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x44, 0,
                                   small_value, sizeof(small_value), response,
                                   sizeof(response), &response_length));
  input_length = append_att_response(input, input_length, response,
                                     response_length);
  const uint8_t bad_execute[] = {ATT_OP_EXECUTE_WRITE_RESPONSE, 0};
  input_length = append_att_response(input, input_length, bad_execute,
                                     sizeof(bad_execute));
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 128, 2, 64, input, input_length);
  assert(!hci_gatt_client_write_long_start(&client, 0x44, small_value,
                                           sizeof(small_value)));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.result == HCI_GATT_CLIENT_LONG_WRITE_READY_EXECUTE);
  assert(!hci_gatt_client_write_long_continue(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(hci_gatt_client_receive(&client, 1000, NULL, NULL, &received) ==
         -EPROTO);
  assert(client.state == HCI_GATT_CLIENT_FAULT && tx.fault &&
         client.result == HCI_GATT_CLIENT_NONE && !client.long_write_active &&
         !client.long_write_execute_pending);
}

static void long_write_error_responses_do_not_complete(void)
{
  const uint8_t value[5] = {1, 2, 3, 4, 5};
  const uint8_t prepare_error[] =
    {ATT_OP_ERROR_RESPONSE, ATT_OP_PREPARE_WRITE_REQUEST, 0x44, 0, 0x0e};
  uint8_t input[256];
  size_t input_length = append_att_response(input, 0, prepare_error,
                                            sizeof(prepare_error));
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 128, 2, 64, input, input_length);
  assert(!hci_gatt_client_write_long_start(&client, 0x44, value,
                                           sizeof(value)));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         client.error_code == 0x0e && !client.long_write_active &&
         !client.long_write_execute_pending &&
         !client.long_write_cancel_pending && client.long_write_handle == 0);
  assert(!hci_gatt_client_exchange_mtu(&client) &&
         client.state == HCI_GATT_CLIENT_SENDING);

  uint8_t response[ATT_MAX_PDU];
  size_t response_length;
  input_length = 0;
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x44, 0,
                                   value, sizeof(value), response,
                                   sizeof(response), &response_length));
  input_length = append_att_response(input, input_length, response,
                                     response_length);
  const uint8_t execute_error[] =
    {ATT_OP_ERROR_RESPONSE, ATT_OP_EXECUTE_WRITE_REQUEST, 0x44, 0, 0x0d};
  input_length = append_att_response(input, input_length, execute_error,
                                     sizeof(execute_error));
  setup(&transport, &tx, &client, 128, 2, 64, input, input_length);
  assert(!hci_gatt_client_write_long_start(&client, 0x44, value,
                                           sizeof(value)));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.result == HCI_GATT_CLIENT_LONG_WRITE_READY_EXECUTE);
  assert(!hci_gatt_client_write_long_continue(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         client.error_code == 0x0d && !client.long_write_active &&
         !client.long_write_execute_pending && client.long_write_handle == 0);
}

static void long_write_maximum_chunking(void)
{
  uint8_t value[HCI_GATT_MAX_VALUE];
  for (unsigned int i = 0; i < sizeof(value); i++)
    {
      value[i] = (uint8_t)((i * 37u + 11u) % 251u);
    }
  uint8_t input[4096];
  size_t input_length = 0;
  const uint8_t exchange[] =
    {ATT_OP_EXCHANGE_MTU_RESPONSE, 0x05, 0x02};
  input_length = append_att_response(input, input_length, exchange,
                                     sizeof(exchange));
  uint8_t response[ATT_MAX_PDU];
  size_t response_length;
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x55, 0,
                                   value, 512, response, sizeof(response),
                                   &response_length));
  input_length = append_att_response(input, input_length, response,
                                     response_length);
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x55, 512,
                                   value + 512, 4, response, sizeof(response),
                                   &response_length));
  input_length = append_att_response(input, input_length, response,
                                     response_length);
  assert(!att_encode_execute_write_response(response, sizeof(response),
                                            &response_length));
  input_length = append_att_response(input, input_length, response,
                                     response_length);

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 600, 2, 517, input, input_length);
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.mtu == 517);
  assert(!hci_gatt_client_write_long_start(&client, 0x55, value,
                                           sizeof(value)));
  assert(client.long_write_length == 516 &&
         client.long_write_chunk_length == 512);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  uint8_t request[ATT_MAX_PDU];
  size_t request_length;
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, 0x55, 0,
                                   value, 512, request, sizeof(request),
                                   &request_length));
  check_att_write(1, request, request_length);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.result == HCI_GATT_CLIENT_LONG_WRITE_CONTINUE &&
         client.long_write_offset == 512);
  assert(!hci_gatt_client_write_long_continue(&client));
  assert(client.long_write_chunk_offset == 512 &&
         client.long_write_chunk_length == 4);
  assert(hci_gatt_client_pump(&client, 100) == 1);
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, 0x55, 512,
                                   value + 512, 4, request, sizeof(request),
                                   &request_length));
  check_att_write(2, request, request_length);
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.result == HCI_GATT_CLIENT_LONG_WRITE_READY_EXECUTE &&
         client.long_write_offset == 516);
  assert(!hci_gatt_client_write_long_cancel(&client));
  assert(hci_gatt_client_pump(&client, 100) == 1);
  const uint8_t execute[] = {ATT_OP_EXECUTE_WRITE_REQUEST, 0};
  check_att_write(3, execute, sizeof(execute));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(!hci_gatt_client_receive(&client, 1000, NULL, NULL, &received));
  assert(client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_LONG_WRITE_CANCELLED &&
         !client.long_write_active);
}

static void validation_and_collision(void)
{
  const uint8_t empty[] = {0};
  const uint8_t byte = 1;
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  bool received = false;
  setup(&transport, &tx, &client, 9, 2, 64, empty, 0);
  assert(hci_gatt_client_initialize(NULL, &tx, 1, 23) == -EINVAL);
  assert(hci_gatt_client_initialize(&client, NULL, 1, 23) == -EINVAL);
  assert(hci_gatt_client_initialize(&client, &tx, 1, 23) == -EINVAL);
  memset(&client, 0, sizeof(client));
  assert(hci_gatt_client_initialize(&client, &tx, 0x1000, 23) == -EINVAL);
  memset(&client, 0, sizeof(client));
  assert(hci_gatt_client_initialize(&client, &tx, 1, 22) == -EINVAL);
  memset(&client, 0, sizeof(client));
  assert(hci_gatt_client_initialize(&client, &tx, 1, 518) == -EINVAL);
  memset(&client, 0, sizeof(client));
  assert(!hci_gatt_client_initialize(&client, &tx, 1, 23));
  assert(hci_gatt_client_exchange_mtu(NULL) == -ENODEV);
  assert(hci_gatt_client_pump(NULL, 1) == -ENODEV);
  assert(hci_gatt_client_receive(NULL, 1, NULL, NULL, &received) == -ENODEV);
  assert(hci_gatt_client_receive(&client, 1, NULL, NULL, NULL) == -EINVAL);
  assert(hci_gatt_client_receive(&client, 1, NULL, NULL, &received) ==
         -ETIMEDOUT);
  assert(hci_gatt_client_pump(&client, 0) == -EINVAL);
  assert(client.state == HCI_GATT_CLIENT_IDLE);

  setup(&transport, &tx, &client, 9, 2, 64, empty, 0);
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(hci_gatt_client_pump(&client, 0) == -EINVAL);
  assert(hci_gatt_client_receive(&client, 0, NULL, NULL, &received) ==
         -EINVAL);
  assert(client.state == HCI_GATT_CLIENT_SENDING && !tx.fault);

  setup(&transport, &tx, &client, 9, 2, 64, empty, 0);
  assert(!hci_acl_tx_queue(&tx, 0x123, &byte, 1));
  assert(hci_gatt_client_exchange_mtu(&client) == -EBUSY &&
         client.state == HCI_GATT_CLIENT_IDLE);
  setup(&transport, &tx, &client, 9, 2, 64, empty, 0);
  transport.fault = true;
  memset(&client, 0, sizeof(client));
  assert(hci_gatt_client_initialize(&client, &tx, 1, 23) == -EUCLEAN);
  tx.fault = true;
  transport.fault = false;
  assert(hci_gatt_client_initialize(&client, &tx, 1, 23) == -EUCLEAN);

  setup(&transport, &tx, &client, 9, 2, 64, empty, 0);
  assert(hci_gatt_client_uninitialize(NULL) == -ENODEV);
  assert(!hci_gatt_client_exchange_mtu(&client));
  assert(hci_gatt_client_uninitialize(&client) == -EBUSY);
  setup(&transport, &tx, &client, 9, 2, 64, empty, 0);
  transport.fault = true;
  assert(hci_gatt_client_uninitialize(&client) == -EUCLEAN);
  setup(&transport, &tx, &client, 9, 2, 64, empty, 0);
  assert(!hci_gatt_client_uninitialize(&client) &&
         client.identity == NULL);
  assert(hci_gatt_client_uninitialize(&client) == -ENODEV);
}

int main(void)
{
  successful_exchange();
  error_response_and_restart();
  credit_stall_and_events();
  protocol_faults();
  service_discovery_success();
  service_discovery_faults();
  characteristic_discovery_success();
  characteristic_discovery_faults();
  descriptor_discovery_success();
  descriptor_discovery_faults();
  read_attribute_basic_and_error();
  read_negotiated_mtu_and_limit();
  read_blob_basic_and_faults();
  write_attribute_basic_and_limits();
  write_attribute_faults();
  notifications_and_confirmations();
  subscription_write_and_preservation();
  long_read_two_chunks_and_errors();
  long_write_reliable_busy_and_complete();
  long_write_cancel();
  long_write_echo_and_execute_faults();
  long_write_error_responses_do_not_complete();
  long_write_maximum_chunking();
  validation_and_collision();
  puts("GATT client tests passed.");
  return 0;
}
