/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/gatt_worker.h"

struct write_record_s
{
  uint8_t bytes[600];
  size_t length;
};

struct model_s
{
  const uint8_t *input;
  size_t input_length;
  size_t input_offset;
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
                  struct hci_gatt_worker_s *worker,
                  uint16_t tx_mtu, uint16_t credits, uint16_t local_mtu,
                  const uint8_t *input, size_t input_length,
                  hci_gatt_worker_notification_fn notification,
                  void *notification_argument)
{
  memset(&model, 0, sizeof(model));
  model.input = input;
  model.input_length = input_length;
  memset(transport, 0, sizeof(*transport));
  memset(tx, 0, sizeof(*tx));
  memset(client, 0, sizeof(*client));
  memset(worker, 0, sizeof(*worker));
  assert(!hci_transport_initialize(transport, &ops));
  assert(!hci_acl_tx_initialize(tx, transport, tx_mtu, credits));
  assert(!hci_gatt_client_initialize(client, tx, 0x123, local_mtu));
  assert(!hci_gatt_worker_initialize(worker, client, notification,
                                     notification_argument));
}

static size_t append_completion(uint8_t *output, size_t offset)
{
  const uint8_t completion[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0};
  assert(offset + sizeof(completion) <= 8192);
  memcpy(output + offset, completion, sizeof(completion));
  return offset + sizeof(completion);
}

static size_t append_att_packet(uint8_t *output, size_t offset,
                                const uint8_t *att, size_t att_length)
{
  assert(att_length <= ATT_MAX_PDU);
  size_t l2cap_length = L2CAP_BASIC_HEADER_SIZE + att_length;
  assert(l2cap_length <= HCI_H4_ACL_MAX_PAYLOAD);
  assert(offset + HCI_H4_ACL_HEADER_SIZE + l2cap_length <= 8192);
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

static size_t append_att_response(uint8_t *output, size_t offset,
                                  const uint8_t *att, size_t att_length)
{
  offset = append_completion(output, offset);
  return append_att_packet(output, offset, att, att_length);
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

static void check_att_write(unsigned int index, const uint8_t *att,
                            size_t att_length)
{
  uint8_t frame[L2CAP_BASIC_HEADER_SIZE + ATT_MAX_PDU];
  size_t frame_length;
  assert(!l2cap_basic_encode(ATT_CID_FIXED, att, att_length, frame,
                             sizeof(frame), &frame_length));
  check_write(index, HCI_ACL_PB_COMPLETE, (uint16_t)frame_length, frame);
}

struct completion_record_s
{
  uint32_t sequence;
  int status;
  uint8_t operation;
  uint8_t result;
  uint8_t error_code;
  uint16_t value_length;
  uint8_t service_count;
  uint8_t characteristic_count;
  uint8_t descriptor_count;
  uint16_t value_offset;
  uint16_t write_length;
  uint16_t subscription_mask;
  uint16_t mtu;
  unsigned int writes;
};

struct completion_log_s
{
  struct completion_record_s records[16];
  unsigned int count;
};

static int record_completion(void *argument,
                             const struct hci_gatt_worker_completion_s *done)
{
  struct completion_log_s *log = argument;
  assert(log->count < sizeof(log->records) / sizeof(log->records[0]));
  struct completion_record_s *record = &log->records[log->count++];
  record->sequence = done->sequence;
  record->status = done->status;
  record->operation = done->operation;
  record->result = done->result;
  record->error_code = done->error_code;
  record->value_length = done->client->value_length;
  record->service_count = done->client->service_count;
  record->characteristic_count = done->client->characteristic_count;
  record->descriptor_count = done->client->descriptor_count;
  record->value_offset = done->client->value_offset;
  record->write_length = done->client->write_length;
  record->subscription_mask = done->client->subscription_mask;
  record->mtu = done->client->mtu;
  record->writes = model.write_count;
  return 0;
}

static void drive(struct hci_gatt_worker_s *worker, struct completion_log_s *log,
                  unsigned int expected)
{
  unsigned int calls = 0;
  while (log->count < expected)
    {
      assert(++calls < 128);
      int ret = hci_gatt_worker_step(worker, 100, NULL, NULL,
                                     record_completion, log);
      assert(ret >= 0);
    }
}

static void initialization_and_queue_limits(void)
{
  const uint8_t empty[] = {0};
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  struct hci_gatt_worker_s worker;
  setup(&transport, &tx, &client, &worker, 64, 2, 64, empty, 0, NULL, NULL);
  assert(!hci_gatt_worker_uninitialize(&worker));
  assert(hci_gatt_worker_initialize(NULL, &client, NULL, NULL) == -EINVAL);
  assert(hci_gatt_worker_initialize(&worker, NULL, NULL, NULL) == -EINVAL);
  client.long_read_active = true;
  assert(hci_gatt_worker_initialize(&worker, &client, NULL, NULL) == -EBUSY);
  client.long_read_active = false;
  client.notification_valid = true;
  assert(hci_gatt_worker_initialize(&worker, &client, NULL, NULL) == -EBUSY);
  client.notification_valid = false;
  tx.fault = true;
  assert(hci_gatt_worker_initialize(&worker, &client, NULL, NULL) ==
         -EUCLEAN);
  tx.fault = false;
  assert(!hci_gatt_worker_initialize(&worker, &client, NULL, NULL));
  assert(hci_gatt_worker_initialize(&worker, &client, NULL, NULL) == -EINVAL);
  assert(hci_gatt_worker_enqueue_exchange_mtu(NULL, NULL) == -ENODEV);
  assert(hci_gatt_worker_step(&worker, 0, NULL, NULL, NULL, NULL) == -EINVAL);
  assert(hci_gatt_worker_enqueue_discover_services(
           &worker, 0, 1, NULL) == -EINVAL);
  assert(hci_gatt_worker_enqueue_discover_services(
           &worker, 2, 1, NULL) == -EINVAL);
  assert(hci_gatt_worker_enqueue_read_attribute(&worker, 0, NULL) ==
         -EINVAL);
  assert(hci_gatt_worker_enqueue_read_blob(&worker, 0, 0, NULL) == -EINVAL);
  assert(hci_gatt_worker_enqueue_write_attribute(&worker, 0, empty, 0,
                                                 NULL) == -EINVAL);
  assert(hci_gatt_worker_enqueue_write_attribute(&worker, 1, NULL, 1,
                                                 NULL) == -EINVAL);
  assert(hci_gatt_worker_enqueue_write_attribute(
           &worker, 1, empty, HCI_GATT_MAX_VALUE + 1, NULL) == -ENOSPC);
  assert(hci_gatt_worker_enqueue_subscribe(&worker, 0, true, false, NULL) ==
         -EINVAL);
  assert(hci_gatt_worker_enqueue_read_long(&worker, 0, NULL) == -EINVAL);
  assert(hci_gatt_worker_enqueue_write_long(&worker, 0, empty, 1, NULL) ==
         -EINVAL);
  assert(hci_gatt_worker_enqueue_write_long(&worker, 1, empty, 0, NULL) ==
         -EINVAL);
  assert(worker.next_sequence == 0);
  worker.next_sequence = 0xffffffffu;
  for (unsigned int i = 0; i < HCI_GATT_WORKER_QUEUE_DEPTH; i++)
    {
      uint32_t sequence = 0;
      assert(!hci_gatt_worker_enqueue_exchange_mtu(&worker, &sequence));
      assert(sequence == i + 1u);
    }
  uint32_t untouched = 99;
  assert(hci_gatt_worker_enqueue_exchange_mtu(&worker, &untouched) == -ENOSPC);
  assert(untouched == 99 && worker.next_sequence == 8);
  assert(hci_gatt_worker_uninitialize(&worker) == -EBUSY);

  setup(&transport, &tx, &client, &worker, 64, 2, 64, empty, 0, NULL, NULL);
  worker.fault = true;
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) ==
         -EUCLEAN);
  worker.fault = false;
  tx.fault = true;
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) ==
         -EUCLEAN);
  tx.fault = false;
  client.state = HCI_GATT_CLIENT_FAULT;
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) ==
         -EUCLEAN);
  client.state = HCI_GATT_CLIENT_IDLE;
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 0);
}

static void queued_transactions_in_order(void)
{
  uint8_t input[1024];
  size_t input_length = 0;
  uint8_t att[ATT_MAX_PDU];
  size_t att_length;
  assert(!att_encode_exchange_mtu(ATT_OP_EXCHANGE_MTU_RESPONSE, 48, att,
                                  sizeof(att), &att_length));
  input_length = append_att_response(input, input_length, att, att_length);
  const uint8_t service[] =
    {ATT_OP_READ_BY_TYPE_RESPONSE, 4, 1, 0, 0, 0x18};
  input_length = append_att_response(input, input_length, service,
                                     sizeof(service));
  const uint8_t characteristics[] =
    {ATT_OP_READ_BY_TYPE_RESPONSE, 7, 2, 0, 0x0a, 3, 0, 0, 0x2a};
  input_length = append_att_response(input, input_length, characteristics,
                                     sizeof(characteristics));
  const uint8_t descriptors[] =
    {ATT_OP_FIND_INFORMATION_RESPONSE, 1, 11, 0, 2, 0x29};
  input_length = append_att_response(input, input_length, descriptors,
                                     sizeof(descriptors));
  const uint8_t value[2] = {0xaa, 0xbb};
  assert(!att_encode_read_response(value, sizeof(value), att, sizeof(att),
                                   &att_length));
  input_length = append_att_response(input, input_length, att, att_length);
  const uint8_t blob[] = {ATT_OP_READ_BLOB_RESPONSE, 0xaa, 0xbb};
  input_length = append_att_response(input, input_length, blob,
                                     sizeof(blob));
  assert(!att_encode_write_response(att, sizeof(att), &att_length));
  input_length = append_att_response(input, input_length, att, att_length);
  input_length = append_att_response(input, input_length, att, att_length);

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  struct hci_gatt_worker_s worker;
  setup(&transport, &tx, &client, &worker, 128, 2, 64, input, input_length,
        NULL, NULL);
  uint32_t sequence;
  const uint8_t written[3] = {1, 2, 3};
  assert(!hci_gatt_worker_enqueue_exchange_mtu(&worker, &sequence) &&
         sequence == 1);
  assert(!hci_gatt_worker_enqueue_discover_services(
           &worker, 1, 0x20, &sequence) && sequence == 2);
  assert(!hci_gatt_worker_enqueue_discover_characteristics(
           &worker, 1, 0x20, &sequence) && sequence == 3);
  assert(!hci_gatt_worker_enqueue_discover_descriptors(
           &worker, 11, 15, &sequence) && sequence == 4);
  assert(!hci_gatt_worker_enqueue_read_attribute(
           &worker, 0x12, &sequence) && sequence == 5);
  assert(!hci_gatt_worker_enqueue_read_blob(
           &worker, 0x21, 2, &sequence) && sequence == 6);
  assert(!hci_gatt_worker_enqueue_write_attribute(
           &worker, 0x13, written, sizeof(written), &sequence) && sequence == 7);
  assert(!hci_gatt_worker_enqueue_subscribe(
           &worker, 0x14, true, true, &sequence) && sequence == 8);
  struct completion_log_s log;
  memset(&log, 0, sizeof(log));
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL,
                              record_completion, &log) == 1);
  assert(log.count == 0 && model.input_offset == 0 &&
         client.state == HCI_GATT_CLIENT_WAITING);
  drive(&worker, &log, 8);
  assert(log.records[0].sequence == 1 &&
         log.records[0].operation == HCI_GATT_WORKER_EXCHANGE_MTU &&
         log.records[0].result == HCI_GATT_CLIENT_MTU_COMPLETE &&
         log.records[0].mtu == 48 && log.records[0].writes == 1);
  assert(log.records[1].sequence == 2 &&
         log.records[1].result == HCI_GATT_CLIENT_SERVICES_COMPLETE &&
         log.records[1].service_count == 1 && log.records[1].writes == 2);
  assert(log.records[2].sequence == 3 &&
         log.records[2].result == HCI_GATT_CLIENT_CHARACTERISTICS_COMPLETE &&
         log.records[2].characteristic_count == 1 &&
         log.records[2].writes == 3);
  assert(log.records[3].sequence == 4 &&
         log.records[3].result == HCI_GATT_CLIENT_DESCRIPTORS_COMPLETE &&
         log.records[3].descriptor_count == 1 && log.records[3].writes == 4);
  assert(log.records[4].sequence == 5 &&
         log.records[4].result == HCI_GATT_CLIENT_READ_COMPLETE &&
         log.records[4].value_length == 2 && log.records[4].writes == 5);
  assert(log.records[5].sequence == 6 &&
         log.records[5].result == HCI_GATT_CLIENT_READ_BLOB_COMPLETE &&
         log.records[5].value_length == 2 &&
         log.records[5].value_offset == 2 && log.records[5].writes == 6);
  assert(log.records[6].sequence == 7 &&
         log.records[6].result == HCI_GATT_CLIENT_WRITE_COMPLETE &&
         log.records[6].write_length == 3 && log.records[6].writes == 7);
  assert(log.records[7].sequence == 8 &&
         log.records[7].result == HCI_GATT_CLIENT_WRITE_COMPLETE &&
         log.records[7].subscription_mask == 3 && log.records[7].writes == 8);
  assert(model.write_count == 8);
  const uint8_t mtu_request[] = {ATT_OP_EXCHANGE_MTU_REQUEST, 64, 0};
  check_att_write(0, mtu_request, sizeof(mtu_request));
  const uint8_t service_request[] =
    {ATT_OP_READ_BY_TYPE_REQUEST, 1, 0, 0x20, 0, 0, 0x28};
  check_att_write(1, service_request, sizeof(service_request));
  const uint8_t characteristic_request[] =
    {ATT_OP_READ_BY_TYPE_REQUEST, 1, 0, 0x20, 0, 3, 0x28};
  check_att_write(2, characteristic_request,
                  sizeof(characteristic_request));
  const uint8_t descriptor_request[] =
    {ATT_OP_FIND_INFORMATION_REQUEST, 11, 0, 15, 0};
  check_att_write(3, descriptor_request, sizeof(descriptor_request));
  const uint8_t read_request[] = {ATT_OP_READ_REQUEST, 0x12, 0};
  check_att_write(4, read_request, sizeof(read_request));
  const uint8_t blob_request[] =
    {ATT_OP_READ_BLOB_REQUEST, 0x21, 0, 2, 0};
  check_att_write(5, blob_request, sizeof(blob_request));
  const uint8_t write_request[] =
    {ATT_OP_WRITE_REQUEST, 0x13, 0, 1, 2, 3};
  check_att_write(6, write_request, sizeof(write_request));
  const uint8_t cccd_request[] =
    {ATT_OP_WRITE_REQUEST, 0x14, 0, 3, 0};
  check_att_write(7, cccd_request, sizeof(cccd_request));
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL,
                              record_completion, &log) == 0);
  assert(!hci_gatt_worker_uninitialize(&worker));
}

static void local_validation_and_error_response(void)
{
  uint8_t input[256];
  size_t input_length = 0;
  const uint8_t error[] =
    {ATT_OP_ERROR_RESPONSE, ATT_OP_EXCHANGE_MTU_REQUEST, 0, 0, 0x0c};
  input_length = append_att_response(input, input_length, error,
                                     sizeof(error));
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  struct hci_gatt_worker_s worker;
  setup(&transport, &tx, &client, &worker, 64, 2, 64, input, input_length,
        NULL, NULL);
  uint8_t too_large[HCI_GATT_MAX_VALUE];
  memset(too_large, 0x5a, sizeof(too_large));
  assert(!hci_gatt_worker_enqueue_write_attribute(
           &worker, 0x44, too_large, sizeof(too_large), NULL));
  assert(!hci_gatt_worker_enqueue_exchange_mtu(&worker, NULL));
  struct completion_log_s log;
  memset(&log, 0, sizeof(log));
  drive(&worker, &log, 2);
  assert(log.records[0].status == -ENOSPC &&
         log.records[0].result == HCI_GATT_CLIENT_NONE &&
         log.records[0].writes == 0);
  assert(log.records[1].status == 0 &&
         log.records[1].result == HCI_GATT_CLIENT_ERROR_RESPONSE &&
         log.records[1].error_code == 0x0c &&
         log.records[1].writes == 1);
  assert(model.write_count == 1 && client.state == HCI_GATT_CLIENT_IDLE);
  assert(!hci_gatt_worker_uninitialize(&worker));
}

static void long_read_and_write_are_sequenced(void)
{
  uint8_t value[25];
  for (unsigned int i = 0; i < sizeof(value); i++)
    {
      value[i] = (uint8_t)(i + 1);
    }
  uint8_t input[2048];
  size_t input_length = 0;
  uint8_t att[ATT_MAX_PDU];
  size_t att_length;
  const uint8_t read_values[22] =
    {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
     21, 22};
  assert(!att_encode_read_response(read_values, sizeof(read_values), att,
                                   sizeof(att), &att_length));
  input_length = append_att_response(input, input_length, att, att_length);
  const uint8_t tail[] =
    {ATT_OP_READ_BLOB_RESPONSE, 23, 24, 25};
  input_length = append_att_response(input, input_length, tail,
                                     sizeof(tail));
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x55, 0,
                                   value, 18, att, sizeof(att), &att_length));
  input_length = append_att_response(input, input_length, att, att_length);
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_RESPONSE, 0x55, 18,
                                   value + 18, 7, att, sizeof(att),
                                   &att_length));
  input_length = append_att_response(input, input_length, att, att_length);
  assert(!att_encode_execute_write_response(att, sizeof(att), &att_length));
  input_length = append_att_response(input, input_length, att, att_length);

  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  struct hci_gatt_worker_s worker;
  setup(&transport, &tx, &client, &worker, 128, 2, 64, input, input_length,
        NULL, NULL);
  assert(!hci_gatt_worker_enqueue_read_long(&worker, 0x44, NULL));
  assert(!hci_gatt_worker_enqueue_write_long(&worker, 0x55, value,
                                             sizeof(value), NULL));
  struct completion_log_s log;
  memset(&log, 0, sizeof(log));
  drive(&worker, &log, 2);
  assert(log.records[0].operation == HCI_GATT_WORKER_READ_LONG &&
         log.records[0].result == HCI_GATT_CLIENT_LONG_READ_COMPLETE &&
         log.records[0].value_length == 25 && log.records[0].writes == 2);
  assert(log.records[1].operation == HCI_GATT_WORKER_WRITE_LONG &&
         log.records[1].result == HCI_GATT_CLIENT_LONG_WRITE_COMPLETE &&
         log.records[1].writes == 5);
  assert(!client.long_read_active && !client.long_write_active &&
         !client.long_write_execute_pending);
  assert(model.write_count == 5);
  const uint8_t read_request[] = {ATT_OP_READ_REQUEST, 0x44, 0};
  check_att_write(0, read_request, sizeof(read_request));
  const uint8_t blob_request[] =
    {ATT_OP_READ_BLOB_REQUEST, 0x44, 0, 22, 0};
  check_att_write(1, blob_request, sizeof(blob_request));
  size_t request_length;
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, 0x55, 0,
                                   value, 18, att, sizeof(att),
                                   &request_length));
  check_att_write(2, att, request_length);
  assert(!att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, 0x55, 18,
                                   value + 18, 7, att, sizeof(att),
                                   &request_length));
  check_att_write(3, att, request_length);
  const uint8_t execute[] = {ATT_OP_EXECUTE_WRITE_REQUEST, 1};
  check_att_write(4, execute, sizeof(execute));
  assert(!hci_gatt_worker_uninitialize(&worker));
}

struct notification_log_s
{
  unsigned int calls;
  uint16_t handles[4];
  uint8_t indications[4];
  int result;
};

static int notification_callback(
  void *argument, const struct hci_gatt_notification_s *notification)
{
  struct notification_log_s *log = argument;
  assert(log->calls < 4);
  log->handles[log->calls] = notification->handle;
  log->indications[log->calls] = notification->indication;
  log->calls++;
  return log->result;
}

static void notifications_and_indication_confirmation(void)
{
  const uint8_t notification[] =
    {ATT_OP_NOTIFICATION, 0x44, 0, 0xaa, 0xbb};
  const uint8_t indication[] =
    {ATT_OP_INDICATION, 0x55, 0, 1, 2, 3};
  uint8_t input[256];
  size_t input_length = append_att_packet(input, 0, notification,
                                          sizeof(notification));
  input_length = append_att_packet(input, input_length, indication,
                                   sizeof(indication));
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  struct hci_gatt_worker_s worker;
  struct notification_log_s notifications;
  memset(&notifications, 0, sizeof(notifications));
  setup(&transport, &tx, &client, &worker, 128, 2, 64, input, input_length,
        notification_callback, &notifications);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 1);
  assert(notifications.calls == 1 && notifications.handles[0] == 0x44 &&
         !notifications.indications[0] && !client.notification_valid);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 1);
  assert(notifications.calls == 2 && notifications.handles[1] == 0x55 &&
         notifications.indications[1] && worker.confirmation_due &&
         client.notification_valid);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 1);
  assert(!worker.confirmation_due && !worker.confirmation_inflight &&
         !client.notification_valid && client.state == HCI_GATT_CLIENT_IDLE &&
         client.result == HCI_GATT_CLIENT_CONFIRMATION_SENT &&
         model.write_count == 1);
  const uint8_t confirmation[] = {1, 0, 4, 0, ATT_OP_CONFIRMATION};
  check_write(0, HCI_ACL_PB_COMPLETE, sizeof(confirmation), confirmation);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 0);
  assert(!hci_gatt_worker_uninitialize(&worker));

  input_length = append_att_packet(input, 0, indication, sizeof(indication));
  input_length = append_completion(input, input_length);
  input_length = append_completion(input, input_length);
  memset(&notifications, 0, sizeof(notifications));
  setup(&transport, &tx, &client, &worker, 3, 1, 64, input, input_length,
        notification_callback, &notifications);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 1);
  assert(notifications.calls == 1 && worker.confirmation_due);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 1);
  assert(worker.confirmation_inflight &&
         client.state == HCI_GATT_CLIENT_SENDING && model.write_count == 1);
  const uint8_t first[] = {1, 0, 4};
  check_write(0, HCI_ACL_PB_FIRST_FLUSHABLE, 3, first);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 1);
  assert(worker.confirmation_inflight &&
         client.state == HCI_GATT_CLIENT_SENDING && model.write_count == 1);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 1);
  assert(!worker.confirmation_inflight &&
         client.state == HCI_GATT_CLIENT_IDLE && client.result ==
           HCI_GATT_CLIENT_CONFIRMATION_SENT && model.write_count == 2);
  const uint8_t second[] = {0, ATT_OP_CONFIRMATION};
  check_write(1, HCI_ACL_PB_CONTINUATION, 2, second);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 1);
  assert(!tx.slots[0].active);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 0);
  assert(!hci_gatt_worker_uninitialize(&worker));
}

static void notification_backpressure_and_callback_failure(void)
{
  const uint8_t notification[] =
    {ATT_OP_NOTIFICATION, 0x44, 0, 0xcc};
  uint8_t input[128];
  size_t input_length = append_att_packet(input, 0, notification,
                                          sizeof(notification));
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  struct hci_gatt_worker_s worker;
  struct notification_log_s notifications;
  memset(&notifications, 0, sizeof(notifications));
  notifications.result = -EACCES;
  setup(&transport, &tx, &client, &worker, 128, 2, 64, input, input_length,
        notification_callback, &notifications);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == -EACCES);
  assert(notifications.calls == 1 && client.notification_valid && !tx.fault &&
         model.input_offset == input_length);
  notifications.result = 0;
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 1);
  assert(notifications.calls == 2 && !client.notification_valid &&
         model.input_offset == input_length);
  assert(!hci_gatt_worker_uninitialize(&worker));
}

struct completion_callbacks_s
{
  struct hci_gatt_worker_s *worker;
  unsigned int calls;
  bool enqueue;
  int result;
};

static int reentrant_completion(void *argument,
                               const struct hci_gatt_worker_completion_s *done)
{
  struct completion_callbacks_s *context = argument;
  assert(done->status == 0);
  context->calls++;
  if (context->enqueue)
    {
      assert(hci_gatt_worker_step(context->worker, 100, NULL, NULL, NULL,
                                  NULL) == -EBUSY);
      assert(!hci_gatt_worker_enqueue_read_attribute(context->worker, 0x44,
                                                     NULL));
      context->enqueue = false;
    }
  return context->result;
}

static void callback_reentry_enqueue_and_failure(void)
{
  uint8_t input[256];
  size_t input_length = 0;
  uint8_t att[ATT_MAX_PDU];
  size_t att_length;
  assert(!att_encode_exchange_mtu(ATT_OP_EXCHANGE_MTU_RESPONSE, 48, att,
                                  sizeof(att), &att_length));
  input_length = append_att_response(input, input_length, att, att_length);
  const uint8_t value[] = {7, 8};
  assert(!att_encode_read_response(value, sizeof(value), att, sizeof(att),
                                   &att_length));
  input_length = append_att_response(input, input_length, att, att_length);
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  struct hci_gatt_worker_s worker;
  setup(&transport, &tx, &client, &worker, 128, 2, 64, input, input_length,
        NULL, NULL);
  assert(!hci_gatt_worker_enqueue_exchange_mtu(&worker, NULL));
  struct completion_callbacks_s callbacks = {&worker, 0, true, 0};
  unsigned int calls = 0;
  while (callbacks.calls < 2)
    {
      assert(++calls < 32);
      int ret = hci_gatt_worker_step(&worker, 100, NULL, NULL,
                                     reentrant_completion, &callbacks);
      assert(ret >= 0);
    }
  assert(model.write_count == 2 && client.state == HCI_GATT_CLIENT_IDLE);
  assert(!hci_gatt_worker_uninitialize(&worker));

  uint8_t single[64];
  input_length = 0;
  assert(!att_encode_exchange_mtu(ATT_OP_EXCHANGE_MTU_RESPONSE, 48, att,
                                  sizeof(att), &att_length));
  input_length = append_att_response(single, input_length, att, att_length);
  setup(&transport, &tx, &client, &worker, 128, 2, 64, single, input_length,
        NULL, NULL);
  assert(!hci_gatt_worker_enqueue_exchange_mtu(&worker, NULL));
  callbacks.worker = &worker;
  callbacks.calls = 0;
  callbacks.enqueue = false;
  callbacks.result = 9;
  int final_ret = 0;
  while (callbacks.calls == 0)
    {
      final_ret = hci_gatt_worker_step(&worker, 100, NULL, NULL,
                                      reentrant_completion, &callbacks);
      assert(final_ret >= 0 || final_ret == -EIO);
    }
  assert(final_ret == -EIO);
  assert(worker.count == 0 && !worker.started && client.state ==
         HCI_GATT_CLIENT_IDLE && !tx.fault);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) == 0);
  assert(!hci_gatt_worker_uninitialize(&worker));
}

static void credit_starvation_and_fragmentation(void)
{
  uint8_t input[256];
  size_t input_length = append_completion(input, 0);
  input_length = append_completion(input, input_length);
  input_length = append_completion(input, input_length);
  uint8_t att[ATT_MAX_PDU];
  size_t att_length;
  assert(!att_encode_exchange_mtu(ATT_OP_EXCHANGE_MTU_RESPONSE, 48, att,
                                  sizeof(att), &att_length));
  input_length = append_att_packet(input, input_length, att, att_length);
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  struct hci_gatt_worker_s worker;
  setup(&transport, &tx, &client, &worker, 3, 1, 64, input, input_length,
        NULL, NULL);
  assert(!hci_gatt_worker_enqueue_exchange_mtu(&worker, NULL));
  struct completion_log_s log;
  memset(&log, 0, sizeof(log));
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL,
                              record_completion, &log) == 1);
  assert(client.state == HCI_GATT_CLIENT_SENDING && model.write_count == 1);
  const uint8_t first[] = {3, 0, 4};
  check_write(0, HCI_ACL_PB_FIRST_FLUSHABLE, 3, first);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL,
                              record_completion, &log) == 1);
  assert(client.state == HCI_GATT_CLIENT_SENDING && model.write_count == 1);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL,
                              record_completion, &log) == 1);
  assert(model.write_count == 2);
  const uint8_t second[] = {0, 2, 0x40};
  check_write(1, HCI_ACL_PB_CONTINUATION, 3, second);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL,
                              record_completion, &log) == 1);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL,
                              record_completion, &log) == 1);
  assert(model.write_count == 3 &&
         client.state == HCI_GATT_CLIENT_WAITING);
  const uint8_t third[] = {0};
  check_write(2, HCI_ACL_PB_CONTINUATION, 1, third);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL,
                              record_completion, &log) == 1);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL,
                              record_completion, &log) == 1);
  assert(log.count == 1 && log.records[0].result ==
         HCI_GATT_CLIENT_MTU_COMPLETE && log.records[0].mtu == 48);
  assert(!hci_gatt_worker_uninitialize(&worker));
}

static void protocol_fault_propagation(void)
{
  const uint8_t bad[] =
    {4, 0x13, 5, 1, 0x23, 1, 1, 0,
     2, 0x23, 0x31, 5, 0, 3, 0, 4, 0, ATT_OP_WRITE_RESPONSE};
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  struct hci_gatt_worker_s worker;
  setup(&transport, &tx, &client, &worker, 64, 2, 64, bad, sizeof(bad),
        NULL, NULL);
  assert(!hci_gatt_worker_enqueue_exchange_mtu(&worker, NULL));
  int ret;
  do
    {
      ret = hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL);
    }
  while (ret > 0 && client.state != HCI_GATT_CLIENT_FAULT);
  assert(ret == -EPROTO && client.state == HCI_GATT_CLIENT_FAULT &&
         tx.fault);
  assert(hci_gatt_worker_step(&worker, 100, NULL, NULL, NULL, NULL) ==
         -EUCLEAN);
  assert(hci_gatt_worker_enqueue_exchange_mtu(&worker, NULL) == -EUCLEAN);
  assert(hci_gatt_worker_uninitialize(&worker) == -EUCLEAN);
}

static unsigned int event_calls;

static int other_event(void *argument,
                       const struct hci_h4_event_packet_s *event)
{
  assert(argument == &model && event->event == 0x10 && event->length == 1 &&
         event->payload[0] == 0x42);
  event_calls++;
  return 0;
}

static void other_events_pass_through(void)
{
  const uint8_t event[] = {4, 0x10, 1, 0x42};
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_client_s client;
  struct hci_gatt_worker_s worker;
  event_calls = 0;
  setup(&transport, &tx, &client, &worker, 64, 2, 64, event,
        sizeof(event), NULL, NULL);
  assert(hci_gatt_worker_step(&worker, 100, other_event, &model, NULL,
                              NULL) == 1);
  assert(event_calls == 1 && client.state == HCI_GATT_CLIENT_IDLE &&
         !tx.fault && !transport.fault);
  assert(hci_gatt_worker_step(&worker, 100, other_event, &model, NULL,
                              NULL) == 0);
  assert(!hci_gatt_worker_uninitialize(&worker));
}

int main(void)
{
  initialization_and_queue_limits();
  queued_transactions_in_order();
  local_validation_and_error_response();
  long_read_and_write_are_sequenced();
  notifications_and_indication_confirmation();
  notification_backpressure_and_callback_failure();
  callback_reentry_enqueue_and_failure();
  credit_starvation_and_fragmentation();
  protocol_fault_propagation();
  other_events_pass_through();
  puts("GATT worker tests passed.");
  return 0;
}
