/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/gatt_server.h"

struct write_s
{
  uint8_t bytes[300];
  size_t length;
};

struct model_s
{
  uint8_t input[4096];
  size_t input_length, input_offset;
  struct write_s writes[32];
  unsigned int write_count;
  uint64_t now;
  bool transport_read_active;
};

static struct model_s model;

struct authorization_model_s
{
  unsigned int calls;
  uint8_t opcode;
  uint16_t handle;
  uint8_t security_level;
  uint8_t encryption_key_size;
  int result;
  bool reenter;
  struct hci_gatt_server_s *server;
  int reentrant_result;
};

static struct authorization_model_s authorization;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && timeout_us >= 1 && timeout_us <= 1000000 &&
         model.write_count < sizeof(model.writes) / sizeof(model.writes[0]));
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
  model.transport_read_active = true;
  int result = 0;
  if (model.input_offset == model.input_length)
    {
      result = -ETIMEDOUT;
    }
  else
    {
      *bytes = model.input[model.input_offset++];
      model.now++;
    }
  model.transport_read_active = false;
  return result;
}

static uint64_t mnow(void *context)
{
  assert(context == &model);
  return model.now;
}

static const struct hci_transport_ops_s ops = {mwrite, mread, mnow, &model};

static void append_bytes(const uint8_t *bytes, size_t length)
{
  assert(model.input_length + length <= sizeof(model.input));
  memcpy(model.input + model.input_length, bytes, length);
  model.input_length += length;
}

static void append_att(const uint8_t *pdu, size_t length)
{
  uint8_t packet[9 + ATT_MAX_PDU];
  size_t l2cap = 4u + length;
  assert(length <= ATT_MAX_PDU);
  packet[0] = 0x02; packet[1] = 0x45; packet[2] = 0x33;
  packet[3] = (uint8_t)l2cap; packet[4] = (uint8_t)(l2cap >> 8);
  packet[5] = (uint8_t)length; packet[6] = (uint8_t)(length >> 8);
  packet[7] = 4; packet[8] = 0;
  memcpy(packet + 9, pdu, length);
  append_bytes(packet, 9u + length);
}

static void append_completion(void)
{
  const uint8_t event[] = {4, 0x13, 5, 1, 0x45, 0x03, 1, 0};
  append_bytes(event, sizeof(event));
}

static void sent_att(unsigned int index, uint8_t *pdu, size_t *length)
{
  assert(index < model.write_count);
  const struct write_s *write = &model.writes[index];
  assert(write->length > 9 && write->length <= 9 + ATT_MAX_PDU &&
         write->bytes[0] == 0x02 && write->bytes[1] == 0x45 &&
         write->bytes[2] == 0x33 && write->bytes[7] == 4 &&
         write->bytes[8] == 0);
  *length = write->length - 9u;
  memcpy(pdu, write->bytes + 9, *length);
}

static uint8_t device_name[16] = "node";
static uint8_t characteristic_value[64] =
  "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ12";
static uint8_t cccd_device[2];
static uint8_t cccd_custom[2];

static void attributes(struct hci_gatt_server_attribute_s out[9])
{
  static const uint8_t service16[2] = {0x00, 0x18};
  static const uint8_t declaration16[] = {0x02, 0x03, 0, 0x00, 0x2a};
  static const uint8_t servicecustom[2] = {0xf0, 0xff};
  static const uint8_t declarationcustom[] = {0x16, 0x07, 0, 0x01, 0xff};
  static const uint8_t descriptor_type[16] =
    {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  memset(out, 0, 9 * sizeof(*out));
  out[0] = (struct hci_gatt_server_attribute_s)
    {1, 2, {0x00, 0x28}, HCI_GATT_SERVER_PERMISSION_READ,
     (uint8_t *)service16, 2, 2, 0, 0};
  out[1] = (struct hci_gatt_server_attribute_s)
    {2, 2, {0x03, 0x28}, HCI_GATT_SERVER_PERMISSION_READ,
     (uint8_t *)declaration16, sizeof(declaration16),
     sizeof(declaration16), 0, 0};
  out[2] = (struct hci_gatt_server_attribute_s)
    {3, 2, {0x00, 0x2a},
     HCI_GATT_SERVER_PERMISSION_READ | HCI_GATT_SERVER_PERMISSION_WRITE,
     device_name, (uint16_t)strlen((char *)device_name), sizeof(device_name),
     0, 0};
  out[3] = (struct hci_gatt_server_attribute_s)
    {4, 2, {0x02, 0x29},
     HCI_GATT_SERVER_PERMISSION_READ | HCI_GATT_SERVER_PERMISSION_WRITE,
     cccd_device, 2, 2, 0, 0};
  out[4] = (struct hci_gatt_server_attribute_s)
    {5, 2, {0x00, 0x28}, HCI_GATT_SERVER_PERMISSION_READ,
     (uint8_t *)servicecustom, 2, 2, 0, 0};
  out[5] = (struct hci_gatt_server_attribute_s)
    {6, 2, {0x03, 0x28}, HCI_GATT_SERVER_PERMISSION_READ,
     (uint8_t *)declarationcustom, sizeof(declarationcustom),
     sizeof(declarationcustom), 0, 0};
  out[6] = (struct hci_gatt_server_attribute_s)
    {7, 2, {0x01, 0xff},
     HCI_GATT_SERVER_PERMISSION_READ | HCI_GATT_SERVER_PERMISSION_WRITE,
     characteristic_value, sizeof(characteristic_value),
     sizeof(characteristic_value), 0, 0};
  out[7] = (struct hci_gatt_server_attribute_s)
    {8, 2, {0x02, 0x29},
     HCI_GATT_SERVER_PERMISSION_READ | HCI_GATT_SERVER_PERMISSION_WRITE,
     cccd_custom, 2, 2, 0, 0};
  out[8] = (struct hci_gatt_server_attribute_s)
    {9, 16, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16},
     HCI_GATT_SERVER_PERMISSION_READ, (uint8_t *)descriptor_type,
     sizeof(descriptor_type), sizeof(descriptor_type), 0, 0};
}

static void setup(struct hci_transport_s *transport, struct hci_acl_tx_s *tx,
                  struct hci_gatt_server_s *server)
{
  memset(&model, 0, sizeof(model));
  memset(transport, 0, sizeof(*transport));
  memset(tx, 0, sizeof(*tx));
  memset(server, 0, sizeof(*server));
  memset(device_name, 0, sizeof(device_name));
  memcpy(device_name, "node", 4);
  memcpy(characteristic_value,
         "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ12",
         64);
  cccd_device[0] = cccd_device[1] = 0;
  cccd_custom[0] = cccd_custom[1] = 0;
  struct hci_gatt_server_attribute_s attrs[9];
  attributes(attrs);
  assert(!hci_transport_initialize(transport, &ops));
  assert(!hci_acl_tx_initialize(tx, transport, 128, 4));
  assert(!hci_gatt_server_initialize(server, tx, 0x345, 64, attrs, 9));
}

static void request(struct hci_gatt_server_s *server, const uint8_t *pdu,
                    size_t length, uint8_t result)
{
  append_att(pdu, length);
  bool received = false;
  assert(!hci_gatt_server_receive(server, 1000, NULL, NULL, &received) &&
         received && server->result == result &&
         server->state == HCI_GATT_SERVER_SENDING);
}

static void complete_previous(struct hci_gatt_server_s *server)
{
  append_completion();
  bool received = false;
  assert(!hci_gatt_server_receive(server, 1000, NULL, NULL, &received) &&
         received && server->state == HCI_GATT_SERVER_WAITING);
}

static void request_error(struct hci_gatt_server_s *server,
                          const uint8_t *pdu, size_t length,
                          uint8_t opcode, uint16_t handle, uint8_t error)
{
  request(server, pdu, length, HCI_GATT_SERVER_ERROR_QUEUED);
  assert(hci_gatt_server_pump(server, 1000) == 1 &&
         server->state == HCI_GATT_SERVER_WAITING);
  uint8_t response[ATT_MAX_PDU];
  size_t response_length;
  sent_att(model.write_count - 1u, response, &response_length);
  assert(response_length == 5 && response[0] == ATT_OP_ERROR_RESPONSE &&
         response[1] == opcode && response[2] == (uint8_t)handle &&
         response[3] == (uint8_t)(handle >> 8) && response[4] == error);
  complete_previous(server);
}

static void initial_reads_blob_and_mtu(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_server_s server;
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  setup(&transport, &tx, &server);

  const uint8_t read[] = {ATT_OP_READ_REQUEST, 7, 0};
  request(&server, read, sizeof(read), HCI_GATT_SERVER_READ_COMPLETE);
  assert(hci_gatt_server_pump(&server, 1000) == 1 &&
         server.state == HCI_GATT_SERVER_WAITING);
  sent_att(0, pdu, &length);
  assert(length == 23 && pdu[0] == ATT_OP_READ_RESPONSE &&
         !memcmp(pdu + 1, characteristic_value, 22));
  complete_previous(&server);

  const uint8_t blob22[] = {ATT_OP_READ_BLOB_REQUEST, 7, 0, 22, 0};
  request(&server, blob22, sizeof(blob22),
          HCI_GATT_SERVER_READ_BLOB_COMPLETE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(1, pdu, &length);
  assert(length == 23 && pdu[0] == ATT_OP_READ_BLOB_RESPONSE &&
         !memcmp(pdu + 1, characteristic_value + 22, 22));
  complete_previous(&server);

  const uint8_t blob44[] = {ATT_OP_READ_BLOB_REQUEST, 7, 0, 44, 0};
  request(&server, blob44, sizeof(blob44),
          HCI_GATT_SERVER_READ_BLOB_COMPLETE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(2, pdu, &length);
  assert(length == 21 && !memcmp(pdu + 1, characteristic_value + 44, 20));
  complete_previous(&server);

  const uint8_t blob_end[] = {ATT_OP_READ_BLOB_REQUEST, 7, 0, 64, 0};
  request(&server, blob_end, sizeof(blob_end), HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_INVALID_OFFSET);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  const uint8_t exchange[] = {ATT_OP_EXCHANGE_MTU_REQUEST, 128, 0};
  request(&server, exchange, sizeof(exchange),
          HCI_GATT_SERVER_MTU_EXCHANGED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(4, pdu, &length);
  assert(length == 3 && pdu[0] == ATT_OP_EXCHANGE_MTU_RESPONSE &&
         pdu[1] == 64 && server.mtu == 64 && server.peer_mtu == 128);
  complete_previous(&server);

  server.attributes[0].permissions = HCI_GATT_SERVER_PERMISSION_WRITE;
  const uint8_t no_read[] = {ATT_OP_READ_REQUEST, 1, 0};
  request(&server, no_read, sizeof(no_read), HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_READ_NOT_PERMITTED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  const uint8_t short_read[] = {ATT_OP_READ_REQUEST, 3, 0};
  request(&server, short_read, sizeof(short_read),
          HCI_GATT_SERVER_READ_COMPLETE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(6, pdu, &length);
  assert(length == 5 && pdu[0] == ATT_OP_READ_RESPONSE &&
         !memcmp(pdu + 1, "node", 4));
  complete_previous(&server);

  const uint8_t short_blob[] = {ATT_OP_READ_BLOB_REQUEST, 3, 0, 0, 0};
  request(&server, short_blob, sizeof(short_blob),
          HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_ATTRIBUTE_NOT_LONG);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  const uint8_t unsupported[] = {0x1f};
  request(&server, unsupported, sizeof(unsupported),
          HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_REQUEST_NOT_SUPPORTED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  const uint8_t confirmation[] = {ATT_OP_CONFIRMATION};
  append_att(confirmation, sizeof(confirmation));
  bool received = false;
  assert(hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) ==
         -EPROTO && server.state == HCI_GATT_SERVER_FAULT);
  assert(hci_gatt_server_uninitialize(&server) == -EUCLEAN);
}

static void discovery_and_writes(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_server_s server;
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  setup(&transport, &tx, &server);
  const uint8_t setup_mtu[] = {ATT_OP_EXCHANGE_MTU_REQUEST, 64, 0};
  request(&server, setup_mtu, sizeof(setup_mtu),
          HCI_GATT_SERVER_MTU_EXCHANGED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  const uint8_t groups[] =
    {ATT_OP_READ_BY_GROUP_TYPE_REQUEST, 1, 0, 9, 0, 0, 0x28};
  request(&server, groups, sizeof(groups),
          HCI_GATT_SERVER_RESPONSE_QUEUED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(1, pdu, &length);
  assert(length == 14 && pdu[0] == ATT_OP_READ_BY_GROUP_TYPE_RESPONSE &&
         pdu[1] == 6 && pdu[2] == 1 && pdu[4] == 4 &&
         pdu[8] == 5 && pdu[10] == 9 && pdu[12] == 0xf0 &&
         pdu[13] == 0xff);
  complete_previous(&server);

  const uint8_t find_service[] =
    {ATT_OP_FIND_BY_TYPE_VALUE_REQUEST, 1, 0, 9, 0, 0, 0x28, 0, 0x18};
  request(&server, find_service, sizeof(find_service),
          HCI_GATT_SERVER_RESPONSE_QUEUED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(2, pdu, &length);
  assert(length == 5 && pdu[0] == ATT_OP_FIND_BY_TYPE_VALUE_RESPONSE &&
         pdu[1] == 1 && pdu[3] == 4);
  complete_previous(&server);

  const uint8_t read_chars[] =
    {ATT_OP_READ_BY_TYPE_REQUEST, 1, 0, 9, 0, 3, 0x28};
  request(&server, read_chars, sizeof(read_chars),
          HCI_GATT_SERVER_RESPONSE_QUEUED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(3, pdu, &length);
  assert(length == 16 && pdu[1] == 7 && pdu[2] == 2 &&
         pdu[9] == 6 && pdu[11] == 0x16);
  complete_previous(&server);

  const uint8_t info[] =
    {ATT_OP_FIND_INFORMATION_REQUEST, 3, 0, 4, 0};
  request(&server, info, sizeof(info), HCI_GATT_SERVER_RESPONSE_QUEUED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(4, pdu, &length);
  assert(length == 10 && pdu[0] == ATT_OP_FIND_INFORMATION_RESPONSE &&
         pdu[1] == 1 && pdu[2] == 3 && pdu[6] == 4 && pdu[9] == 0x29);
  complete_previous(&server);

  const uint8_t info128[] =
    {ATT_OP_FIND_INFORMATION_REQUEST, 9, 0, 9, 0};
  request(&server, info128, sizeof(info128),
          HCI_GATT_SERVER_RESPONSE_QUEUED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(5, pdu, &length);
  assert(length == 20 && pdu[1] == 2 && pdu[2] == 9 && pdu[4] == 1);
  complete_previous(&server);

  const uint8_t write_name[] =
    {ATT_OP_WRITE_REQUEST, 3, 0, 'x', 'y'};
  request(&server, write_name, sizeof(write_name),
          HCI_GATT_SERVER_WRITE_COMPLETE);
  assert(device_name[0] == 'x' && device_name[1] == 'y' &&
         server.attributes[2].value_length == 2);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(6, pdu, &length);
  assert(length == 1 && pdu[0] == ATT_OP_WRITE_RESPONSE);
  complete_previous(&server);

  const uint8_t cccd[] = {ATT_OP_WRITE_REQUEST, 8, 0, 1, 0};
  request(&server, cccd, sizeof(cccd), HCI_GATT_SERVER_WRITE_COMPLETE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  uint16_t mask = 0;
  assert(!hci_gatt_server_subscription(&server, 8, &mask) && mask == 1);
  assert(hci_gatt_server_subscription(&server, 1, &mask) == -ENOENT);

  const uint8_t command[] = {ATT_OP_WRITE_COMMAND, 7, 0, 'A', 'B'};
  append_att(command, sizeof(command));
  bool received = false;
  assert(!hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) &&
         received && server.result == HCI_GATT_SERVER_WRITE_COMMAND_COMPLETE &&
         characteristic_value[0] == 'A' && characteristic_value[1] == 'B');

  const uint8_t denied[] = {ATT_OP_WRITE_REQUEST, 1, 0, 1};
  request(&server, denied, sizeof(denied), HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_WRITE_NOT_PERMITTED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  uint8_t prepare[] =
    {ATT_OP_PREPARE_WRITE_REQUEST, 7, 0, 0, 0,
     '0', '1', '2', '3', '4', '5', '6', '7', '8', '9'};
  request(&server, prepare, sizeof(prepare),
          HCI_GATT_SERVER_PREPARE_WRITE_RESPONSE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(model.write_count - 1u, pdu, &length);
  assert(length == sizeof(prepare) &&
         pdu[0] == ATT_OP_PREPARE_WRITE_RESPONSE &&
         !memcmp(pdu + 1, prepare + 1, sizeof(prepare) - 1));
  complete_previous(&server);
  prepare[3] = 10;
  const uint8_t second[] =
    {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j'};
  memcpy(prepare + 5, second, sizeof(second));
  request(&server, prepare, sizeof(prepare),
          HCI_GATT_SERVER_PREPARE_WRITE_RESPONSE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(model.write_count - 1u, pdu, &length);
  assert(length == sizeof(prepare) && pdu[0] ==
         ATT_OP_PREPARE_WRITE_RESPONSE && pdu[1] == 7 &&
         pdu[3] == 10 && pdu[4] == 0 && pdu[5] == 'a');
  complete_previous(&server);
  const uint8_t execute[] = {ATT_OP_EXECUTE_WRITE_REQUEST, 1};
  request(&server, execute, sizeof(execute),
          HCI_GATT_SERVER_EXECUTE_WRITE_COMPLETE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  assert(server.attributes[6].value_length == 20 &&
         !memcmp(characteristic_value, "0123456789abcdefghij", 20) &&
         !server.prepare_active && server.prepare_chunks == 0);

  const uint8_t cancel_prepare[] =
    {ATT_OP_PREPARE_WRITE_REQUEST, 7, 0, 0, 0, 'z'};
  request(&server, cancel_prepare, sizeof(cancel_prepare),
          HCI_GATT_SERVER_PREPARE_WRITE_RESPONSE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  const uint8_t cancel[] = {ATT_OP_EXECUTE_WRITE_REQUEST, 0};
  request(&server, cancel, sizeof(cancel),
          HCI_GATT_SERVER_EXECUTE_WRITE_CANCELLED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  assert(characteristic_value[0] == '0' &&
         server.attributes[6].value_length == 20);

  const uint8_t gap_first[] =
    {ATT_OP_PREPARE_WRITE_REQUEST, 7, 0, 0, 0, 'q'};
  request(&server, gap_first, sizeof(gap_first),
          HCI_GATT_SERVER_PREPARE_WRITE_RESPONSE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  const uint8_t gap[] =
    {ATT_OP_PREPARE_WRITE_REQUEST, 7, 0, 2, 0, 'r'};
  request(&server, gap, sizeof(gap), HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_INVALID_OFFSET);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  request(&server, cancel, sizeof(cancel),
          HCI_GATT_SERVER_EXECUTE_WRITE_CANCELLED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  request(&server, execute, sizeof(execute), HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_INVALID_PDU);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  const uint8_t empty_prepare[] =
    {ATT_OP_PREPARE_WRITE_REQUEST, 7, 0, 0, 0};
  request(&server, empty_prepare, sizeof(empty_prepare),
          HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_INVALID_PDU);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  request(&server, gap_first, sizeof(gap_first),
          HCI_GATT_SERVER_PREPARE_WRITE_RESPONSE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  const uint8_t second_handle[] =
    {ATT_OP_PREPARE_WRITE_REQUEST, 3, 0, 0, 0, 's'};
  request(&server, second_handle, sizeof(second_handle),
          HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_PREPARE_QUEUE_FULL);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  request(&server, cancel, sizeof(cancel),
          HCI_GATT_SERVER_EXECUTE_WRITE_CANCELLED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  uint8_t uuid128[16] = {0};
  size_t request_length;
  assert(!att_encode_read_by_group_type_request(
           1, 9, uuid128, sizeof(uuid128), pdu, sizeof(pdu),
           &request_length));
  request(&server, pdu, request_length, HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_UNSUPPORTED_GROUP_TYPE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  const uint8_t info_mixed[] =
    {ATT_OP_FIND_INFORMATION_REQUEST, 3, 0, 9, 0};
  request(&server, info_mixed, sizeof(info_mixed),
          HCI_GATT_SERVER_RESPONSE_QUEUED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(model.write_count - 1u, pdu, &length);
  assert(length == 26 && pdu[0] == ATT_OP_FIND_INFORMATION_RESPONSE &&
         pdu[1] == 1 && pdu[2] == 3 && pdu[6] == 4 &&
         pdu[22] == 8 && pdu[23] == 0);
  complete_previous(&server);

  const uint8_t bad_cccd[] = {ATT_OP_WRITE_REQUEST, 8, 0, 1};
  request(&server, bad_cccd, sizeof(bad_cccd), HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH &&
         cccd_custom[0] == 1 && cccd_custom[1] == 0);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  uint8_t long_write[20] = {ATT_OP_WRITE_REQUEST, 3, 0};
  request(&server, long_write, sizeof(long_write),
          HCI_GATT_SERVER_ERROR_QUEUED);
  assert(server.error_code == ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  uint8_t too_large[17] = {0};
  assert(hci_gatt_server_notify(&server, 4, too_large, sizeof(too_large),
                                false) == -EINVAL);
  assert(!hci_gatt_server_uninitialize(&server));
}

static void notifications_indications_and_backpressure(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_server_s server;
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  setup(&transport, &tx, &server);
  const uint8_t value[] = {9, 8, 7};
  assert(!hci_gatt_server_notify(&server, 7, value, sizeof(value), false) &&
         server.result == HCI_GATT_SERVER_NOTIFICATION_QUEUED &&
         hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(0, pdu, &length);
  assert(length == 6 && pdu[0] == ATT_OP_NOTIFICATION && pdu[1] == 7 &&
         pdu[3] == 9);
  assert(hci_gatt_server_notify(&server, 7, value, 1, false) == -EBUSY);
  complete_previous(&server);

  assert(!hci_gatt_server_notify(&server, 7, value, 1, true) &&
         server.indication_pending);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(1, pdu, &length);
  assert(length == 4 && pdu[0] == ATT_OP_INDICATION);
  complete_previous(&server);
  assert(hci_gatt_server_notify(&server, 7, value, 1, true) == -EBUSY);
  const uint8_t confirmation[] = {ATT_OP_CONFIRMATION};
  append_att(confirmation, sizeof(confirmation));
  bool received = false;
  assert(!hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) &&
         received && server.result == HCI_GATT_SERVER_CONFIRMATION_RECEIVED &&
         server.confirmation_received && !server.indication_pending);

  const uint8_t value2 = 0x5a;
  assert(!hci_gatt_server_notify(&server, 7, &value2, 1, false) &&
         hci_gatt_server_pump(&server, 1000) == 1);
  const uint8_t read[] = {ATT_OP_READ_REQUEST, 7, 0};
  append_att(read, sizeof(read));
  append_completion();
  assert(!hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) &&
         received && server.pending_input && server.result ==
           HCI_GATT_SERVER_NOTIFICATION_QUEUED &&
         server.state == HCI_GATT_SERVER_WAITING);
  assert(!hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) &&
         received && !server.pending_input &&
         server.result == HCI_GATT_SERVER_READ_COMPLETE &&
         server.state == HCI_GATT_SERVER_SENDING);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(3, pdu, &length);
  assert(pdu[0] == ATT_OP_READ_RESPONSE);
  complete_previous(&server);
  assert(!hci_gatt_server_notify(&server, 7, value, 1, true) &&
         hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  assert(hci_gatt_server_uninitialize(&server) == -EBUSY);
  assert(!hci_gatt_server_clear_indication(&server) &&
         !server.indication_pending);
  assert(!hci_gatt_server_uninitialize(&server));
}

static int accept_event(void *argument,
                        const struct hci_h4_event_packet_s *event)
{
  (void)argument;
  assert(event->event == 0x10);
  return 0;
}

static void find_information_mtu_bound(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_server_s server;
  struct hci_gatt_server_attribute_s attrs[9];
  uint8_t dummy = 0;
  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  memset(&tx, 0, sizeof(tx));
  memset(&server, 0, sizeof(server));
  for (unsigned int i = 0; i < 9; i++)
    {
      attrs[i] = (struct hci_gatt_server_attribute_s)
        {(uint16_t)(i + 1), 2, {1, 0x2a}, HCI_GATT_SERVER_PERMISSION_READ,
         &dummy, 0, 0, 0, 0};
    }
  assert(!hci_transport_initialize(&transport, &ops));
  assert(!hci_acl_tx_initialize(&tx, &transport, 128, 4));
  assert(!hci_gatt_server_initialize(&server, &tx, 0x345, 23, attrs, 9));
  const uint8_t request_pdu[] =
    {ATT_OP_FIND_INFORMATION_REQUEST, 1, 0, 9, 0};
  request(&server, request_pdu, sizeof(request_pdu),
          HCI_GATT_SERVER_RESPONSE_QUEUED);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  sent_att(0, pdu, &length);
  assert(length == 22 && pdu[0] == ATT_OP_FIND_INFORMATION_RESPONSE &&
         pdu[1] == 1 && pdu[2] == 1 && pdu[18] == 5 && pdu[19] == 0);
  complete_previous(&server);
  assert(!hci_gatt_server_uninitialize(&server));
}

static void security_requirements_and_state(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_server_s server;
  struct hci_gatt_server_attribute_s attrs[9];
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  uint8_t security;
  uint8_t key_size;
  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  memset(&tx, 0, sizeof(tx));
  memset(&server, 0, sizeof(server));
  memset(device_name, 0, sizeof(device_name));
  memcpy(device_name, "node", 4);
  attributes(attrs);
  attrs[2].security = HCI_GATT_SERVER_SECURITY_ENCRYPTED;
  attrs[2].minimum_key_size = 16;
  attrs[6].security = HCI_GATT_SERVER_SECURITY_AUTHENTICATED;
  attrs[6].minimum_key_size = 15;
  assert(!hci_transport_initialize(&transport, &ops));
  assert(!hci_acl_tx_initialize(&tx, &transport, 128, 4));
  assert(!hci_gatt_server_initialize(&server, &tx, 0x345, 64, attrs, 9));
  assert(!hci_gatt_server_get_security(&server, &security, &key_size) &&
         security == HCI_GATT_SERVER_SECURITY_NONE && key_size == 0);
  assert(hci_gatt_server_get_security(NULL, &security, &key_size) == -EINVAL);
  assert(hci_gatt_server_get_security(&server, NULL, &key_size) == -EINVAL);
  assert(hci_gatt_server_get_security(&server, &security, NULL) == -EINVAL);
  struct hci_gatt_server_s invalid;
  memset(&invalid, 0, sizeof(invalid));
  assert(hci_gatt_server_get_security(&invalid, &security, &key_size) ==
         -ENODEV);

  const uint8_t read3[] = {ATT_OP_READ_REQUEST, 3, 0};
  const uint8_t read_blob7[] = {ATT_OP_READ_BLOB_REQUEST, 7, 0, 0, 0};
  const uint8_t write3[] = {ATT_OP_WRITE_REQUEST, 3, 0, 'X'};
  const uint8_t command3[] = {ATT_OP_WRITE_COMMAND, 3, 0, 'Y'};
  const uint8_t prepare3[] = {ATT_OP_PREPARE_WRITE_REQUEST, 3, 0, 0, 0, 'Z'};
  request_error(&server, read3, sizeof(read3), ATT_OP_READ_REQUEST, 3,
                ATT_ERROR_INSUFFICIENT_ENCRYPTION);
  request_error(&server, read_blob7, sizeof(read_blob7),
                ATT_OP_READ_BLOB_REQUEST, 7,
                ATT_ERROR_INSUFFICIENT_ENCRYPTION);
  request_error(&server, write3, sizeof(write3), ATT_OP_WRITE_REQUEST, 3,
                ATT_ERROR_INSUFFICIENT_ENCRYPTION);
  append_att(command3, sizeof(command3));
  bool received = false;
  assert(!hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) &&
         received && server.result == HCI_GATT_SERVER_COMMAND_REJECTED &&
         server.error_code == ATT_ERROR_INSUFFICIENT_ENCRYPTION &&
         server.state == HCI_GATT_SERVER_WAITING && !memcmp(device_name, "node", 4));
  request_error(&server, prepare3, sizeof(prepare3),
                ATT_OP_PREPARE_WRITE_REQUEST, 3,
                ATT_ERROR_INSUFFICIENT_ENCRYPTION);
  assert(!server.prepare_active);

  assert(hci_gatt_server_set_security(NULL, HCI_GATT_SERVER_SECURITY_NONE, 0) ==
         -ENODEV);
  assert(hci_gatt_server_set_security(&server, 3, 16) == -EINVAL);
  assert(hci_gatt_server_set_security(&server, HCI_GATT_SERVER_SECURITY_NONE,
                                      7) == -EINVAL);
  assert(hci_gatt_server_set_security(&server,
                                      HCI_GATT_SERVER_SECURITY_ENCRYPTED, 6) ==
         -EINVAL);
  assert(hci_gatt_server_set_security(&server,
                                      HCI_GATT_SERVER_SECURITY_ENCRYPTED, 17) ==
         -EINVAL);
  assert(hci_gatt_server_set_security(&server,
                                      HCI_GATT_SERVER_SECURITY_AUTHENTICATED,
                                      0) == -EINVAL);
  assert(!hci_gatt_server_set_security(&server,
                                       HCI_GATT_SERVER_SECURITY_ENCRYPTED, 15));
  assert(!hci_gatt_server_get_security(&server, &security, &key_size) &&
         security == HCI_GATT_SERVER_SECURITY_ENCRYPTED && key_size == 15);
  request_error(&server, read3, sizeof(read3), ATT_OP_READ_REQUEST, 3,
                ATT_ERROR_INSUFFICIENT_ENCRYPTION_KEY_SIZE);
  request_error(&server, read_blob7, sizeof(read_blob7),
                ATT_OP_READ_BLOB_REQUEST, 7,
                ATT_ERROR_INSUFFICIENT_AUTHENTICATION);
  request_error(&server, write3, sizeof(write3), ATT_OP_WRITE_REQUEST, 3,
                ATT_ERROR_INSUFFICIENT_ENCRYPTION_KEY_SIZE);
  assert(!memcmp(device_name, "node", 4));

  assert(!hci_gatt_server_set_security(&server,
                                       HCI_GATT_SERVER_SECURITY_ENCRYPTED, 16));
  request(&server, read3, sizeof(read3), HCI_GATT_SERVER_READ_COMPLETE);
  assert(hci_gatt_server_set_security(&server,
                                      HCI_GATT_SERVER_SECURITY_AUTHENTICATED,
                                      16) == -EBUSY);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  request_error(&server, read_blob7, sizeof(read_blob7),
                ATT_OP_READ_BLOB_REQUEST, 7,
                ATT_ERROR_INSUFFICIENT_AUTHENTICATION);
  assert(!hci_gatt_server_set_security(&server,
                                       HCI_GATT_SERVER_SECURITY_AUTHENTICATED,
                                       16));

  const uint8_t read7[] = {ATT_OP_READ_REQUEST, 7, 0};
  request(&server, read7, sizeof(read7), HCI_GATT_SERVER_READ_COMPLETE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  sent_att(model.write_count - 1u, pdu, &length);
  assert(length == 23 && pdu[0] == ATT_OP_READ_RESPONSE &&
         !memcmp(pdu + 1, characteristic_value, 22));
  complete_previous(&server);
  const uint8_t write7[] = {ATT_OP_WRITE_REQUEST, 7, 0, 'q'};
  request(&server, write7, sizeof(write7), HCI_GATT_SERVER_WRITE_COMPLETE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  assert(characteristic_value[0] == 'q');

  request(&server, prepare3, sizeof(prepare3),
          HCI_GATT_SERVER_PREPARE_WRITE_RESPONSE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  assert(server.prepare_active &&
         hci_gatt_server_set_security(&server,
                                      HCI_GATT_SERVER_SECURITY_ENCRYPTED, 16) ==
           -EBUSY);
  server.security_level = HCI_GATT_SERVER_SECURITY_NONE;
  server.encryption_key_size = 0;
  const uint8_t execute[] = {ATT_OP_EXECUTE_WRITE_REQUEST, 1};
  request_error(&server, execute, sizeof(execute),
                ATT_OP_EXECUTE_WRITE_REQUEST, 3,
                ATT_ERROR_INSUFFICIENT_ENCRYPTION);
  assert(!server.prepare_active &&
         !memcmp(device_name, "node", 4) &&
         !hci_gatt_server_set_security(&server,
                                       HCI_GATT_SERVER_SECURITY_AUTHENTICATED,
                                       16));
  assert(!hci_gatt_server_uninitialize(&server));
}

static int authorize_callback(void *argument, uint8_t opcode,
                              uint16_t handle, uint8_t security_level,
                              uint8_t encryption_key_size)
{
  assert(argument == &authorization);
  assert(!model.transport_read_active);
  authorization.calls++;
  authorization.opcode = opcode;
  authorization.handle = handle;
  authorization.security_level = security_level;
  authorization.encryption_key_size = encryption_key_size;
  if (authorization.reenter)
    {
      uint8_t value = 1;
      authorization.reentrant_result = hci_gatt_server_notify(
        authorization.server, 3, &value, 1, false);
    }
  return authorization.result;
}

static void authorization_callback(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_server_s server;
  struct hci_gatt_server_s invalid;
  memset(&invalid, 0, sizeof(invalid));
  setup(&transport, &tx, &server);
  memset(&authorization, 0, sizeof(authorization));
  assert(hci_gatt_server_set_authorize(NULL, authorize_callback,
                                       &authorization) == -ENODEV);
  assert(hci_gatt_server_set_authorize(&invalid, authorize_callback,
                                       &authorization) == -ENODEV);
  assert(!hci_gatt_server_set_authorize(&server, authorize_callback,
                                        &authorization));

  const uint8_t read3[] = {ATT_OP_READ_REQUEST, 3, 0};
  request(&server, read3, sizeof(read3), HCI_GATT_SERVER_READ_COMPLETE);
  assert(hci_gatt_server_set_authorize(&server, NULL, NULL) == -EBUSY &&
         authorization.calls == 1 &&
         authorization.opcode == ATT_OP_READ_REQUEST &&
         authorization.handle == 3 && authorization.security_level ==
           HCI_GATT_SERVER_SECURITY_NONE &&
         authorization.encryption_key_size == 0);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);

  assert(!hci_gatt_server_set_security(&server,
                                       HCI_GATT_SERVER_SECURITY_AUTHENTICATED,
                                       16));
  authorization.result = -EACCES;
  request_error(&server, read3, sizeof(read3), ATT_OP_READ_REQUEST, 3,
                ATT_ERROR_INSUFFICIENT_AUTHORIZATION);
  assert(authorization.calls == 2 &&
         authorization.security_level ==
           HCI_GATT_SERVER_SECURITY_AUTHENTICATED &&
         authorization.encryption_key_size == 16);
  const uint8_t read_blob7[] = {ATT_OP_READ_BLOB_REQUEST, 7, 0, 0, 0};
  request_error(&server, read_blob7, sizeof(read_blob7),
                ATT_OP_READ_BLOB_REQUEST, 7,
                ATT_ERROR_INSUFFICIENT_AUTHORIZATION);
  const uint8_t write3[] = {ATT_OP_WRITE_REQUEST, 3, 0, 'X'};
  request_error(&server, write3, sizeof(write3), ATT_OP_WRITE_REQUEST, 3,
                ATT_ERROR_INSUFFICIENT_AUTHORIZATION);
  assert(!memcmp(device_name, "node", 4));
  const uint8_t command3[] = {ATT_OP_WRITE_COMMAND, 3, 0, 'Y'};
  append_att(command3, sizeof(command3));
  bool received = false;
  assert(!hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) &&
         received && server.result == HCI_GATT_SERVER_COMMAND_REJECTED &&
         server.error_code == ATT_ERROR_INSUFFICIENT_AUTHORIZATION &&
         !memcmp(device_name, "node", 4));
  const uint8_t prepare3[] = {ATT_OP_PREPARE_WRITE_REQUEST, 3, 0, 0, 0, 'Z'};
  request_error(&server, prepare3, sizeof(prepare3),
                ATT_OP_PREPARE_WRITE_REQUEST, 3,
                ATT_ERROR_INSUFFICIENT_AUTHORIZATION);
  assert(!server.prepare_active);

  authorization.result = 0;
  request(&server, prepare3, sizeof(prepare3),
          HCI_GATT_SERVER_PREPARE_WRITE_RESPONSE);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  authorization.result = -EACCES;
  const uint8_t execute[] = {ATT_OP_EXECUTE_WRITE_REQUEST, 1};
  request_error(&server, execute, sizeof(execute),
                ATT_OP_EXECUTE_WRITE_REQUEST, 3,
                ATT_ERROR_INSUFFICIENT_AUTHORIZATION);
  assert(!server.prepare_active && !memcmp(device_name, "node", 4));

  authorization.result = 0;
  authorization.reenter = true;
  authorization.server = &server;
  request(&server, read3, sizeof(read3), HCI_GATT_SERVER_READ_COMPLETE);
  assert(authorization.reentrant_result == -EBUSY);
  assert(hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  authorization.reenter = false;
  assert(!hci_gatt_server_set_authorize(&server, NULL, NULL));
  unsigned int calls = authorization.calls;
  request(&server, read3, sizeof(read3), HCI_GATT_SERVER_READ_COMPLETE);
  assert(authorization.calls == calls &&
         hci_gatt_server_pump(&server, 1000) == 1);
  complete_previous(&server);
  assert(!hci_gatt_server_uninitialize(&server));

  setup(&transport, &tx, &server);
  memset(&authorization, 0, sizeof(authorization));
  authorization.result = 1;
  assert(!hci_gatt_server_set_authorize(&server, authorize_callback,
                                        &authorization));
  append_att(read3, sizeof(read3));
  received = false;
  assert(hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) ==
         -EIO && server.state == HCI_GATT_SERVER_FAULT &&
         authorization.calls == 1);
  assert(hci_gatt_server_uninitialize(&server) == -EUCLEAN);
}

static void validation_faults_and_events(void)
{
  struct hci_transport_s transport;
  struct hci_acl_tx_s tx;
  struct hci_gatt_server_s server;
  struct hci_gatt_server_attribute_s attrs[9];
  attributes(attrs);
  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  memset(&tx, 0, sizeof(tx));
  memset(&server, 0, sizeof(server));
  assert(!hci_transport_initialize(&transport, &ops));
  assert(!hci_acl_tx_initialize(&tx, &transport, 128, 4));
  assert(hci_gatt_server_initialize(NULL, &tx, 1, 23, attrs, 9) == -EINVAL);
  assert(hci_gatt_server_initialize(&server, &tx, 0, 23, attrs, 9) ==
         -EINVAL);
  assert(hci_gatt_server_initialize(&server, &tx, 1, 22, attrs, 9) ==
         -EINVAL);
  assert(hci_gatt_server_initialize(&server, &tx, 1, 518, attrs, 9) ==
         -EINVAL);
  attrs[1].handle = 1;
  assert(hci_gatt_server_initialize(&server, &tx, 1, 23, attrs, 9) ==
         -EINVAL);
  attrs[1].handle = 2;
  attrs[0].type_length = 3;
  assert(hci_gatt_server_initialize(&server, &tx, 1, 23, attrs, 9) ==
         -EINVAL);
  attrs[0].type_length = 2;
  attrs[0].permissions = 4;
  assert(hci_gatt_server_initialize(&server, &tx, 1, 23, attrs, 9) ==
         -EINVAL);
  attrs[0].permissions = HCI_GATT_SERVER_PERMISSION_READ;
  attrs[3].value_length = 3;
  assert(hci_gatt_server_initialize(&server, &tx, 1, 23, attrs, 9) ==
         -EINVAL);
  attrs[3].value_length = 2;
  attrs[0].max_value_length = 513;
  assert(hci_gatt_server_initialize(&server, &tx, 1, 23, attrs, 9) ==
         -EINVAL);
  attrs[0].max_value_length = 2;
  attrs[0].security = 3;
  assert(hci_gatt_server_initialize(&server, &tx, 1, 23, attrs, 9) ==
         -EINVAL);
  attrs[0].security = HCI_GATT_SERVER_SECURITY_NONE;
  attrs[0].minimum_key_size = 7;
  assert(hci_gatt_server_initialize(&server, &tx, 1, 23, attrs, 9) ==
         -EINVAL);
  attrs[0].security = HCI_GATT_SERVER_SECURITY_ENCRYPTED;
  attrs[0].minimum_key_size = 6;
  assert(hci_gatt_server_initialize(&server, &tx, 1, 23, attrs, 9) ==
         -EINVAL);
  attrs[0].minimum_key_size = 17;
  assert(hci_gatt_server_initialize(&server, &tx, 1, 23, attrs, 9) ==
         -EINVAL);
  attrs[0].security = 0;
  attrs[0].minimum_key_size = 0;
  assert(!hci_gatt_server_initialize(&server, &tx, 0x345, 23, attrs, 9));
  const uint8_t hardware[] = {4, 0x10, 1, 0x42};
  append_bytes(hardware, sizeof(hardware));
  bool received = false;
  assert(!hci_gatt_server_receive(&server, 1000, accept_event, NULL,
                                  &received) && received);
  const uint8_t bad_cid[] =
    {2, 0x45, 0x33, 7, 0, 3, 0, 6, 0, 1, 2, 3};
  append_bytes(bad_cid, sizeof(bad_cid));
  assert(hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) ==
         -EPROTONOSUPPORT && server.state == HCI_GATT_SERVER_FAULT &&
         transport.fault);
  assert(hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) ==
         -EUCLEAN);
  assert(hci_gatt_server_uninitialize(&server) == -EUCLEAN);
  assert(hci_gatt_server_receive(NULL, 1000, NULL, NULL, &received) ==
         -ENODEV);
  assert(hci_gatt_server_receive(&server, 1000, NULL, NULL, &received) ==
         -EUCLEAN);
}

int main(void)
{
  initial_reads_blob_and_mtu();
  discovery_and_writes();
  notifications_indications_and_backpressure();
  find_information_mtu_bound();
  security_requirements_and_state();
  authorization_callback();
  validation_faults_and_events();
  puts("GATT server tests passed.");
  return 0;
}
