/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/gatt_client.h"

struct write_record_s
{
  uint8_t bytes[32];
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
         write->bytes[3] == length &&
         write->bytes[4] == 0);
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
         -EINVAL);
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
         client.mtu == 64);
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
         -EINVAL);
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
}

int main(void)
{
  successful_exchange();
  error_response_and_restart();
  credit_stall_and_events();
  protocol_faults();
  validation_and_collision();
  puts("GATT MTU client tests passed.");
  return 0;
}
