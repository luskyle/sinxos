/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_le_connections.h"

struct model_s
{
  uint8_t input[256], output[16];
  size_t input_length, input_offset, output_length;
  unsigned int writes;
  uint64_t now;
  bool write_fail;
};

static struct model_s model;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && timeout_us >= 1 && timeout_us <= 1000000 &&
         count <= sizeof(model.output));
  model.writes++;
  if (model.write_fail)
    {
      return -EIO;
    }
  memcpy(model.output, bytes, count);
  model.output_length = count;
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

static void setup(struct hci_transport_s *transport,
                  struct hci_le_connections_s *connections,
                  const uint8_t *input, size_t length)
{
  memset(&model, 0, sizeof(model));
  assert(length <= sizeof(model.input));
  if (length != 0)
    {
      memcpy(model.input, input, length);
    }
  model.input_length = length;
  memset(transport, 0, sizeof(*transport));
  memset(connections, 0, sizeof(*connections));
  assert(!hci_transport_initialize(transport, &ops));
}

static size_t append(uint8_t *input, size_t length, const uint8_t *packet,
                     size_t packet_length)
{
  memcpy(input + length, packet, packet_length);
  return length + packet_length;
}

static struct hci_le_connection_complete_s result(uint16_t handle)
{
  struct hci_le_connection_complete_s value = {0};
  value.handle = handle;
  value.address_type = HCI_LE_ADDRESS_RANDOM;
  value.address[0] = (uint8_t)handle;
  value.address[5] = 6;
  return value;
}

static size_t disconnection(uint8_t *packet, uint8_t status, uint16_t handle,
                            uint8_t reason)
{
  packet[0] = 4; packet[1] = HCI_EVENT_DISCONNECTION_COMPLETE;
  packet[2] = 4;
  packet[3] = status;
  packet[4] = (uint8_t)handle;
  packet[5] = (uint8_t)(handle >> 8);
  packet[6] = reason;
  return 7;
}

struct callback_s
{
  unsigned int calls;
  uint8_t event;
  bool fail;
};

static int event_callback(void *argument,
                          const struct hci_h4_event_packet_s *event)
{
  struct callback_s *callback = argument;
  callback->calls++;
  callback->event = event->event;
  return callback->fail ? -EIO : 0;
}

static void lifecycle(void)
{
  const uint8_t disconnect1[] =
    {0x04, 0x0f, 0x04, 0, 1, 0x06, 0x04};
  const uint8_t hardware_error[] = {0x04, 0x10, 1, 0x42};
  uint8_t event[7];
  uint8_t input[128];
  size_t length = 0;
  length = append(input, length, disconnect1, sizeof(disconnect1));
  length = append(input, length, hardware_error, sizeof(hardware_error));
  size_t done = disconnection(event, 0, 1, 0x13);
  length = append(input, length, event, done);
  length = append(input, length, disconnect1, sizeof(disconnect1));
  done = disconnection(event, 5, 2, 0x13);
  length = append(input, length, event, done);
  length = append(input, length, disconnect1, sizeof(disconnect1));
  done = disconnection(event, 0, 2, 0x16);
  length = append(input, length, event, done);

  struct hci_transport_s transport;
  struct hci_le_connections_s connections;
  struct callback_s callback = {0};
  bool received = false;
  setup(&transport, &connections, input, length);
  assert(!hci_le_connections_initialize(&connections, &transport));
  struct hci_le_connection_complete_s one = result(1);
  struct hci_le_connection_complete_s two = result(2);
  assert(!hci_le_connections_add(&connections, &one));
  assert(!hci_le_connections_add(&connections, &two));
  assert(hci_le_connections_uninitialize(&connections) == -EBUSY);
  assert(!hci_le_connections_disconnect(&connections, 1, 0x13, 1000, NULL,
                                        NULL));
  assert(model.output_length == 7 && model.output[1] == 0x06 &&
         model.output[2] == 0x04 && model.output[4] == 1 &&
         model.output[6] == 0x13 && connections.slots[0].disconnecting);
  assert(hci_le_connections_disconnect(&connections, 1, 0x13, 1000, NULL,
                                       NULL) == -EBUSY);
  assert(!hci_le_connections_receive(&connections, 1000, event_callback,
                                     &callback, &received));
  assert(received && callback.calls == 1 && callback.event == 0x10);
  assert(!hci_le_connections_receive(&connections, 1000, NULL, NULL,
                                     &received));
  assert(received && !connections.slots[0].active &&
         connections.last_disconnection_valid &&
         connections.last_disconnection.handle == 1 &&
         connections.last_disconnection.status == 0 &&
         connections.last_disconnection.reason == 0x13);

  assert(!hci_le_connections_disconnect(&connections, 2, 0x13, 1000, NULL,
                                        NULL));
  assert(connections.slots[1].disconnecting);
  assert(!hci_le_connections_receive(&connections, 1000, NULL, NULL,
                                     &received));
  assert(received && connections.slots[1].active &&
         !connections.slots[1].disconnecting &&
         connections.last_disconnection.status == 5);
  assert(!hci_le_connections_disconnect(&connections, 2, 0x16, 1000, NULL,
                                        NULL));
  assert(!hci_le_connections_receive(&connections, 1000, NULL, NULL,
                                     &received));
  assert(!connections.slots[1].active &&
         connections.last_disconnection.reason == 0x16);
  assert(hci_le_connections_receive(&connections, 100, NULL, NULL,
                                    &received) == -ETIMEDOUT &&
         !received && !transport.fault);
  assert(!hci_le_connections_uninitialize(&connections));
}

static void slots_and_command_failures(void)
{
  const uint8_t command_status[] =
    {0x04, 0x0f, 0x04, 0, 1, 0x06, 0x04};
  const uint8_t failed_status[] =
    {0x04, 0x0f, 0x04, 0x0c, 1, 0x06, 0x04};
  const uint8_t immediate_complete[] =
    {0x04, 0x0e, 0x04, 1, 0x06, 0x04, 0};
  struct hci_transport_s transport;
  struct hci_le_connections_s connections;
  setup(&transport, &connections, command_status, sizeof(command_status));
  assert(!hci_le_connections_initialize(&connections, &transport));
  struct hci_le_connection_complete_s value = result(1);
  assert(!hci_le_connections_add(&connections, &value));
  assert(hci_le_connections_add(&connections, &value) == -EINVAL);
  value.handle = 0x1000;
  assert(hci_le_connections_add(&connections, &value) == -EINVAL);
  value = result(3); value.status = 1;
  assert(hci_le_connections_add(&connections, &value) == -EINVAL);
  assert(hci_le_connections_disconnect(&connections, 9, 0x13, 1000, NULL,
                                       NULL) == -ENODEV);
  assert(hci_le_connections_disconnect(&connections, 1, 0, 1000, NULL,
                                       NULL) == -EINVAL && model.writes == 0);
  for (uint16_t handle = 2; handle <= 4; handle++)
    {
      value = result(handle);
      assert(!hci_le_connections_add(&connections, &value));
    }
  value = result(5);
  assert(hci_le_connections_add(&connections, &value) == -ENOMEM);

  setup(&transport, &connections, failed_status, sizeof(failed_status));
  assert(!hci_le_connections_initialize(&connections, &transport));
  value = result(1);
  assert(!hci_le_connections_add(&connections, &value));
  assert(hci_le_connections_disconnect(&connections, 1, 0x13, 1000, NULL,
                                       NULL) == -EIO &&
         !connections.slots[0].disconnecting && !transport.fault);
  setup(&transport, &connections, immediate_complete,
        sizeof(immediate_complete));
  assert(!hci_le_connections_initialize(&connections, &transport));
  assert(!hci_le_connections_add(&connections, &value));
  assert(hci_le_connections_disconnect(&connections, 1, 0x13, 1000, NULL,
                                       NULL) == -EPROTO &&
         !connections.slots[0].disconnecting && !transport.fault);
  setup(&transport, &connections, command_status, sizeof(command_status));
  assert(!hci_le_connections_initialize(&connections, &transport));
  assert(!hci_le_connections_add(&connections, &value));
  model.write_fail = true;
  assert(hci_le_connections_disconnect(&connections, 1, 0x13, 1000, NULL,
                                       NULL) == -EIO && transport.fault &&
         connections.slots[0].active &&
         !connections.slots[0].disconnecting);
  assert(hci_le_connections_uninitialize(&connections) == -EUCLEAN);
}

static void receive_faults_and_untracked(void)
{
  uint8_t malformed[] =
    {0x04, HCI_EVENT_DISCONNECTION_COMPLETE, 3, 0, 1, 0};
  uint8_t event[7];
  struct hci_transport_s transport;
  struct hci_le_connections_s connections;
  struct hci_le_connection_complete_s value = result(1);
  bool received = false;
  setup(&transport, &connections, malformed, sizeof(malformed));
  assert(!hci_le_connections_initialize(&connections, &transport));
  assert(!hci_le_connections_add(&connections, &value));
  assert(hci_le_connections_receive(&connections, 1000, NULL, NULL,
                                    &received) == -EPROTO &&
         transport.fault && connections.slots[0].active &&
         !connections.last_disconnection_valid);
  assert(hci_le_connections_uninitialize(&connections) == -EUCLEAN);

  setup(&transport, &connections, NULL, 0);
  assert(!hci_le_connections_initialize(&connections, &transport));
  assert(!hci_le_connections_add(&connections, &value));
  size_t done = disconnection(event, 0, 9, 0x13);
  memcpy(model.input, event, done);
  model.input_length = done;
  model.input_offset = 0;
  assert(hci_le_connections_receive(&connections, 1000, NULL, NULL,
                                    &received) == -ENOMSG &&
         transport.fault && connections.slots[0].active);

  setup(&transport, &connections, NULL, 0);
  assert(!hci_le_connections_initialize(&connections, &transport));
  assert(!hci_le_connections_add(&connections, &value));
  done = disconnection(event, 0, 1, 0x13);
  memcpy(model.input, event, done);
  model.input_length = done;
  model.input_offset = 0;
  assert(!hci_le_connections_receive(&connections, 1000, NULL, NULL,
                                     &received));
  assert(received && !connections.slots[0].active);

  const uint8_t hardware_error[] = {4, 0x10, 1, 0x42};
  struct callback_s callback = {0};
  setup(&transport, &connections, hardware_error,
        sizeof(hardware_error));
  assert(!hci_le_connections_initialize(&connections, &transport));
  assert(!hci_le_connections_receive(&connections, 1000, event_callback,
                                     &callback, &received));
  assert(callback.calls == 1 && callback.event == 0x10);
  callback.fail = true;
  memcpy(model.input, hardware_error, sizeof(hardware_error));
  model.input_length = sizeof(hardware_error);
  model.input_offset = 0;
  assert(hci_le_connections_receive(&connections, 1000, event_callback,
                                    &callback, &received) == -EIO &&
         transport.fault);
}

static void validation(void)
{
  const uint8_t error[] = {4, 0x10, 1, 0x42};
  struct hci_transport_s transport;
  struct hci_le_connections_s connections;
  struct hci_le_connection_complete_s value = result(1);
  setup(&transport, &connections, error, sizeof(error));
  assert(hci_le_connections_initialize(NULL, &transport) == -EINVAL);
  assert(hci_le_connections_initialize(&connections, NULL) == -EINVAL);
  assert(!hci_le_connections_initialize(&connections, &transport));
  assert(hci_le_connections_initialize(&connections, &transport) == -EINVAL);
  assert(hci_le_connections_add(NULL, &value) == -ENODEV);
  assert(hci_le_connections_add(&connections, NULL) == -EINVAL);
  assert(hci_le_connections_disconnect(NULL, 1, 0x13, 1, NULL, NULL) ==
         -ENODEV);
  assert(hci_le_connections_receive(&connections, 1, NULL, NULL, NULL) ==
         -EINVAL);
  assert(!hci_le_connections_uninitialize(&connections));
  transport.fault = true;
  assert(hci_le_connections_initialize(&connections, &transport) == -EUCLEAN);
  transport.fault = false;
  assert(!hci_le_connections_initialize(&connections, &transport));
  assert(!hci_le_connections_add(&connections, &value));
  transport.fault = true;
  assert(hci_le_connections_add(&connections, &value) == -EUCLEAN);
  assert(hci_le_connections_uninitialize(&connections) == -EUCLEAN);
  setup(&transport, &connections, error, sizeof(error));
  assert(!hci_le_connections_initialize(&connections, &transport));
  assert(!hci_le_connections_add(&connections, &value));
  const struct hci_h4_event_packet_s disconnected =
    {HCI_EVENT_DISCONNECTION_COMPLETE, 4, {0, 1, 0, 0x13}};
  const struct hci_h4_event_packet_s untracked =
    {HCI_EVENT_DISCONNECTION_COMPLETE, 4, {0, 9, 0, 0x13}};
  const struct hci_h4_event_packet_s malformed =
    {HCI_EVENT_DISCONNECTION_COMPLETE, 3, {0, 1, 0}};
  bool handled = true;
  assert(hci_le_connections_event(NULL, &disconnected, &handled) ==
         -ENODEV);
  assert(hci_le_connections_event(&connections, NULL, &handled) == -EINVAL);
  assert(hci_le_connections_event(&connections, &disconnected, NULL) ==
         -EINVAL);
  assert(!hci_le_connections_event(&connections, &disconnected, &handled) &&
         handled && !connections.slots[0].active);
  setup(&transport, &connections, error, sizeof(error));
  assert(!hci_le_connections_initialize(&connections, &transport));
  assert(!hci_le_connections_add(&connections, &value));
  handled = true;
  assert(!hci_le_connections_event(&connections, &untracked, &handled) &&
         !handled && connections.slots[0].active);
  assert(hci_le_connections_event(&connections, &malformed, &handled) ==
         -EPROTO && connections.slots[0].active);
  assert(!hci_le_connections_event(&connections, &disconnected, &handled) &&
         handled && !connections.slots[0].active);
  assert(!hci_le_connections_uninitialize(&connections));
  assert(hci_le_connections_uninitialize(NULL) == -ENODEV);
}

int main(void)
{
  lifecycle();
  slots_and_command_failures();
  receive_faults_and_untracked();
  validation();
  puts("HCI LE connection tracker tests passed.");
  return 0;
}
