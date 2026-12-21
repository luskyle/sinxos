/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_le_advertiser.h"

struct model_s
{
  uint8_t input[512], output[64], history[32][64];
  size_t history_length[32];
  size_t input_length, input_offset, output_length;
  uint16_t opcodes[32];
  unsigned int writes;
  uint64_t now;
};

static struct model_s model;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && timeout_us >= 1 && timeout_us <= 1000000 &&
         count <= sizeof(model.output));
  if (model.writes < sizeof(model.opcodes) / sizeof(model.opcodes[0]))
    {
      model.opcodes[model.writes] =
        (uint16_t)bytes[1] | (uint16_t)((uint16_t)bytes[2] << 8);
      memcpy(model.history[model.writes], bytes, count);
      model.history_length[model.writes] = count;
    }
  model.writes++;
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

static size_t append(uint8_t *output, size_t offset,
                     const uint8_t *packet, size_t length)
{
  memcpy(output + offset, packet, length);
  return offset + length;
}

static size_t initialization(uint8_t *output, unsigned int write_limit)
{
  const uint8_t reset[] =
    {0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  const uint8_t version[] =
    {0x04, 0x0e, 0x0c, 0x01, 0x01, 0x10, 0x00,
     0x09, 0x34, 0x12, 0x09, 0x0f, 0x00, 0x56, 0x78};
  uint8_t commands[71];
  memset(commands, 0, sizeof(commands));
  commands[0] = 4; commands[1] = 0x0e; commands[2] = 68;
  commands[3] = 1; commands[4] = 2; commands[5] = 0x10; commands[6] = 0;
  uint8_t features[] =
    {4, 0x0e, 12, 1, 3, 0x10, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  features[7 + 4] = write_limit >= 40 ? 0x20 : 0x40;
  const uint8_t buffer[] =
    {4, 0x0e, 11, 1, 5, 0x10, 0, 0xfd, 0x03, 0, 8, 0, 0, 0};
  const uint8_t address[] =
    {4, 0x0e, 10, 1, 9, 0x10, 0, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
  const uint8_t set_mask[] =
    {4, 0x0e, 4, 1, 1, 0x0c, 0};
  const uint8_t le_mask[] =
    {4, 0x0e, 4, 1, 1, 0x20, 0};
  const uint8_t le_host[] =
    {4, 0x0e, 4, 1, 0x6d, 0x0c, 0};
  size_t length = 0;
  length = append(output, length, reset, sizeof(reset));
  length = append(output, length, version, sizeof(version));
  length = append(output, length, commands, sizeof(commands));
  length = append(output, length, features, sizeof(features));
  length = append(output, length, buffer, sizeof(buffer));
  length = append(output, length, address, sizeof(address));
  length = append(output, length, set_mask, sizeof(set_mask));
  length = append(output, length, le_mask, sizeof(le_mask));
  if (write_limit >= 40)
    {
      return length;
    }
  return append(output, length, le_host, sizeof(le_host));
}

static size_t start_replies(uint8_t *output, size_t length,
                            unsigned int fail_index)
{
  const uint8_t opcodes[] = {0x06, 0x08, 0x09, 0x0a};
  for (unsigned int i = 0; i < sizeof(opcodes); i++)
    {
      const uint8_t reply[] =
        {0x04, 0x0e, 0x04, 0x01, opcodes[i], 0x20,
         i == fail_index ? 0x0c : 0x00};
      length = append(output, length, reply, sizeof(reply));
    }
  return length;
}

static size_t connection_event(uint8_t *output, size_t length, uint8_t status,
                               uint8_t role)
{
  const uint8_t event[] =
    {0x04, 0x3e, 19, 0x01, status, 0x01, 0x02, role, 0x01,
     0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x18, 0x00, 0x00, 0x00,
     0xfa, 0x00, 0x00};
  return append(output, length, event, sizeof(event));
}

static void setup(struct hci_transport_s *transport, const uint8_t *input,
                  size_t length, struct hci_le_advertiser_s *advertiser)
{
  memset(&model, 0, sizeof(model));
  memset(advertiser, 0, sizeof(*advertiser));
  assert(length <= sizeof(model.input));
  memcpy(model.input, input, length);
  model.input_length = length;
  memset(transport, 0, sizeof(*transport));
  assert(!hci_transport_initialize(transport, &ops));
}

static void replace_input(const uint8_t *input, size_t length)
{
  assert(length <= sizeof(model.input));
  memcpy(model.input, input, length);
  model.input_length = length;
  model.input_offset = 0;
}

static const uint8_t event_mask[8] = {0x14, 0, 4, 2, 0, 0, 0, 0x20};
static const uint8_t le_event_mask[8] = {0x01, 0, 0, 0, 0, 0, 0, 0};
static const struct hci_controller_policy_s policy =
  {event_mask, le_event_mask, HCI_LE_HOST_SIMULTANEOUS};
static const struct hci_le_advertising_parameters_s parameters =
  {.interval_min = 0x0020, .interval_max = 0x0040,
   .type = HCI_LE_ADV_TYPE_CONNECTABLE_UNDIRECTED,
   .own_address_type = HCI_LE_OWN_ADDRESS_PUBLIC,
   .peer_address_type = HCI_LE_ADDRESS_PUBLIC,
   .peer_address = {0, 0, 0, 0, 0, 0},
   .channel_map = HCI_LE_ADV_CHANNELS_ALL,
   .filter_policy = HCI_LE_ADV_FILTER_ACCEPT_ALL};

static struct hci_le_advertiser_s *active;
static unsigned int connection_calls, other_calls;
static int connection_result, other_result;
static uint8_t other_event;
static struct hci_le_connection_complete_s observed;

static int connection_callback(void *argument,
                               const struct hci_le_connection_complete_s *value)
{
  assert(argument == &model && active != NULL && !active->advertising);
  connection_calls++;
  observed = *value;
  return connection_result;
}

static int other_callback(void *argument,
                          const struct hci_h4_event_packet_s *event)
{
  assert(argument == &model);
  other_calls++;
  other_event = event->event;
  return other_result;
}

static void advertising_lifecycle(void)
{
  uint8_t input[512];
  struct hci_transport_s transport;
  struct hci_le_advertiser_s advertiser;
  bool received = true;
  size_t length = initialization(input, 30);
  length = start_replies(input, length, 0xff);
  const uint8_t other[] = {0x04, 0x10, 0x01, 0x42};
  length = append(input, length, other, sizeof(other));
  length = connection_event(input, length, 0, HCI_LE_ROLE_PERIPHERAL);
  setup(&transport, input, length, &advertiser);
  active = &advertiser;
  connection_calls = other_calls = 0;
  connection_result = other_result = 0;
  assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                       1000, NULL, NULL));
  assert(!advertiser.advertising && model.writes == 9);
  assert(hci_le_advertiser_receive(&advertiser, 100, connection_callback,
                                   &model, other_callback, &model,
                                   &received) == -EINVAL);
  const uint8_t advertising_data[] = {2, 1, 6};
  const uint8_t scan_response[] = {3, 9, 'S', 'X'};
  assert(!hci_le_advertiser_start(
           &advertiser, &parameters, advertising_data,
           sizeof(advertising_data), scan_response, sizeof(scan_response),
           1000, NULL, NULL));
  assert(advertiser.advertising && model.writes == 13 &&
         model.opcodes[9] == HCI_OP_LE_SET_ADVERTISING_PARAMETERS &&
         model.opcodes[10] == HCI_OP_LE_SET_ADVERTISING_DATA &&
         model.opcodes[11] == HCI_OP_LE_SET_SCAN_RESPONSE_DATA &&
         model.opcodes[12] == HCI_OP_LE_SET_ADVERTISING_ENABLE &&
         advertiser.advertising_length == sizeof(advertising_data) &&
         advertiser.scan_response_length == sizeof(scan_response) &&
         !memcmp(advertiser.advertising_data, advertising_data,
                 sizeof(advertising_data)) &&
         !memcmp(advertiser.scan_response_data, scan_response,
                 sizeof(scan_response)) &&
         advertiser.parameters.interval_max == parameters.interval_max);
  assert(model.history_length[9] == 19 && model.history[9][4] == 0x20 &&
         model.history[9][7] == 0x00 && model.history[9][17] == 7 &&
         model.history_length[10] == 36 && model.history[10][4] == 3 &&
         !memcmp(model.history[10] + 5, advertising_data,
                 sizeof(advertising_data)) &&
         model.history_length[11] == 36 && model.history[11][4] == 4 &&
         !memcmp(model.history[11] + 5, scan_response,
                 sizeof(scan_response)) &&
         model.history_length[12] == 5 && model.history[12][4] == 1);
  for (unsigned int i = sizeof(advertising_data);
       i < sizeof(advertiser.advertising_data); i++)
    {
      assert(advertiser.advertising_data[i] == 0);
    }
  assert(hci_le_advertiser_start(
           &advertiser, &parameters, advertising_data,
           sizeof(advertising_data), scan_response, sizeof(scan_response),
           1000, NULL, NULL) == -EBUSY && model.writes == 13);
  assert(!hci_le_advertiser_receive(&advertiser, 1000,
                                    connection_callback, &model,
                                    other_callback, &model, &received));
  assert(received && other_calls == 1 && other_event == 0x10 &&
         advertiser.advertising);
  assert(!hci_le_advertiser_receive(&advertiser, 1000,
                                    connection_callback, &model,
                                    other_callback, &model, &received));
  assert(received && connection_calls == 1 && !advertiser.advertising &&
         observed.status == 0 && observed.handle == 0x0201 &&
         observed.role == HCI_LE_ROLE_PERIPHERAL &&
         observed.address_type == HCI_LE_ADDRESS_RANDOM &&
         !memcmp(observed.address, "\x01\x02\x03\x04\x05\x06", 6) &&
         observed.interval == 0x0018 && observed.supervision_timeout == 0x00fa);
  unsigned int writes = model.writes;
  assert(!hci_le_advertiser_stop(&advertiser, 1000, NULL, NULL) &&
         model.writes == writes);
  assert(hci_le_advertiser_receive(&advertiser, 1000,
                                   connection_callback, &model,
                                   other_callback, &model, &received) ==
         -EINVAL);
  assert(!hci_le_advertiser_uninitialize(&advertiser) &&
         advertiser.identity == NULL);
}

static void start_failures_and_empty_payload(void)
{
  struct hci_transport_s transport;
  struct hci_le_advertiser_s advertiser;
  for (unsigned int fail = 0; fail < 4; fail++)
    {
      uint8_t input[512];
      size_t length = initialization(input, 30);
      length = start_replies(input, length, fail);
      setup(&transport, input, length, &advertiser);
      assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                           1000, NULL, NULL));
      assert(hci_le_advertiser_start(&advertiser, &parameters, NULL, 0,
                                     NULL, 0, 1000, NULL, NULL) == -EIO);
      assert(!advertiser.advertising && model.writes == 10 + fail &&
             !transport.fault);
    }

  uint8_t input[512];
  size_t length = initialization(input, 30);
  length = start_replies(input, length, 0xff);
  setup(&transport, input, length, &advertiser);
  assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                       1000, NULL, NULL));
  unsigned int writes = model.writes;
  assert(hci_le_advertiser_start(&advertiser, NULL, NULL, 0, NULL, 0, 1000,
                                 NULL, NULL) == -EINVAL);
  assert(hci_le_advertiser_start(&advertiser, &parameters, NULL, 1, NULL, 0,
                                 1000, NULL, NULL) == -EINVAL);
  assert(hci_le_advertiser_start(&advertiser, &parameters, NULL, 0, NULL, 1,
                                 1000, NULL, NULL) == -EINVAL);
  const uint8_t too_long[32] = {0};
  assert(hci_le_advertiser_start(&advertiser, &parameters, too_long, 32,
                                 NULL, 0, 1000, NULL, NULL) == -EINVAL);
  assert(hci_le_advertiser_start(&advertiser, &parameters, NULL, 0,
                                 too_long, 32, 1000, NULL, NULL) == -EINVAL);
  assert(model.writes == writes && !transport.fault);
  assert(!hci_le_advertiser_start(&advertiser, &parameters, NULL, 0, NULL, 0,
                                  1000, NULL, NULL));
  assert(advertiser.advertising && advertiser.advertising_length == 0 &&
         advertiser.scan_response_length == 0);
  for (unsigned int i = 0; i < sizeof(advertiser.advertising_data); i++)
    {
      assert(advertiser.advertising_data[i] == 0 &&
             advertiser.scan_response_data[i] == 0);
    }
  assert(hci_le_advertiser_uninitialize(&advertiser) == -EBUSY);
}

static void timeout_and_stop_failure(void)
{
  uint8_t input[512];
  struct hci_transport_s transport;
  struct hci_le_advertiser_s advertiser;
  bool received = true;
  size_t length = initialization(input, 30);
  length = start_replies(input, length, 0xff);
  setup(&transport, input, length, &advertiser);
  assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                       1000, NULL, NULL));
  assert(!hci_le_advertiser_start(&advertiser, &parameters, NULL, 0, NULL, 0,
                                  1000, NULL, NULL));
  assert(hci_le_advertiser_receive(&advertiser, 100, connection_callback,
                                   &model, other_callback, &model,
                                   &received) == -ETIMEDOUT &&
         !received && advertiser.advertising && !transport.fault);
  const uint8_t failed_stop[] =
    {0x04, 0x0e, 0x04, 0x01, 0x0a, 0x20, 0x0c};
  replace_input(failed_stop, sizeof(failed_stop));
  assert(hci_le_advertiser_stop(&advertiser, 1000, NULL, NULL) == -EIO &&
         advertiser.advertising && !transport.fault);
  assert(hci_le_advertiser_uninitialize(&advertiser) == -EBUSY);
  const uint8_t stop_ok[] =
    {0x04, 0x0e, 0x04, 0x01, 0x0a, 0x20, 0x00};
  replace_input(stop_ok, sizeof(stop_ok));
  assert(!hci_le_advertiser_stop(&advertiser, 1000, NULL, NULL) &&
         !advertiser.advertising && model.output[4] == 0);
  unsigned int writes = model.writes;
  assert(!hci_le_advertiser_stop(&advertiser, 1000, NULL, NULL) &&
         model.writes == writes);
  assert(!hci_le_advertiser_uninitialize(&advertiser));
}

static void receive_faults_and_status(void)
{
  uint8_t input[512];
  struct hci_transport_s transport;
  struct hci_le_advertiser_s advertiser;
  bool received = true;
  size_t length = initialization(input, 30);
  length = start_replies(input, length, 0xff);
  const uint8_t empty_meta[] = {0x04, 0x3e, 0x00};
  length = append(input, length, empty_meta, sizeof(empty_meta));
  setup(&transport, input, length, &advertiser);
  active = &advertiser;
  assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                       1000, NULL, NULL));
  assert(!hci_le_advertiser_start(&advertiser, &parameters, NULL, 0, NULL, 0,
                                  1000, NULL, NULL));
  assert(hci_le_advertiser_receive(&advertiser, 1000, connection_callback,
                                   &model, other_callback, &model,
                                   &received) == -EPROTO &&
         transport.fault && advertiser.advertising);
  assert(hci_le_advertiser_uninitialize(&advertiser) == -EUCLEAN);

  length = initialization(input, 30);
  length = start_replies(input, length, 0xff);
  length = connection_event(input, length, 0, HCI_LE_ROLE_CENTRAL);
  setup(&transport, input, length, &advertiser);
  active = &advertiser;
  assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                       1000, NULL, NULL));
  assert(!hci_le_advertiser_start(&advertiser, &parameters, NULL, 0, NULL, 0,
                                  1000, NULL, NULL));
  assert(hci_le_advertiser_receive(&advertiser, 1000, connection_callback,
                                   &model, other_callback, &model,
                                   &received) == -EPROTO &&
         transport.fault && advertiser.advertising);

  const uint8_t unknown_meta[] = {0x04, 0x3e, 0x02, 0x7f, 0x00};
  length = initialization(input, 30);
  length = start_replies(input, length, 0xff);
  length = append(input, length, unknown_meta, sizeof(unknown_meta));
  setup(&transport, input, length, &advertiser);
  assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                       1000, NULL, NULL));
  assert(!hci_le_advertiser_start(&advertiser, &parameters, NULL, 0, NULL, 0,
                                  1000, NULL, NULL));
  assert(hci_le_advertiser_receive(&advertiser, 1000, connection_callback,
                                   &model, NULL, NULL, &received) == -ENOMSG &&
         transport.fault && advertiser.advertising);
  assert(hci_le_advertiser_receive(&advertiser, 1000, NULL, NULL, NULL, NULL,
                                   &received) == -EINVAL);

  const uint8_t other[] = {0x04, 0x10, 0x01, 0x42};
  length = initialization(input, 30);
  length = start_replies(input, length, 0xff);
  length = append(input, length, other, sizeof(other));
  setup(&transport, input, length, &advertiser);
  other_result = 1;
  assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                       1000, NULL, NULL));
  assert(!hci_le_advertiser_start(&advertiser, &parameters, NULL, 0, NULL, 0,
                                  1000, NULL, NULL));
  assert(hci_le_advertiser_receive(&advertiser, 1000, connection_callback,
                                   &model, other_callback, &model,
                                   &received) == -EIO && transport.fault &&
         advertiser.advertising);
  other_result = 0;

  length = initialization(input, 30);
  length = start_replies(input, length, 0xff);
  length = connection_event(input, length, 0, HCI_LE_ROLE_PERIPHERAL);
  setup(&transport, input, length, &advertiser);
  active = &advertiser;
  connection_result = -EIO;
  assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                       1000, NULL, NULL));
  assert(!hci_le_advertiser_start(&advertiser, &parameters, NULL, 0, NULL, 0,
                                  1000, NULL, NULL));
  assert(hci_le_advertiser_receive(&advertiser, 1000, connection_callback,
                                   &model, other_callback, &model,
                                   &received) == -EIO && transport.fault &&
         !advertiser.advertising);
  connection_result = 0;

  length = initialization(input, 30);
  length = start_replies(input, length, 0xff);
  length = connection_event(input, length, 0x3c, HCI_LE_ROLE_CENTRAL);
  setup(&transport, input, length, &advertiser);
  active = &advertiser;
  connection_calls = 0;
  assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                       1000, NULL, NULL));
  assert(!hci_le_advertiser_start(&advertiser, &parameters, NULL, 0, NULL, 0,
                                  1000, NULL, NULL));
  assert(!hci_le_advertiser_receive(&advertiser, 1000,
                                    connection_callback, &model,
                                    other_callback, &model, &received));
  assert(received && connection_calls == 1 && observed.status == 0x3c &&
         !advertiser.advertising && !transport.fault);
  assert(!hci_le_advertiser_uninitialize(&advertiser));
}

static void initialization_validation(void)
{
  uint8_t input[512];
  struct hci_transport_s transport;
  struct hci_le_advertiser_s advertiser;
  size_t length = initialization(input, 30);
  setup(&transport, input, length, &advertiser);
  struct hci_controller_policy_s invalid = policy;
  invalid.le_event_mask = NULL;
  assert(hci_le_advertiser_initialize(&advertiser, &transport, &invalid,
                                      1000, NULL, NULL) == -EINVAL &&
         model.writes == 0);
  const uint8_t advertising_only[8] = {0x02, 0, 0, 0, 0, 0, 0, 0};
  invalid = policy;
  invalid.le_event_mask = advertising_only;
  assert(hci_le_advertiser_initialize(&advertiser, &transport, &invalid,
                                      1000, NULL, NULL) == -EINVAL &&
         model.writes == 0);

  length = initialization(input, 40);
  setup(&transport, input, length, &advertiser);
  assert(hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                      1000, NULL, NULL) == -ENOTSUP &&
         model.writes == 6 && advertiser.identity == NULL);

  length = initialization(input, 30);
  setup(&transport, input, length, &advertiser);
  assert(!hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                       1000, NULL, NULL));
  unsigned int writes = model.writes;
  assert(hci_le_advertiser_initialize(&advertiser, &transport, &policy,
                                      1000, NULL, NULL) == -EINVAL &&
         model.writes == writes);
  assert(hci_le_advertiser_initialize(NULL, &transport, &policy, 1000, NULL,
                                      NULL) == -EINVAL);
  assert(hci_le_advertiser_initialize(&advertiser, NULL, &policy, 1000, NULL,
                                      NULL) == -EINVAL);
  assert(hci_le_advertiser_receive(NULL, 1, connection_callback, NULL, NULL,
                                   NULL, NULL) == -ENODEV);
  assert(hci_le_advertiser_stop(NULL, 1000, NULL, NULL) == -ENODEV);
  assert(hci_le_advertiser_uninitialize(NULL) == -ENODEV);
  assert(!hci_le_advertiser_uninitialize(&advertiser));
}

int main(void)
{
  advertising_lifecycle();
  start_failures_and_empty_payload();
  timeout_and_stop_failure();
  receive_faults_and_status();
  initialization_validation();
  puts("HCI LE advertiser tests passed.");
  return 0;
}
