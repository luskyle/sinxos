/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_le_initiator.h"

struct model_s
{
  uint8_t input[256], output[64];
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
                  struct hci_le_initiator_s *initiator,
                  const uint8_t *input, size_t length)
{
  memset(&model, 0, sizeof(model));
  assert(length <= sizeof(model.input));
  memcpy(model.input, input, length);
  model.input_length = length;
  memset(transport, 0, sizeof(*transport));
  memset(initiator, 0, sizeof(*initiator));
  assert(!hci_transport_initialize(transport, &ops));
}

static const struct hci_le_connection_parameters_s parameters =
  {.scan_interval = 0x10, .scan_window = 8,
   .interval_min = 0x18, .interval_max = 0x28,
   .latency = 0, .supervision_timeout = 0xfa,
   .minimum_ce_length = 0x10, .maximum_ce_length = 0x20,
   .filter_policy = HCI_LE_CONNECTION_FILTER_ACCEPT_ALL,
   .peer_address_type = HCI_LE_ADDRESS_RANDOM,
   .peer_address = {1, 2, 3, 4, 5, 6},
   .own_address_type = HCI_LE_OWN_ADDRESS_PUBLIC};

static const uint8_t create_status[] =
  {0x04, 0x0f, 0x04, 0x00, 0x01, 0x0d, 0x20};
static const uint8_t cancel_reply[] =
  {0x04, 0x0e, 0x04, 0x01, 0x0e, 0x20, 0x00};

static uint8_t *append(uint8_t *output, size_t *length, const uint8_t *packet,
                       size_t packet_length)
{
  assert(*length + packet_length <= sizeof(model.input));
  uint8_t *destination = output + *length;
  memcpy(destination, packet, packet_length);
  *length += packet_length;
  return destination;
}

static size_t complete_event(uint8_t *packet, uint8_t status,
                             uint16_t handle)
{
  const uint8_t event[] =
    {0x04, 0x3e, 19, 0x01, 0, 0, 0, 1, 1,
     1, 2, 3, 4, 5, 6, 0x18, 0, 0, 0, 0xf4, 1, 7};
  memcpy(packet, event, sizeof(event));
  packet[4] = status;
  packet[5] = (uint8_t)handle;
  packet[6] = (uint8_t)(handle >> 8);
  packet[7] = 0;
  return sizeof(event);
}

static void connect_reuse_and_cancel(void)
{
  uint8_t input[256], event[32];
  size_t length = 0;
  append(input, &length, create_status, sizeof(create_status));
  size_t event_length = complete_event(event, 0, 0x0345);
  append(input, &length, event, event_length);
  append(input, &length, create_status, sizeof(create_status));
  append(input, &length, cancel_reply, sizeof(cancel_reply));
  event_length = complete_event(event, 2, 0);
  append(input, &length, event, event_length);

  struct hci_transport_s transport;
  struct hci_le_initiator_s initiator;
  bool received = true;
  setup(&transport, &initiator, input, length);
  assert(!hci_le_initiator_initialize(&initiator, &transport));
  assert(!hci_le_initiator_start(&initiator, &parameters, 1000, NULL, NULL));
  assert(initiator.state == HCI_LE_INITIATOR_PENDING &&
         model.writes == 1 && model.output_length == 29 &&
         model.output[1] == 0x0d && model.output[2] == 0x20 &&
         model.output[3] == 25);
  assert(hci_le_initiator_start(&initiator, &parameters, 1000, NULL, NULL) ==
         -EBUSY && model.writes == 1);
  assert(!hci_le_initiator_receive(&initiator, 1000, NULL, NULL, &received));
  assert(received && initiator.state == HCI_LE_INITIATOR_IDLE &&
         initiator.result_valid && initiator.connected &&
         initiator.result.handle == 0x0345 && initiator.result.role == 0);
  assert(!hci_le_initiator_cancel(&initiator, 1000, NULL, NULL) &&
         model.writes == 1);

  assert(!hci_le_initiator_start(&initiator, &parameters, 1000, NULL, NULL));
  assert(!initiator.result_valid && !initiator.connected &&
         initiator.state == HCI_LE_INITIATOR_PENDING);
  assert(!hci_le_initiator_cancel(&initiator, 1000, NULL, NULL));
  assert(initiator.state == HCI_LE_INITIATOR_CANCELLING &&
         model.output_length == 4 && model.output[1] == 0x0e &&
         model.output[2] == 0x20);
  unsigned int writes = model.writes;
  assert(!hci_le_initiator_cancel(&initiator, 1000, NULL, NULL) &&
         model.writes == writes &&
         initiator.state == HCI_LE_INITIATOR_CANCELLING);
  assert(!hci_le_initiator_receive(&initiator, 1000, NULL, NULL, &received));
  assert(received && initiator.state == HCI_LE_INITIATOR_IDLE &&
         initiator.result_valid && !initiator.connected &&
         initiator.result.status == 2);
  assert(!hci_le_initiator_uninitialize(&initiator));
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

static void timeout_cancel_and_routing(void)
{
  uint8_t input[256], event[32];
  size_t length = 0;
  append(input, &length, create_status, sizeof(create_status));
  struct hci_transport_s transport;
  struct hci_le_initiator_s initiator;
  bool received = true;
  setup(&transport, &initiator, input, length);
  assert(!hci_le_initiator_initialize(&initiator, &transport));
  assert(!hci_le_initiator_start(&initiator, &parameters, 1000, NULL, NULL));
  assert(hci_le_initiator_receive(&initiator, 100, NULL, NULL, &received) ==
         -ETIMEDOUT && !received && !transport.fault &&
         initiator.state == HCI_LE_INITIATOR_PENDING);
  assert(hci_le_initiator_uninitialize(&initiator) == -EBUSY);

  const uint8_t failed_cancel[] =
    {0x04, 0x0e, 0x04, 0x01, 0x0e, 0x20, 0x0c};
  memcpy(model.input, failed_cancel, sizeof(failed_cancel));
  model.input_length = sizeof(failed_cancel);
  model.input_offset = 0;
  assert(hci_le_initiator_cancel(&initiator, 1000, NULL, NULL) == -EIO &&
         initiator.state == HCI_LE_INITIATOR_PENDING && !transport.fault);
  memcpy(model.input, cancel_reply, sizeof(cancel_reply));
  model.input_length = sizeof(cancel_reply);
  model.input_offset = 0;
  assert(!hci_le_initiator_cancel(&initiator, 1000, NULL, NULL) &&
         initiator.state == HCI_LE_INITIATOR_CANCELLING);
  size_t done = complete_event(event, 1, 0);
  memcpy(model.input, event, done);
  model.input_length = done;
  model.input_offset = 0;
  assert(!hci_le_initiator_receive(&initiator, 1000, NULL, NULL, &received) &&
         initiator.state == HCI_LE_INITIATOR_IDLE &&
         initiator.result_valid && !initiator.connected &&
         initiator.result.status == 1);

  struct callback_s callback = {0};
  const uint8_t error[] = {0x04, 0x10, 1, 0x42};
  memcpy(model.input, error, sizeof(error));
  model.input_length = sizeof(error);
  model.input_offset = 0;
  assert(!hci_le_initiator_receive(&initiator, 1000, event_callback,
                                   &callback, &received));
  assert(received && callback.calls == 1 && callback.event == 0x10);
  assert(!hci_le_initiator_uninitialize(&initiator));
}

static void command_failures_and_policy(void)
{
  struct hci_transport_s transport;
  struct hci_le_initiator_s initiator;
  const uint8_t failed_status[] =
    {0x04, 0x0f, 0x04, 0x0c, 0x01, 0x0d, 0x20};
  setup(&transport, &initiator, failed_status, sizeof(failed_status));
  assert(!hci_le_initiator_initialize(&initiator, &transport));
  assert(hci_le_initiator_start(&initiator, &parameters, 1000, NULL, NULL) ==
         -EIO && initiator.state == HCI_LE_INITIATOR_IDLE &&
         !initiator.result_valid && !transport.fault);

  const uint8_t immediate_complete[] =
    {0x04, 0x0e, 0x04, 0x01, 0x0d, 0x20, 0x00};
  setup(&transport, &initiator, immediate_complete,
        sizeof(immediate_complete));
  assert(!hci_le_initiator_initialize(&initiator, &transport));
  assert(hci_le_initiator_start(&initiator, &parameters, 1000, NULL, NULL) ==
         -EPROTO && initiator.state == HCI_LE_INITIATOR_IDLE);

  struct hci_le_connection_parameters_s bad = parameters;
  bad.scan_window = bad.scan_interval + 1;
  setup(&transport, &initiator, create_status, sizeof(create_status));
  assert(!hci_le_initiator_initialize(&initiator, &transport));
  assert(hci_le_initiator_start(&initiator, &bad, 1000, NULL, NULL) ==
         -EINVAL && model.writes == 0 &&
         initiator.state == HCI_LE_INITIATOR_IDLE);
  assert(hci_le_initiator_start(&initiator, NULL, 1000, NULL, NULL) ==
         -EINVAL);
  setup(&transport, &initiator, create_status, sizeof(create_status));
  assert(!hci_le_initiator_initialize(&initiator, &transport));
  model.write_fail = true;
  assert(hci_le_initiator_start(&initiator, &parameters, 1000, NULL, NULL) ==
         -EIO && transport.fault &&
         initiator.state == HCI_LE_INITIATOR_IDLE);
  assert(hci_le_initiator_uninitialize(&initiator) == -EUCLEAN);

  const uint8_t empty[] = {0};
  setup(&transport, &initiator, empty, 0);
  assert(hci_le_initiator_initialize(NULL, &transport) == -EINVAL);
  assert(hci_le_initiator_initialize(&initiator, NULL) == -EINVAL);
  assert(!hci_le_initiator_initialize(&initiator, &transport));
  assert(hci_le_initiator_initialize(&initiator, &transport) == -EINVAL);
  assert(hci_le_initiator_start(NULL, &parameters, 1000, NULL, NULL) ==
         -ENODEV);
  assert(hci_le_initiator_cancel(NULL, 1000, NULL, NULL) == -ENODEV);
  assert(hci_le_initiator_receive(NULL, 1, NULL, NULL, NULL) == -ENODEV);
  assert(hci_le_initiator_receive(&initiator, 1, NULL, NULL, NULL) ==
         -EINVAL);
  assert(hci_le_initiator_uninitialize(NULL) == -ENODEV);
  assert(!hci_le_initiator_uninitialize(&initiator));
  transport.fault = true;
  assert(hci_le_initiator_initialize(&initiator, &transport) == -EUCLEAN);
  transport.fault = false;
  assert(!hci_le_initiator_initialize(&initiator, &transport));
}

static void receive_fault_atomicity(void)
{
  uint8_t input[256], event[32];
  size_t length = 0;
  append(input, &length, create_status, sizeof(create_status));
  size_t done = complete_event(event, 0, 1);
  event[done - 1] = 7; /* valid terminal event appears after truncation tests */
  append(input, &length, event, done);

  struct hci_transport_s transport;
  struct hci_le_initiator_s initiator;
  bool received = true;
  setup(&transport, &initiator, input, length);
  assert(!hci_le_initiator_initialize(&initiator, &transport));
  assert(!hci_le_initiator_start(&initiator, &parameters, 1000, NULL, NULL));
  const uint8_t malformed[] =
    {0x04, 0x3e, 18, 0x01, 0, 1, 0, 0, 1,
     1, 2, 3, 4, 5, 6, 0x18, 0, 0, 0, 0xf4, 1};
  memcpy(model.input, malformed, sizeof(malformed));
  model.input_length = sizeof(malformed);
  model.input_offset = 0;
  assert(hci_le_initiator_receive(&initiator, 1000, NULL, NULL, &received) ==
         -EPROTO && transport.fault &&
         initiator.state == HCI_LE_INITIATOR_PENDING &&
         !initiator.result_valid);
  assert(hci_le_initiator_uninitialize(&initiator) == -EUCLEAN);

  setup(&transport, &initiator, create_status, sizeof(create_status));
  assert(!hci_le_initiator_initialize(&initiator, &transport));
  assert(!hci_le_initiator_start(&initiator, &parameters, 1000, NULL, NULL));
  const uint8_t error[] = {0x04, 0x10, 1, 0x42};
  memcpy(model.input, error, sizeof(error));
  model.input_length = sizeof(error);
  model.input_offset = 0;
  assert(hci_le_initiator_receive(&initiator, 1000, NULL, NULL, &received) ==
         -ENOMSG && transport.fault &&
         initiator.state == HCI_LE_INITIATOR_PENDING);
}

int main(void)
{
  connect_reuse_and_cancel();
  timeout_cancel_and_routing();
  command_failures_and_policy();
  receive_fault_atomicity();
  puts("HCI LE initiator tests passed.");
  return 0;
}
