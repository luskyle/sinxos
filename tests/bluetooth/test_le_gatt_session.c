/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_le_gatt_session.h"

struct model_s
{
  uint8_t input[2048];
  uint8_t output[128];
  size_t input_length;
  size_t input_offset;
  size_t output_length;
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
  assert(offset + length <= sizeof(model.input));
  memcpy(output + offset, packet, length);
  return offset + length;
}

static size_t initialization(uint8_t *output)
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
  features[7 + 4] = 0x40;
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
  const uint8_t scan_params[] =
    {4, 0x0e, 4, 1, 0x0b, 0x20, 0};
  const uint8_t scan_enable[] =
    {4, 0x0e, 4, 1, 0x0c, 0x20, 0};
  size_t offset = 0;
  offset = append(output, offset, reset, sizeof(reset));
  offset = append(output, offset, version, sizeof(version));
  offset = append(output, offset, commands, sizeof(commands));
  offset = append(output, offset, features, sizeof(features));
  offset = append(output, offset, buffer, sizeof(buffer));
  offset = append(output, offset, address, sizeof(address));
  offset = append(output, offset, set_mask, sizeof(set_mask));
  offset = append(output, offset, le_mask, sizeof(le_mask));
  offset = append(output, offset, le_host, sizeof(le_host));
  offset = append(output, offset, scan_params, sizeof(scan_params));
  return append(output, offset, scan_enable, sizeof(scan_enable));
}

static const uint8_t event_mask[8] = {0x14, 0, 4, 2, 0, 0, 0, 0x20};
static const uint8_t le_event_mask[8] = {0x02, 0, 0, 0, 0, 0, 0, 0};
static const struct hci_controller_policy_s policy =
  {event_mask, le_event_mask, HCI_LE_HOST_SIMULTANEOUS};

static const struct hci_le_gatt_session_request_s request =
{
  .scan_parameters =
  {.interval = 0x10, .window = 8, .scan_type = HCI_LE_SCAN_TYPE_ACTIVE,
   .address_type = HCI_LE_ADDRESS_PUBLIC,
   .filter_policy = HCI_LE_SCAN_FILTER_ACCEPT_ALL},
  .filter_duplicates = true,
  .connection_parameters =
  {.scan_interval = 0x10, .scan_window = 8,
   .interval_min = 0x18, .interval_max = 0x28,
   .latency = 0, .supervision_timeout = 0xfa,
   .minimum_ce_length = 0x10, .maximum_ce_length = 0x20,
   .filter_policy = HCI_LE_CONNECTION_FILTER_ACCEPT_ALL,
   .peer_address_type = HCI_LE_ADDRESS_RANDOM,
   .peer_address = {1, 2, 3, 4, 5, 6},
   .own_address_type = HCI_LE_OWN_ADDRESS_PUBLIC},
  .local_att_mtu = 64
};

static const uint8_t advertising[] =
  {4, 0x3e, 15, 0x02, 1, 0, 1, 1, 2, 3, 4, 5, 6, 3, 0xaa, 0xbb, 0xcc, 0xd0};
static const uint8_t advertising_wrong_type[] =
  {4, 0x3e, 15, 0x02, 1, 0, 0, 1, 2, 3, 4, 5, 6, 3, 0xaa, 0xbb, 0xcc, 0xd0};
static const uint8_t advertising_wrong_address[] =
  {4, 0x3e, 15, 0x02, 1, 0, 1, 1, 2, 3, 4, 5, 7, 3, 0xaa, 0xbb, 0xcc, 0xd0};
static const uint8_t stop_reply[] =
  {4, 0x0e, 4, 1, 0x0c, 0x20, 0};
static const uint8_t create_status[] =
  {4, 0x0f, 4, 0, 1, 0x0d, 0x20};
static const uint8_t disconnect_status[] =
  {4, 0x0f, 4, 0, 1, 0x06, 0x04};
static const uint8_t disconnected[] =
  {4, 0x05, 4, 0, 0x45, 0x03, 0x13};

static size_t connection_complete(uint8_t *output, size_t offset,
                                  uint8_t status, uint16_t handle)
{
  const uint8_t event[] =
    {4, 0x3e, 19, 0x01, 0, 0, 0, 1, 1,
     1, 2, 3, 4, 5, 6, 0x18, 0, 0, 0, 0xf4, 1, 7};
  (void)append(output, offset, event, sizeof(event));
  output[offset + 4] = status;
  output[offset + 5] = (uint8_t)handle;
  output[offset + 6] = (uint8_t)(handle >> 8);
  return offset + sizeof(event);
}

static size_t boot_to_connection(uint8_t *input, bool successful)
{
  size_t offset = initialization(input);
  offset = append(input, offset, advertising, sizeof(advertising));
  offset = append(input, offset, stop_reply, sizeof(stop_reply));
  offset = append(input, offset, create_status, sizeof(create_status));
  return connection_complete(input, offset, successful ? 0 : 0x0c,
                             successful ? 0x345 : 0);
}

static size_t append_gatt_exchange(uint8_t *input, size_t offset)
{
  const uint8_t completion[] =
    {4, 0x13, 5, 1, 0x45, 0x03, 1, 0};
  const uint8_t packet[] =
    {2, 0x45, 0x33, 7, 0, 3, 0, 4, 0, ATT_OP_EXCHANGE_MTU_RESPONSE, 0x30,
     0};
  offset = append(input, offset, completion, sizeof(completion));
  return append(input, offset, packet, sizeof(packet));
}

static void setup(struct hci_transport_s *transport,
                  struct hci_le_gatt_session_s *session, size_t length)
{
  memset(transport, 0, sizeof(*transport));
  memset(session, 0, sizeof(*session));
  assert(!hci_transport_initialize(transport, &ops));
  model.input_length = length;
  model.input_offset = 0;
}

static unsigned int report_calls;
static unsigned int report_count;
static int report_result;

static int observe_reports(
  void *argument, const struct hci_le_advertising_report_s *reports,
  unsigned int count)
{
  assert(argument == &model);
  report_calls++;
  report_count = count;
  assert(reports[0].data_length == 3 && reports[0].data[0] == 0xaa);
  return report_result;
}

struct completion_log_s
{
  unsigned int count;
  uint32_t sequence;
  uint8_t result;
  uint16_t mtu;
};

static int completion(void *argument,
                      const struct hci_gatt_worker_completion_s *done)
{
  struct completion_log_s *log = argument;
  log->count++;
  log->sequence = done->sequence;
  log->result = done->result;
  log->mtu = done->client->mtu;
  return 0;
}

static void full_session_lifecycle(void)
{
  model.input_length = 0;
  memset(&model, 0, sizeof(model));
  size_t length = initialization(model.input);
  length = append(model.input, length, advertising_wrong_type,
                  sizeof(advertising_wrong_type));
  length = append(model.input, length, advertising_wrong_address,
                  sizeof(advertising_wrong_address));
  length = append(model.input, length, advertising, sizeof(advertising));
  length = append(model.input, length, stop_reply, sizeof(stop_reply));
  length = append(model.input, length, create_status, sizeof(create_status));
  length = connection_complete(model.input, length, 0, 0x345);
  length = append_gatt_exchange(model.input, length);
  length = append(model.input, length, disconnect_status,
                  sizeof(disconnect_status));
  length = append(model.input, length, disconnected, sizeof(disconnected));
  struct hci_transport_s transport;
  struct hci_le_gatt_session_s session;
  setup(&transport, &session, length);
  report_calls = 0;
  report_result = 0;
  assert(!hci_le_gatt_session_initialize(
           &session, &transport, &policy, 1000, NULL, NULL,
           observe_reports, &model, NULL, NULL));
  assert(session.state == HCI_LE_GATT_SESSION_IDLE && model.writes == 9);
  assert(hci_le_gatt_session_enqueue_exchange_mtu(&session, NULL) ==
         -EBUSY);
  assert(!hci_le_gatt_session_start(&session, &request, 1000, NULL, NULL));
  assert(session.state == HCI_LE_GATT_SESSION_SCANNING &&
         model.writes == 11);
  assert(hci_le_gatt_session_start(&session, &request, 1000, NULL, NULL) ==
         -EBUSY);
  assert(hci_le_gatt_session_disconnect(&session, 0x13, 1000, NULL, NULL) ==
         -EBUSY);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(report_calls == 1 && report_count == 1 &&
         session.state == HCI_LE_GATT_SESSION_SCANNING &&
         model.writes == 11);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(report_calls == 2 &&
         session.state == HCI_LE_GATT_SESSION_SCANNING &&
         model.writes == 11);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(report_calls == 3 && report_count == 1 &&
         session.state == HCI_LE_GATT_SESSION_CONNECTION_START &&
         model.writes == 12);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(session.state == HCI_LE_GATT_SESSION_CONNECTING &&
         model.writes == 13 && model.output_length == 29 &&
         model.output[1] == 0x0d && model.output[2] == 0x20);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(session.state == HCI_LE_GATT_SESSION_CONNECTED &&
         session.connection_handle == 0x345 &&
         session.acl_tx.mtu == 1021 && session.acl_tx.total_packets == 8 &&
         session.gatt.handle == 0x345 && session.worker.identity ==
           &session.worker);
  uint32_t sequence;
  assert(!hci_le_gatt_session_enqueue_exchange_mtu(&session, &sequence) &&
         sequence == 1);
  assert(hci_le_gatt_session_disconnect(&session, 0x13, 1000, NULL, NULL) ==
         -EBUSY && model.writes == 13);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1 && model.writes == 14);
  const uint8_t gatt_request[] =
    {2, 0x45, 0x33, 7, 0, 3, 0, 4, 0, ATT_OP_EXCHANGE_MTU_REQUEST, 64, 0};
  assert(model.output_length == sizeof(gatt_request) &&
         !memcmp(model.output, gatt_request, sizeof(gatt_request)));
  struct completion_log_s log;
  memset(&log, 0, sizeof(log));
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, completion,
                                  &log) == 1 && log.count == 0);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, completion,
                                  &log) == 1);
  assert(log.count == 1 && log.sequence == 1 &&
         log.result == HCI_GATT_CLIENT_MTU_COMPLETE && log.mtu == 48);
  assert(!hci_le_gatt_session_disconnect(&session, 0x13, 1000, NULL, NULL) &&
         model.writes == 15 &&
         session.connections.slots[0].disconnecting);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, completion,
                                  &log) == 1);
  assert(session.state == HCI_LE_GATT_SESSION_IDLE &&
         session.connection_handle == 0 &&
         session.worker.identity == NULL && session.gatt.identity == NULL &&
         session.acl_tx.identity == NULL);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         0);
  assert(!hci_le_gatt_session_uninitialize(&session) &&
         session.identity == NULL);
}

static void failed_connection_returns_to_idle(void)
{
  memset(&model, 0, sizeof(model));
  size_t length = boot_to_connection(model.input, false);
  struct hci_transport_s transport;
  struct hci_le_gatt_session_s session;
  setup(&transport, &session, length);
  assert(!hci_le_gatt_session_initialize(
           &session, &transport, &policy, 1000, NULL, NULL,
           observe_reports, &model, NULL, NULL));
  assert(!hci_le_gatt_session_start(&session, &request, 1000, NULL, NULL));
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(session.state == HCI_LE_GATT_SESSION_IDLE &&
         session.initiator.result_valid && !session.initiator.connected &&
         session.initiator.result.status == 0x0c &&
         session.worker.identity == NULL &&
         session.connections.slots[0].active == false);
  assert(!hci_le_gatt_session_uninitialize(&session));
}

static void validation_and_active_disconnect_fault(void)
{
  memset(&model, 0, sizeof(model));
  size_t length = initialization(model.input);
  struct hci_transport_s transport;
  struct hci_le_gatt_session_s session;
  setup(&transport, &session, length);
  assert(hci_le_gatt_session_initialize(
           NULL, &transport, &policy, 1000, NULL, NULL, NULL, NULL,
           NULL, NULL) == -EINVAL);
  assert(hci_le_gatt_session_initialize(
           &session, &transport, NULL, 1000, NULL, NULL, NULL, NULL,
           NULL, NULL) == -EINVAL);
  assert(!hci_le_gatt_session_initialize(
           &session, &transport, &policy, 1000, NULL, NULL,
           observe_reports, &model, NULL, NULL));
  assert(hci_le_gatt_session_step(&session, 0, NULL, NULL, NULL, NULL) ==
         -EINVAL);
  assert(hci_le_gatt_session_start(&session, NULL, 1000, NULL, NULL) ==
         -EINVAL);
  struct hci_le_gatt_session_request_s invalid = request;
  invalid.local_att_mtu = 22;
  unsigned int writes = model.writes;
  assert(hci_le_gatt_session_start(&session, &invalid, 1000, NULL, NULL) ==
         -EINVAL && model.writes == writes);
  invalid = request;
  invalid.local_att_mtu = 518;
  assert(hci_le_gatt_session_start(&session, &invalid, 1000, NULL, NULL) ==
         -EINVAL && model.writes == writes);
  invalid = request;
  invalid.connection_parameters.interval_max = 5;
  assert(hci_le_gatt_session_start(&session, &invalid, 1000, NULL, NULL) ==
         -EINVAL && model.writes == writes);
  invalid = request;
  invalid.connection_parameters.peer_address_type =
    HCI_LE_OWN_ADDRESS_PUBLIC_IDENTITY;
  assert(hci_le_gatt_session_start(&session, &invalid, 1000, NULL, NULL) ==
         -EINVAL && model.writes == writes);
  assert(hci_le_gatt_session_start(&session, &request, 0, NULL, NULL) ==
         -EINVAL && model.writes == writes);
  transport.fault = true;
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         -EUCLEAN);
  transport.fault = false;
  assert(!hci_le_gatt_session_uninitialize(&session));
}

static void scan_stop_and_report_failures_fault(void)
{
  const uint8_t failed_stop[] =
    {4, 0x0e, 4, 1, 0x0c, 0x20, 0x0c};
  memset(&model, 0, sizeof(model));
  size_t length = initialization(model.input);
  length = append(model.input, length, advertising, sizeof(advertising));
  length = append(model.input, length, failed_stop, sizeof(failed_stop));
  struct hci_transport_s transport;
  struct hci_le_gatt_session_s session;
  setup(&transport, &session, length);
  assert(!hci_le_gatt_session_initialize(
           &session, &transport, &policy, 1000, NULL, NULL,
           observe_reports, &model, NULL, NULL));
  assert(!hci_le_gatt_session_start(&session, &request, 1000, NULL, NULL));
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         -EIO);
  assert(session.state == HCI_LE_GATT_SESSION_FAULT && !transport.fault);
  assert(hci_le_gatt_session_uninitialize(&session) == -EUCLEAN);

  memset(&model, 0, sizeof(model));
  length = initialization(model.input);
  length = append(model.input, length, advertising, sizeof(advertising));
  setup(&transport, &session, length);
  report_result = -EACCES;
  assert(!hci_le_gatt_session_initialize(
           &session, &transport, &policy, 1000, NULL, NULL,
           observe_reports, &model, NULL, NULL));
  assert(!hci_le_gatt_session_start(&session, &request, 1000, NULL, NULL));
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         -EACCES);
  assert(session.state == HCI_LE_GATT_SESSION_FAULT && transport.fault);
  report_result = 0;
}

static void remote_disconnect_during_gatt_faults(void)
{
  memset(&model, 0, sizeof(model));
  size_t length = boot_to_connection(model.input, true);
  length = append(model.input, length, disconnected, sizeof(disconnected));
  struct hci_transport_s transport;
  struct hci_le_gatt_session_s session;
  setup(&transport, &session, length);
  assert(!hci_le_gatt_session_initialize(
           &session, &transport, &policy, 1000, NULL, NULL, NULL, NULL,
           NULL, NULL));
  assert(!hci_le_gatt_session_start(&session, &request, 1000, NULL, NULL));
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(!hci_le_gatt_session_enqueue_exchange_mtu(&session, NULL));
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         1);
  assert(session.gatt.state == HCI_GATT_CLIENT_WAITING);
  assert(hci_le_gatt_session_step(&session, 1000, NULL, NULL, NULL, NULL) ==
         -ECONNRESET);
  assert(session.state == HCI_LE_GATT_SESSION_FAULT &&
         !session.connections.slots[0].active &&
         session.worker.identity != NULL);
  assert(hci_le_gatt_session_uninitialize(&session) == -EUCLEAN);
}

int main(void)
{
  full_session_lifecycle();
  failed_connection_returns_to_idle();
  validation_and_active_disconnect_fault();
  scan_stop_and_report_failures_fault();
  remote_disconnect_during_gatt_faults();
  puts("LE GATT session tests passed.");
  return 0;
}
