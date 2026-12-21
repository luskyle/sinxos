/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_acl_tx.h"

struct write_record_s
{
  uint8_t bytes[HCI_H4_ACL_HEADER_SIZE + HCI_H4_ACL_MAX_PAYLOAD];
  size_t length;
};

struct model_s
{
  const uint8_t *input;
  size_t input_length, input_offset;
  struct write_record_s writes[32];
  unsigned int write_count, reads;
  int fail_write_at;
  uint64_t now;
};

static struct model_s model;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && bytes != NULL);
  assert(timeout_us >= 1 && timeout_us <= 1000000);
  assert(model.write_count < sizeof(model.writes) / sizeof(model.writes[0]));
  model.write_count++;
  if ((int)model.write_count == model.fail_write_at)
    {
      return -EIO;
    }
  assert(count <= sizeof(model.writes[0].bytes));
  memcpy(model.writes[model.write_count - 1].bytes, bytes, count);
  model.writes[model.write_count - 1].length = count;
  return 0;
}

static int mread(void *context, uint8_t *bytes, size_t count,
                 unsigned int timeout_us)
{
  assert(context == &model && bytes != NULL && count == 1);
  assert(timeout_us >= 1 && timeout_us <= 1000000);
  model.reads++;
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
                  struct hci_acl_tx_s *tx, uint16_t mtu, uint16_t credits,
                  const uint8_t *input, size_t input_length)
{
  memset(&model, 0, sizeof(model));
  model.input = input;
  model.input_length = input_length;
  memset(transport, 0, sizeof(*transport));
  memset(tx, 0, sizeof(*tx));
  assert(!hci_transport_initialize(transport, &ops));
  assert(!hci_acl_tx_initialize(tx, transport, mtu, credits));
}

static void check_write(unsigned int index, uint16_t handle, uint8_t pb,
                        const uint8_t *payload, size_t length)
{
  assert(index < model.write_count);
  const struct write_record_s *write = &model.writes[index];
  uint16_t header = (uint16_t)(handle | ((uint16_t)pb << 12));
  assert(write->length == HCI_H4_ACL_HEADER_SIZE + length);
  assert(write->bytes[0] == HCI_H4_ACL_PACKET &&
         write->bytes[1] == (uint8_t)header &&
         write->bytes[2] == (uint8_t)(header >> 8) &&
         write->bytes[3] == (uint8_t)length &&
         write->bytes[4] == (uint8_t)(length >> 8));
  assert(!memcmp(write->bytes + HCI_H4_ACL_HEADER_SIZE, payload, length));
}

struct callbacks_s
{
  unsigned int events, acls;
  uint8_t last_event;
  uint16_t last_handle;
  bool fail;
};

static int event_callback(void *argument,
                          const struct hci_h4_event_packet_s *event)
{
  struct callbacks_s *callbacks = argument;
  callbacks->events++;
  callbacks->last_event = event->event;
  return callbacks->fail ? -EIO : 0;
}

static int acl_callback(void *argument,
                        const struct hci_h4_acl_packet_s *packet)
{
  struct callbacks_s *callbacks = argument;
  callbacks->acls++;
  callbacks->last_handle = packet->handle;
  return callbacks->fail ? -EIO : 0;
}

static void fragmentation_and_credits(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  const uint8_t payload[] = {0, 1, 2, 3, 4, 5, 6};
  const uint8_t complete_one[] =
    {0x04, 0x13, 0x05, 0x01, 0x23, 0x01, 0x01, 0x00};
  const uint8_t complete_two[] =
    {0x04, 0x13, 0x05, 0x01, 0x23, 0x01, 0x02, 0x00};
  bool received = true;

  setup(&transport, &tx, 3, 2, complete_one, sizeof(complete_one));
  assert(!hci_acl_tx_queue(&tx, 0x123, payload, sizeof(payload)));
  bool sent = true;
  assert(!hci_acl_tx_sent(&tx, 0x123, &sent) && !sent);
  assert(hci_acl_tx_send_one(&tx, 1000) == 1);
  assert(!hci_acl_tx_sent(&tx, 0x123, &sent) && !sent);
  check_write(0, 0x123, HCI_ACL_PB_FIRST_FLUSHABLE, payload, 3);
  assert(hci_acl_tx_send_one(&tx, 1000) == 1);
  check_write(1, 0x123, HCI_ACL_PB_CONTINUATION, payload + 3, 3);
  assert(hci_acl_tx_send_one(&tx, 1000) == 0 && model.write_count == 2 &&
         tx.flow.available_packets == 0);

  assert(!hci_acl_tx_receive(&tx, 1000, NULL, NULL, NULL, NULL, &received));
  assert(received && tx.flow.available_packets == 1 &&
         tx.slots[0].active && tx.slots[0].packets_completed == 1);
  assert(hci_acl_tx_send_one(&tx, 1000) == 1);
  check_write(2, 0x123, HCI_ACL_PB_CONTINUATION, payload + 6, 1);
  assert(!hci_acl_tx_sent(&tx, 0x123, &sent) && sent);
  assert(hci_acl_tx_send_one(&tx, 1000) == 0 && model.write_count == 3);

  model.input = complete_two;
  model.input_length = sizeof(complete_two);
  model.input_offset = 0;
  assert(!hci_acl_tx_receive(&tx, 1000, NULL, NULL, NULL, NULL, &received));
  assert(tx.flow.available_packets == 2 && !tx.slots[0].active &&
         !tx.flow.slots[0].active);
  assert(hci_acl_tx_sent(&tx, 0x123, &sent) == -ENODEV);
  assert(!hci_acl_tx_queue(&tx, 0x123, payload, 1));
  assert(hci_acl_tx_uninitialize(&tx) == -EBUSY);

  setup(&transport, &tx, 8, 1, complete_one, sizeof(complete_one));
  assert(!hci_acl_tx_queue(&tx, 0x123, payload, 4));
  assert(hci_acl_tx_send_one(&tx, 1000) == 1);
  check_write(0, 0x123, HCI_ACL_PB_COMPLETE, payload, 4);
  assert(!hci_acl_tx_receive(&tx, 1000, NULL, NULL, NULL, NULL, &received));
  assert(!hci_acl_tx_uninitialize(&tx));
}

static void round_robin_and_slots(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  const uint8_t p1[] = {1, 2, 3, 4};
  const uint8_t p2[] = {5, 6, 7};

  setup(&transport, &tx, 2, 4, NULL, 0);
  assert(!hci_acl_tx_queue(&tx, 1, p1, sizeof(p1)));
  assert(!hci_acl_tx_queue(&tx, 2, p2, sizeof(p2)));
  assert(hci_acl_tx_queue(&tx, 1, p2, sizeof(p2)) == -EBUSY);
  assert(hci_acl_tx_send_one(&tx, 1000) == 1);
  check_write(0, 1, HCI_ACL_PB_FIRST_FLUSHABLE, p1, 2);
  assert(hci_acl_tx_send_one(&tx, 1000) == 1);
  check_write(1, 2, HCI_ACL_PB_FIRST_FLUSHABLE, p2, 2);
  assert(hci_acl_tx_send_one(&tx, 1000) == 1);
  check_write(2, 1, HCI_ACL_PB_CONTINUATION, p1 + 2, 2);
  assert(hci_acl_tx_send_one(&tx, 1000) == 1);
  check_write(3, 2, HCI_ACL_PB_CONTINUATION, p2 + 2, 1);
  assert(hci_acl_tx_send_one(&tx, 1000) == 0 &&
         tx.flow.available_packets == 0);

  setup(&transport, &tx, 3, 10, NULL, 0);
  for (uint16_t handle = 1; handle <= HCI_ACL_TX_SLOTS; handle++)
    {
      assert(!hci_acl_tx_queue(&tx, handle, p1, 1));
    }
  assert(hci_acl_tx_queue(&tx, 5, p1, 1) == -ENOMEM);
  assert(hci_acl_tx_uninitialize(&tx) == -EBUSY);
}

static void atomic_completions(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  const uint8_t payload[] = {1, 2, 3, 4};
  const uint8_t partial_unknown[] =
    {0x04, 0x13, 0x09, 0x02, 0x01, 0x00, 0x01, 0x00,
     0x02, 0x00, 0x01, 0x00};
  const uint8_t duplicate_over[] =
    {0x04, 0x13, 0x09, 0x02, 0x01, 0x00, 0x02, 0x00,
     0x01, 0x00, 0x02, 0x00};
  const uint8_t zero_ack[] =
    {0x04, 0x13, 0x05, 0x01, 0x01, 0x00, 0x00, 0x00};
  const uint8_t complete_three[] =
    {0x04, 0x13, 0x05, 0x01, 0x01, 0x00, 0x03, 0x00};
  const uint8_t complete_one[] =
    {0x04, 0x13, 0x05, 0x01, 0x01, 0x00, 0x01, 0x00};
  struct hci_h4_event_packet_s event;
  unsigned int count = 0xaaaa;

  setup(&transport, &tx, 1, 3, NULL, 0);
  assert(!hci_acl_tx_queue(&tx, 1, payload, sizeof(payload)));
  for (unsigned int i = 0; i < 3; i++)
    assert(hci_acl_tx_send_one(&tx, 1000) == 1);
  assert(hci_acl_tx_send_one(&tx, 1000) == 0);

  memset(&event, 0, sizeof(event));
  event.event = HCI_EVENT_NUMBER_OF_COMPLETED_PACKETS;
  event.length = sizeof(partial_unknown) - 3;
  memcpy(event.payload, partial_unknown + 3, event.length);
  assert(hci_acl_tx_complete_event(&tx, &event, &count) == -ENODEV &&
         count == 0xaaaa && tx.flow.available_packets == 0 &&
         tx.slots[0].packets_completed == 0);

  event.length = sizeof(duplicate_over) - 3;
  memcpy(event.payload, duplicate_over + 3, event.length);
  assert(hci_acl_tx_complete_event(&tx, &event, &count) == -EPROTO &&
         count == 0xaaaa && tx.flow.available_packets == 0 &&
         tx.slots[0].packets_completed == 0);

  event.event = HCI_EVENT_COMMAND_COMPLETE;
  assert(hci_acl_tx_complete_event(&tx, &event, &count) == -ENOMSG);
  event.event = HCI_EVENT_NUMBER_OF_COMPLETED_PACKETS;
  event.length = 4;
  assert(hci_acl_tx_complete_event(&tx, &event, &count) == -EPROTO);

  event.length = sizeof(zero_ack) - 3;
  memcpy(event.payload, zero_ack + 3, event.length);
  assert(!hci_acl_tx_complete_event(&tx, &event, &count) && count == 1 &&
         tx.flow.available_packets == 0 &&
         tx.slots[0].packets_completed == 0);

  event.length = sizeof(complete_three) - 3;
  memcpy(event.payload, complete_three + 3, event.length);
  assert(!hci_acl_tx_complete_event(&tx, &event, &count) &&
         tx.flow.available_packets == 3 && tx.slots[0].active &&
         tx.slots[0].packets_completed == 3);
  assert(hci_acl_tx_send_one(&tx, 1000) == 1 &&
         tx.flow.available_packets == 2 && tx.slots[0].sent == 4 &&
         tx.slots[0].packets_sent == 4);
  check_write(3, 1, HCI_ACL_PB_CONTINUATION, payload + 3, 1);

  event.length = sizeof(complete_one) - 3;
  memcpy(event.payload, complete_one + 3, event.length);
  assert(!hci_acl_tx_complete_event(&tx, &event, &count) &&
         tx.flow.available_packets == 3 && !tx.slots[0].active);
}

static void receive_routes_and_faults(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct callbacks_s callbacks;
  const uint8_t payload[] = {0xaa};
  const uint8_t events[] =
    {0x04, 0x10, 0x01, 0x00,
     0x04, 0x13, 0x05, 0x01, 0x01, 0x00, 0x01, 0x00};
  const uint8_t acl[] = {0x02, 0x34, 0x22, 2, 0, 0xaa, 0xbb};
  bool received = true;

  memset(&callbacks, 0, sizeof(callbacks));
  setup(&transport, &tx, 3, 2, events, sizeof(events));
  assert(!hci_acl_tx_queue(&tx, 1, payload, sizeof(payload)));
  assert(hci_acl_tx_send_one(&tx, 1000) == 1);
  assert(!hci_acl_tx_receive(&tx, 1000, event_callback, &callbacks,
                             acl_callback, &callbacks, &received));
  assert(received && callbacks.events == 1 && callbacks.last_event == 0x10 &&
         callbacks.acls == 0 && tx.flow.available_packets == 1 &&
         tx.slots[0].active);
  assert(!hci_acl_tx_receive(&tx, 1000, event_callback, &callbacks,
                             acl_callback, &callbacks, &received));
  assert(received && callbacks.events == 1 &&
         tx.flow.available_packets == 2 && !tx.slots[0].active);

  setup(&transport, &tx, 3, 2, acl, sizeof(acl));
  assert(!hci_acl_tx_receive(&tx, 1000, event_callback, &callbacks,
                             acl_callback, &callbacks, &received));
  assert(received && callbacks.events == 1 && callbacks.acls == 1 &&
         callbacks.last_handle == 0x234 && !tx.fault);

  setup(&transport, &tx, 3, 2, NULL, 0);
  received = true;
  assert(hci_acl_tx_receive(&tx, 100, NULL, NULL, NULL, NULL, &received) ==
         -ETIMEDOUT && !received && !tx.fault && !transport.fault);

  const uint8_t partial[] = {0x04, 0x13};
  setup(&transport, &tx, 3, 2, partial, sizeof(partial));
  assert(hci_acl_tx_receive(&tx, 100, NULL, NULL, NULL, NULL, &received) ==
         -ETIMEDOUT && tx.fault && transport.fault);

  setup(&transport, &tx, 3, 2, events, 4);
  assert(hci_acl_tx_receive(&tx, 100, NULL, NULL, NULL, NULL, &received) ==
         -ENOMSG && tx.fault && transport.fault);
  assert(hci_acl_tx_queue(&tx, 1, payload, 1) == -EUCLEAN);
  assert(hci_acl_tx_send_one(&tx, 100) == -EUCLEAN);
  assert(hci_acl_tx_receive(&tx, 100, NULL, NULL, NULL, NULL, &received) ==
         -EUCLEAN);
  assert(hci_acl_tx_uninitialize(&tx) == -EUCLEAN);

  memset(&callbacks, 0, sizeof(callbacks));
  callbacks.fail = true;
  setup(&transport, &tx, 3, 2, events, 4);
  assert(hci_acl_tx_receive(&tx, 100, event_callback, &callbacks,
                            NULL, NULL, &received) == -EIO &&
         tx.fault && transport.fault);

  setup(&transport, &tx, 3, 2, acl, sizeof(acl));
  assert(hci_acl_tx_receive(&tx, 100, NULL, NULL, NULL, NULL, &received) ==
         -EPROTO && tx.fault && transport.fault);

  const uint8_t malformed[] = {0x04, 0x13, 0x04, 0x01, 0x01, 0x00, 0x01};
  setup(&transport, &tx, 3, 2, malformed, sizeof(malformed));
  assert(hci_acl_tx_receive(&tx, 100, NULL, NULL, NULL, NULL, &received) ==
         -EPROTO && tx.fault && transport.fault);
}

static void write_faults_and_validation(void)
{
  struct hci_transport_s transport, rejected_transport;
  struct hci_acl_tx_s tx;
  const uint8_t payload[] = {1, 2, 3};
  bool received = 0;

  setup(&transport, &tx, 3, 2, NULL, 0);
  assert(!hci_acl_tx_queue(&tx, 1, payload, sizeof(payload)));
  model.fail_write_at = 1;
  assert(hci_acl_tx_send_one(&tx, 1000) == -EIO);
  assert(tx.fault && transport.fault && model.write_count == 1 &&
         tx.flow.available_packets == 1 && tx.slots[0].packets_sent == 0);
  assert(hci_acl_tx_send_one(&tx, 1000) == -EUCLEAN &&
         model.write_count == 1);

  memset(&transport, 0, sizeof(transport));
  memset(&rejected_transport, 0, sizeof(rejected_transport));
  memset(&tx, 0, sizeof(tx));
  memset(&model, 0, sizeof(model));
  assert(!hci_transport_initialize(&transport, &ops));
  assert(hci_acl_tx_initialize(NULL, &transport, 3, 2) == -EINVAL);
  assert(hci_acl_tx_initialize(&tx, NULL, 3, 2) == -EINVAL);
  assert(hci_acl_tx_initialize(&tx, &rejected_transport, 3, 2) == -EINVAL);
  assert(hci_acl_tx_initialize(&tx, &transport, 0, 2) == -EINVAL);
  assert(hci_acl_tx_initialize(&tx, &transport, 1022, 2) == -EINVAL);
  assert(hci_acl_tx_initialize(&tx, &transport, 3, 0) == -EINVAL);
  assert(!hci_acl_tx_initialize(&tx, &transport, 3, 2));
  assert(hci_acl_tx_initialize(&tx, &transport, 3, 2) == -EINVAL);
  assert(hci_acl_tx_queue(NULL, 1, payload, 1) == -ENODEV);
  assert(hci_acl_tx_queue(&tx, 0x1000, payload, 1) == -EINVAL);
  assert(hci_acl_tx_queue(&tx, 1, NULL, 1) == -EINVAL);
  assert(hci_acl_tx_queue(&tx, 1, payload, 0) == -EINVAL);
  assert(hci_acl_tx_queue(&tx, 1, payload,
                          HCI_ACL_TX_MAX_PAYLOAD + 1u) == -EINVAL);
  assert(hci_acl_tx_send_one(NULL, 100) == -ENODEV);
  assert(hci_acl_tx_send_one(&tx, 0) == -EINVAL);
  assert(hci_acl_tx_send_one(&tx, 1000001) == -EINVAL);
  assert(hci_acl_tx_complete_event(NULL, NULL, NULL) == -ENODEV);
  assert(hci_acl_tx_receive(NULL, 1, NULL, NULL, NULL, NULL, &received) ==
         -ENODEV);
  assert(hci_acl_tx_uninitialize(NULL) == -ENODEV);
  assert(!hci_acl_tx_uninitialize(&tx));

  setup(&transport, &tx, 3, 2, NULL, 0);
  assert(hci_acl_tx_receive(&tx, 100, NULL, NULL, NULL, NULL, NULL) ==
         -EINVAL);
  assert(hci_acl_tx_receive(&tx, 0, NULL, NULL, NULL, NULL, &received) ==
         -EINVAL);
  assert(hci_acl_tx_receive(&tx, 1000001, NULL, NULL, NULL, NULL,
                            &received) == -EINVAL);
  assert(!tx.fault && !transport.fault);
  unsigned int count;
  assert(hci_acl_tx_complete_event(&tx, NULL, &count) == -EINVAL);
  struct hci_h4_event_packet_s event = {0};
  assert(hci_acl_tx_complete_event(&tx, &event, NULL) == -EINVAL);
  assert(hci_acl_tx_sent(NULL, 1, &received) == -ENODEV);
  assert(hci_acl_tx_sent(&tx, 0x1000, &received) == -EINVAL);
  assert(hci_acl_tx_sent(&tx, 1, NULL) == -EINVAL);
}

static void explicit_recovery(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  const uint8_t payload[] = {1, 2, 3};
  unsigned int dropped = 99;

  setup(&transport, &tx, 3, 2, NULL, 0);
  assert(!hci_acl_tx_queue(&tx, 1, payload, sizeof(payload)));
  assert(hci_acl_tx_recover(&tx, &dropped) == -EINVAL &&
         dropped == 99 && tx.slots[0].active);

  model.fail_write_at = 1;
  assert(hci_acl_tx_send_one(&tx, 1000) == -EIO);
  assert(tx.fault && transport.fault);
  assert(!hci_acl_tx_recover(&tx, &dropped));
  assert(dropped == 1 && !tx.fault && tx.identity == &tx &&
         tx.flow.available_packets == 2 && !tx.slots[0].active);
  assert(hci_acl_tx_send_one(&tx, 1000) == -EUCLEAN && model.write_count == 1);
  assert(!hci_transport_clear_fault(&transport));
  model.fail_write_at = 0;
  assert(!hci_acl_tx_queue(&tx, 1, payload, sizeof(payload)));
  assert(hci_acl_tx_send_one(&tx, 1000) == 1 && model.write_count == 2);
  check_write(1, 1, HCI_ACL_PB_COMPLETE, payload, 3);

  assert(hci_acl_tx_recover(NULL, &dropped) == -ENODEV);
  assert(hci_acl_tx_recover(&tx, NULL) == -EINVAL);
  assert(hci_acl_tx_reset(NULL, &dropped) == -ENODEV);
  assert(hci_acl_tx_reset(&tx, NULL) == -EINVAL);
  assert(!hci_acl_tx_reset(&tx, &dropped));
  assert(dropped == 1 && tx.flow.available_packets == 2 &&
         !tx.slots[0].active && !transport.fault);
}

int main(void)
{
  fragmentation_and_credits();
  round_robin_and_slots();
  atomic_completions();
  receive_routes_and_faults();
  write_faults_and_validation();
  explicit_recovery();
  puts("HCI ACL transmit scheduler tests passed.");
  return 0;
}
