/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_events.h"
#include "drivers/bluetooth/hci_le_reconnect_client.h"

struct write_record_s
{
  uint8_t bytes[64];
  size_t length;
};

struct model_s
{
  uint8_t input[1024];
  size_t input_length;
  size_t input_offset;
  struct write_record_s writes[16];
  unsigned int write_count;
  uint64_t now;
};

static struct model_s model;

static int write_packet(void *context, const uint8_t *bytes, size_t length,
                        unsigned int timeout_us)
{
  assert(context == &model && timeout_us >= 1 && timeout_us <= 1000000);
  assert(model.write_count < sizeof(model.writes) / sizeof(model.writes[0]));
  assert(length <= sizeof(model.writes[0].bytes));
  memcpy(model.writes[model.write_count].bytes, bytes, length);
  model.writes[model.write_count].length = length;
  model.write_count++;
  return 0;
}

static int read_packet(void *context, uint8_t *bytes, size_t length,
                       unsigned int timeout_us)
{
  assert(context == &model && length == 1 && timeout_us >= 1 &&
         timeout_us <= 1000000);
  if (model.input_offset == model.input_length)
    {
      return -ETIMEDOUT;
    }
  *bytes = model.input[model.input_offset++];
  model.now++;
  return 0;
}

static uint64_t model_now(void *context)
{
  assert(context == &model);
  return model.now;
}

static const struct hci_transport_ops_s ops =
  {write_packet, read_packet, model_now, &model};

static void append(const uint8_t *bytes, size_t length)
{
  assert(model.input_length + length <= sizeof(model.input));
  memcpy(model.input + model.input_length, bytes, length);
  model.input_length += length;
}

static void append_encryption_change(uint8_t status, uint16_t handle,
                                     uint8_t enabled)
{
  const uint8_t event[] =
    {4, HCI_EVENT_ENCRYPTION_CHANGE, 4, status, (uint8_t)handle,
     (uint8_t)(handle >> 8), enabled};
  append(event, sizeof(event));
}

static void append_command_status(uint16_t opcode, uint8_t status)
{
  const uint8_t event[] =
    {4, 0x0f, 4, status, 1, (uint8_t)opcode, (uint8_t)(opcode >> 8)};
  append(event, sizeof(event));
}

static void append_command_complete(uint16_t opcode, uint8_t status,
                                    uint16_t handle)
{
  const uint8_t event[] =
    {4, 0x0e, 6, 1, (uint8_t)opcode, (uint8_t)(opcode >> 8), status,
     (uint8_t)handle, (uint8_t)(handle >> 8)};
  append(event, sizeof(event));
}

static void append_ltk_request(uint16_t handle, uint8_t random_first,
                               uint8_t random_five, uint16_t ediv)
{
  uint8_t event[] =
    {4, HCI_EVENT_LE_META, 13, HCI_LE_SUBEVENT_LTK_REQUEST, 0, 0,
     0, 0, 0, 0, 0, 1, 2, 3, 0, 0};
  event[4] = (uint8_t)handle;
  event[5] = (uint8_t)(handle >> 8);
  memset(event + 6, 0, 8);
  event[6] = random_first;
  event[10] = random_five;
  event[14] = (uint8_t)ediv;
  event[15] = (uint8_t)(ediv >> 8);
  append(event, sizeof(event));
}

static void append_disconnection(uint16_t handle, uint8_t status)
{
  const uint8_t event[] =
    {4, HCI_EVENT_DISCONNECTION_COMPLETE, 4, status, (uint8_t)handle,
     (uint8_t)(handle >> 8), 0x13};
  append(event, sizeof(event));
}

static struct hci_le_bond_record_s make_record(uint8_t method,
                                              uint8_t key_size)
{
  struct hci_le_bond_record_s record;
  memset(&record, 0, sizeof(record));
  record.peer_address_type = 1;
  const uint8_t peer[6] = {6, 5, 4, 3, 2, 1};
  memcpy(record.peer_address, peer, sizeof(peer));
  record.identity_address_type = 0;
  const uint8_t identity[6] = {1, 2, 3, 4, 5, 6};
  memcpy(record.identity_address, identity, sizeof(identity));
  record.pairing_method = method;
  record.encryption_key_size = key_size;
  record.received_key_mask = SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  for (unsigned int i = 0; i < 16; i++)
    {
      record.ltk[i] = (uint8_t)(0x20u + i);
      record.irk[i] = (uint8_t)(0x40u + i);
      record.csrk[i] = (uint8_t)(0x60u + i);
    }
  return record;
}

static void setup(struct hci_transport_s *transport,
                  struct hci_le_bond_store_s *store,
                  struct hci_le_reconnect_client_s *client,
                  bool put_record, uint8_t method, uint8_t key_size,
                  uint8_t min_key_size, bool require_mitm)
{
  memset(&model, 0, sizeof(model));
  memset(transport, 0, sizeof(*transport));
  memset(store, 0, sizeof(*store));
  memset(client, 0, sizeof(*client));
  assert(!hci_transport_initialize(transport, &ops));
  assert(!hci_le_bond_store_initialize(store));
  if (put_record)
    {
      struct hci_le_bond_record_s record = make_record(method, key_size);
      assert(!hci_le_bond_store_put(store, &record));
    }
  const uint8_t peer[6] = {6, 5, 4, 3, 2, 1};
  assert(!hci_le_reconnect_client_initialize(
           client, transport, store, 0x345, 1, peer, min_key_size,
           require_mitm));
}

static void check_start_write(void)
{
  const struct write_record_s *write = &model.writes[0];
  assert(write->length == 32 && write->bytes[0] == 1 &&
         write->bytes[1] == 0x19 && write->bytes[2] == 0x20 &&
         write->bytes[3] == 28 && write->bytes[4] == 0x45 &&
         write->bytes[5] == 0x03);
  for (unsigned int i = 0; i < 10; i++) assert(write->bytes[6 + i] == 0);
  for (unsigned int i = 0; i < 16; i++)
    assert(write->bytes[16 + i] == (uint8_t)(0x20u + i));
}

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

static void start_and_encrypt(void)
{
  struct hci_transport_s transport;
  struct hci_le_bond_store_s store;
  struct hci_le_reconnect_client_s client;
  setup(&transport, &store, &client, true,
        HCI_LE_BOND_PAIRING_NUMERIC_COMPARISON, 16, 16, true);
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
  assert(!hci_le_reconnect_client_start(&client, 1000000, NULL, NULL));
  assert(client.state == HCI_LE_RECONNECT_WAIT_ENCRYPTION &&
         model.write_count == 1);
  check_start_write();
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) ==
         HCI_LE_RECONNECT_WAIT &&
         client.state == HCI_LE_RECONNECT_WAIT_ENCRYPTION &&
         client.bond.ltk[0] == 0x20);

  struct event_log_s log = {0, 0};
  const uint8_t other_le_meta[] = {4, HCI_EVENT_LE_META, 1, 0x01};
  append(other_le_meta, sizeof(other_le_meta));
  assert(hci_le_reconnect_client_step(&client, 1000, log_event, &log) ==
         HCI_LE_RECONNECT_WAIT && log.calls == 1 &&
         log.event == HCI_EVENT_LE_META &&
         client.state == HCI_LE_RECONNECT_WAIT_ENCRYPTION);
  append_encryption_change(0, 0x346, 1);
  assert(hci_le_reconnect_client_step(&client, 1000, log_event, &log) ==
         HCI_LE_RECONNECT_WAIT && log.calls == 2 &&
         log.event == HCI_EVENT_ENCRYPTION_CHANGE &&
         client.state == HCI_LE_RECONNECT_WAIT_ENCRYPTION);
  append_encryption_change(0, 0x345, 1);
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) ==
         HCI_LE_RECONNECT_ENCRYPTED_ACTION &&
         client.state == HCI_LE_RECONNECT_ENCRYPTED &&
         client.bond.ltk[0] == 0x20);
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) ==
         HCI_LE_RECONNECT_WAIT);
  transport.fault = true;
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) == -EUCLEAN);
  transport.fault = false;
  assert(!hci_le_reconnect_client_uninitialize(&client) &&
         client.identity == NULL && client.bond.ltk[0] == 0);
  assert(hci_le_reconnect_client_uninitialize(&client) == -ENODEV);
  assert(!hci_le_bond_store_uninitialize(&store));
}

static void validation_and_policy(void)
{
  struct hci_transport_s transport;
  struct hci_le_bond_store_s store;
  struct hci_le_reconnect_client_s client;
  const uint8_t peer[6] = {6, 5, 4, 3, 2, 1};
  setup(&transport, &store, &client, false,
        HCI_LE_BOND_PAIRING_JUST_WORKS, 16, 16, true);
  assert(hci_le_reconnect_client_initialize(
           NULL, &transport, &store, 1, 1, peer, 16, true) == -EINVAL);
  struct hci_le_reconnect_client_s invalid;
  memset(&invalid, 0, sizeof(invalid));
  assert(hci_le_reconnect_client_initialize(
           &client, &transport, &store, 1, 1, peer, 16, true) == -EINVAL);
  memset(&invalid, 0, sizeof(invalid));
  assert(hci_le_reconnect_client_initialize(
           &invalid, NULL, &store, 1, 1, peer, 16, true) == -EINVAL);
  memset(&invalid, 0, sizeof(invalid));
  assert(hci_le_reconnect_client_initialize(
           &invalid, &transport, &store, 1, 2, peer, 16, true) == -EINVAL);
  memset(&invalid, 0, sizeof(invalid));
  assert(hci_le_reconnect_client_initialize(
           &invalid, &transport, &store, 1, 1, NULL, 16, true) == -EINVAL);
  memset(&invalid, 0, sizeof(invalid));
  assert(hci_le_reconnect_client_initialize(
           &invalid, &transport, &store, 1, 1, peer, 6, true) == -EINVAL);
  memset(&invalid, 0, sizeof(invalid));
  assert(hci_le_reconnect_client_initialize(
           &invalid, &transport, &store, 1, 1, peer, 17, true) == -EINVAL);
  memset(&invalid, 0, sizeof(invalid));
  assert(hci_le_reconnect_client_initialize(
           &invalid, &transport, &store, 0x1000, 1, peer, 16, true) ==
         -EINVAL);
  struct hci_le_reconnect_client_s *identity = client.identity;
  client.identity = NULL;
  assert(hci_le_reconnect_client_start(&client, 1000, NULL, NULL) == -ENODEV);
  client.identity = identity;
  assert(hci_le_reconnect_client_start(NULL, 1000, NULL, NULL) == -ENODEV);
  assert(hci_le_reconnect_client_start(&client, 0, NULL, NULL) == -EINVAL);
  assert(hci_le_reconnect_client_start(&client, 1000001, NULL, NULL) ==
         -EINVAL);
  assert(hci_le_reconnect_client_start(&client, 1000, NULL, NULL) == -ENOENT &&
         model.write_count == 0 && client.state == HCI_LE_RECONNECT_IDLE &&
         client.bond.ltk[0] == 0);

  struct hci_le_bond_record_s record = make_record(
    HCI_LE_BOND_PAIRING_JUST_WORKS, 10);
  assert(!hci_le_bond_store_put(&store, &record));
  client.min_key_size = 10;
  assert(hci_le_reconnect_client_start(&client, 1000, NULL, NULL) == -EACCES &&
         model.write_count == 0);
  client.require_mitm = 0;
  client.min_key_size = 11;
  assert(hci_le_reconnect_client_start(&client, 1000, NULL, NULL) == -EACCES &&
         model.write_count == 0);
  client.min_key_size = 10;
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
  assert(!hci_le_reconnect_client_start(&client, 1000, NULL, NULL) &&
         model.write_count == 1);
  assert(hci_le_reconnect_client_start(&client, 1000, NULL, NULL) == -EBUSY);
  append_encryption_change(5, 0x345, 0);
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) ==
         HCI_LE_RECONNECT_FAILED_ACTION &&
         client.state == HCI_LE_RECONNECT_FAILED && client.bond.ltk[0] == 0);
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) ==
         HCI_LE_RECONNECT_WAIT);
  assert(hci_le_reconnect_client_step(NULL, 1000, NULL, NULL) == -ENODEV);
  assert(hci_le_reconnect_client_step(&client, 0, NULL, NULL) == -EINVAL);
  assert(!hci_le_reconnect_client_uninitialize(&client));

  setup(&transport, &store, &client, true,
        HCI_LE_BOND_PAIRING_JUST_WORKS, 16, 16, false);
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 1);
  assert(hci_le_reconnect_client_start(&client, 1000, NULL, NULL) < 0 &&
         client.state == HCI_LE_RECONNECT_IDLE && client.bond.ltk[0] == 0);
  assert(!hci_le_reconnect_client_uninitialize(&client));

  const uint8_t passkey_methods[] =
    {HCI_LE_BOND_PAIRING_PASSKEY_DISPLAY,
     HCI_LE_BOND_PAIRING_PASSKEY_ENTRY};
  for (unsigned int i = 0; i < 2; i++)
    {
      setup(&transport, &store, &client, true, passkey_methods[i], 16, 7,
            true);
      append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
      assert(!hci_le_reconnect_client_start(&client, 1000, NULL, NULL) &&
             client.state == HCI_LE_RECONNECT_WAIT_ENCRYPTION);
      assert(!hci_le_reconnect_client_uninitialize(&client));
    }
  assert(!hci_le_bond_store_uninitialize(&store));
}

static void ltk_request_replies(void)
{
  struct hci_transport_s transport;
  struct hci_le_bond_store_s store;
  struct hci_le_reconnect_client_s client;
  setup(&transport, &store, &client, true,
        HCI_LE_BOND_PAIRING_JUST_WORKS, 16, 7, false);
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
  assert(!hci_le_reconnect_client_start(&client, 1000, NULL, NULL));
  append_ltk_request(0x345, 0, 0, 0);
  append_command_complete(HCI_OP_LE_LTK_REQUEST_REPLY, 0, 0x345);
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) ==
         HCI_LE_RECONNECT_WAIT && model.write_count == 2 &&
         client.state == HCI_LE_RECONNECT_WAIT_ENCRYPTION);
  const struct write_record_s *reply = &model.writes[1];
  assert(reply->length == 22 && reply->bytes[0] == 1 &&
         reply->bytes[1] == 0x1a && reply->bytes[2] == 0x20 &&
         reply->bytes[3] == 18 && reply->bytes[4] == 0x45 &&
         reply->bytes[5] == 0x03);
  for (unsigned int i = 0; i < 16; i++)
    assert(reply->bytes[6 + i] == (uint8_t)(0x20u + i));
  append_encryption_change(0, 0x345, 1);
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) ==
         HCI_LE_RECONNECT_ENCRYPTED_ACTION);
  assert(!hci_le_reconnect_client_uninitialize(&client));

  setup(&transport, &store, &client, true,
        HCI_LE_BOND_PAIRING_JUST_WORKS, 16, 7, false);
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
  assert(!hci_le_reconnect_client_start(&client, 1000, NULL, NULL));
  append_ltk_request(0x345, 0, 0, 3);
  append_command_complete(HCI_OP_LE_LTK_REQUEST_NEGATIVE_REPLY, 0, 0x345);
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) ==
         HCI_LE_RECONNECT_WAIT && model.write_count == 2);
  const struct write_record_s *negative = &model.writes[1];
  assert(negative->length == 6 && negative->bytes[0] == 1 &&
         negative->bytes[1] == 0x1b && negative->bytes[2] == 0x20 &&
         negative->bytes[3] == 2 && negative->bytes[4] == 0x45 &&
         negative->bytes[5] == 0x03);
  append_ltk_request(0x345, 1, 2, 0);
  append_command_complete(HCI_OP_LE_LTK_REQUEST_NEGATIVE_REPLY, 0, 0x345);
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) ==
         HCI_LE_RECONNECT_WAIT && model.write_count == 3);
  append_encryption_change(0, 0x345, 1);
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) ==
         HCI_LE_RECONNECT_ENCRYPTED_ACTION);
  assert(!hci_le_reconnect_client_uninitialize(&client));

  setup(&transport, &store, &client, true,
        HCI_LE_BOND_PAIRING_JUST_WORKS, 16, 7, false);
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
  assert(!hci_le_reconnect_client_start(&client, 1000, NULL, NULL));
  struct event_log_s log = {0, 0};
  append_ltk_request(0x346, 0, 0, 0);
  assert(hci_le_reconnect_client_step(&client, 1000, log_event, &log) ==
         HCI_LE_RECONNECT_WAIT && log.calls == 1 &&
         log.event == HCI_EVENT_LE_META && model.write_count == 1);
  assert(!hci_le_reconnect_client_uninitialize(&client));

  setup(&transport, &store, &client, true,
        HCI_LE_BOND_PAIRING_JUST_WORKS, 16, 7, false);
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
  assert(!hci_le_reconnect_client_start(&client, 1000, NULL, NULL));
  append_ltk_request(0x345, 0, 0, 0);
  append_command_complete(HCI_OP_LE_LTK_REQUEST_REPLY, 1, 0x345);
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) < 0 &&
         client.state == HCI_LE_RECONNECT_FAULT && client.bond.ltk[0] == 0);
  assert(!hci_le_reconnect_client_uninitialize(&client));
  assert(!hci_le_bond_store_uninitialize(&store));
}

struct reentrant_s
{
  struct hci_le_reconnect_client_s *client;
  unsigned int calls;
};

static int reentrant_event(void *argument,
                           const struct hci_h4_event_packet_s *event)
{
  struct reentrant_s *reentrant = argument;
  assert(event->event == HCI_EVENT_HARDWARE_ERROR);
  assert(hci_le_reconnect_client_step(reentrant->client, 100, NULL, NULL) ==
         -EBUSY);
  reentrant->calls++;
  return 0;
}

static void disconnect_fault_and_reentry(void)
{
  struct hci_transport_s transport;
  struct hci_le_bond_store_s store;
  struct hci_le_reconnect_client_s client;
  setup(&transport, &store, &client, true,
        HCI_LE_BOND_PAIRING_JUST_WORKS, 16, 7, false);
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
  assert(!hci_le_reconnect_client_start(&client, 1000, NULL, NULL));
  struct event_log_s log = {0, 0};
  append_disconnection(0x346, 0);
  assert(hci_le_reconnect_client_step(&client, 1000, log_event, &log) ==
         HCI_LE_RECONNECT_WAIT && log.calls == 1 &&
         client.state == HCI_LE_RECONNECT_WAIT_ENCRYPTION);
  append_disconnection(0x345, 0);
  assert(hci_le_reconnect_client_step(&client, 1000, log_event, &log) ==
         HCI_LE_RECONNECT_FAILED_ACTION && log.calls == 2 &&
         client.state == HCI_LE_RECONNECT_FAILED && client.bond.ltk[0] == 0);
  assert(!hci_le_reconnect_client_uninitialize(&client));

  setup(&transport, &store, &client, true,
        HCI_LE_BOND_PAIRING_JUST_WORKS, 16, 7, false);
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
  assert(!hci_le_reconnect_client_start(&client, 1000, NULL, NULL));
  const uint8_t malformed[] =
    {4, HCI_EVENT_ENCRYPTION_CHANGE, 3, 0, 0x45, 0};
  append(malformed, sizeof(malformed));
  assert(hci_le_reconnect_client_step(&client, 1000, NULL, NULL) < 0 &&
         client.state == HCI_LE_RECONNECT_FAULT && client.bond.ltk[0] == 0);
  assert(!hci_le_reconnect_client_uninitialize(&client));

  setup(&transport, &store, &client, true,
        HCI_LE_BOND_PAIRING_JUST_WORKS, 16, 7, false);
  append_command_status(HCI_OP_LE_START_ENCRYPTION, 0);
  assert(!hci_le_reconnect_client_start(&client, 1000, NULL, NULL));
  const uint8_t hardware[] = {4, HCI_EVENT_HARDWARE_ERROR, 1, 0x42};
  append(hardware, sizeof(hardware));
  struct reentrant_s reentrant = {&client, 0};
  assert(hci_le_reconnect_client_step(&client, 1000, reentrant_event,
                                      &reentrant) == HCI_LE_RECONNECT_WAIT &&
         reentrant.calls == 1 &&
         client.state == HCI_LE_RECONNECT_WAIT_ENCRYPTION);
  assert(!hci_le_reconnect_client_uninitialize(&client));
  assert(!hci_le_bond_store_uninitialize(&store));
}

int main(void)
{
  start_and_encrypt();
  validation_and_policy();
  ltk_request_replies();
  disconnect_fault_and_reentry();
  puts("LE reconnect client tests passed.");
  return 0;
}
