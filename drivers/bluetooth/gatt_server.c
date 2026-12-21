/****************************************************************************
 * drivers/bluetooth/gatt_server.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "gatt_server.h"

static uint16_t little16(const uint8_t *value)
{
  return (uint16_t)value[0] | (uint16_t)((uint16_t)value[1] << 8);
}

static void write16(uint8_t *output, uint16_t value)
{
  output[0] = (uint8_t)value;
  output[1] = (uint8_t)(value >> 8);
}

static bool valid(const struct hci_gatt_server_s *server)
{
  return server != NULL && server->identity == server &&
         server->tx != NULL && server->tx->identity == server->tx &&
         server->tx->transport != NULL &&
         server->tx->transport->identity == server->tx->transport;
}

static bool health(const struct hci_gatt_server_s *server)
{
  return valid(server) && server->state != HCI_GATT_SERVER_FAULT &&
         !server->tx->fault && !server->tx->transport->fault;
}

static int access_ready(const struct hci_gatt_server_s *server)
{
  if (!valid(server))
    {
      return -ENODEV;
    }
  if (server->callback_active)
    {
      return -EBUSY;
    }
  return health(server) ? 0 : -EUCLEAN;
}

static bool tx_active(const struct hci_gatt_server_s *server)
{
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      if (server->tx->slots[i].active &&
          server->tx->slots[i].handle == server->handle)
        {
          return true;
        }
    }
  return false;
}

static int fail(struct hci_gatt_server_s *server, int error)
{
  server->state = HCI_GATT_SERVER_FAULT;
  return error;
}

static int find_attribute(const struct hci_gatt_server_s *server,
                          uint16_t handle)
{
  for (unsigned int i = 0; i < server->attribute_count; i++)
    {
      if (server->attributes[i].handle == handle)
        {
          return (int)i;
        }
    }
  return -1;
}

static bool type_is(const struct hci_gatt_server_attribute_s *attribute,
                    const uint8_t *type, uint8_t type_length)
{
  return attribute->type_length == type_length &&
         !memcmp(attribute->type, type, type_length);
}

static bool type_uuid16(const struct hci_gatt_server_attribute_s *attribute,
                        uint16_t uuid)
{
  return attribute->type_length == 2 && little16(attribute->type) == uuid;
}

static bool attribute_security_valid(
  const struct hci_gatt_server_attribute_s *attribute)
{
  if (attribute->security > HCI_GATT_SERVER_SECURITY_AUTHENTICATED)
    {
      return false;
    }
  if (attribute->security == HCI_GATT_SERVER_SECURITY_NONE)
    {
      return attribute->minimum_key_size == 0;
    }
  return attribute->minimum_key_size == 0 ||
         (attribute->minimum_key_size >= HCI_GATT_SERVER_MIN_KEY_SIZE &&
          attribute->minimum_key_size <= HCI_GATT_SERVER_MAX_KEY_SIZE);
}

static uint8_t security_error(
  const struct hci_gatt_server_s *server,
  const struct hci_gatt_server_attribute_s *attribute)
{
  if (attribute->security == HCI_GATT_SERVER_SECURITY_NONE)
    {
      return 0;
    }
  if (server->security_level == HCI_GATT_SERVER_SECURITY_NONE)
    {
      return ATT_ERROR_INSUFFICIENT_ENCRYPTION;
    }
  if (attribute->security == HCI_GATT_SERVER_SECURITY_AUTHENTICATED &&
      server->security_level < HCI_GATT_SERVER_SECURITY_AUTHENTICATED)
    {
      return ATT_ERROR_INSUFFICIENT_AUTHENTICATION;
    }
  if (attribute->minimum_key_size != 0 &&
      server->encryption_key_size < attribute->minimum_key_size)
    {
      return ATT_ERROR_INSUFFICIENT_ENCRYPTION_KEY_SIZE;
    }
  return 0;
}

static int authorize_access(struct hci_gatt_server_s *server,
                            uint8_t opcode, uint16_t handle,
                            uint8_t *att_error)
{
  *att_error = 0;
  if (server->authorize == NULL)
    {
      return 0;
    }
  server->callback_active = true;
  int result = server->authorize(
    server->authorize_argument, opcode, handle, server->security_level,
    server->encryption_key_size);
  server->callback_active = false;
  if (result == 0)
    {
      return 0;
    }
  if (result < 0)
    {
      *att_error = ATT_ERROR_INSUFFICIENT_AUTHORIZATION;
      return 0;
    }
  return fail(server, -EIO);
}

static int queue_pdu(struct hci_gatt_server_s *server, const uint8_t *pdu,
                     size_t length, uint8_t result)
{
  if (tx_active(server))
    {
      return -EBUSY;
    }
  uint8_t frame[L2CAP_BASIC_HEADER_SIZE + ATT_MAX_PDU];
  size_t frame_length;
  int ret = l2cap_basic_encode(ATT_CID_FIXED, pdu, length, frame,
                               sizeof(frame), &frame_length);
  if (ret < 0)
    {
      return fail(server, ret);
    }
  ret = hci_acl_tx_queue(server->tx, server->handle, frame, frame_length);
  if (ret == -EBUSY || ret == -ENOMEM)
    {
      return ret;
    }
  if (ret < 0)
    {
      return fail(server, ret);
    }
  server->state = HCI_GATT_SERVER_SENDING;
  server->result = result;
  return 0;
}

static int error_response(struct hci_gatt_server_s *server,
                          uint8_t request_opcode, uint16_t handle,
                          uint8_t error_code)
{
  uint8_t pdu[5];
  size_t length;
  int ret = att_encode_error_response(request_opcode, handle, error_code,
                                      pdu, sizeof(pdu), &length);
  if (ret == 0)
    {
      ret = queue_pdu(server, pdu, length, HCI_GATT_SERVER_ERROR_QUEUED);
    }
  if (ret == 0)
    {
      server->error_code = error_code;
    }
  return ret;
}

static int find_information(struct hci_gatt_server_s *server,
                            const struct att_pdu_s *request)
{
  uint16_t start, end;
  int ret = att_decode_find_information_request(request, &start, &end);
  if (ret < 0)
    {
      return error_response(server, request->opcode, 0,
                            ATT_ERROR_INVALID_PDU);
    }
  int first = -1;
  for (unsigned int i = 0; i < server->attribute_count; i++)
    {
      uint16_t handle = server->attributes[i].handle;
      if (handle >= start && handle <= end)
        {
          first = (int)i;
          break;
        }
    }
  if (first < 0)
    {
      return error_response(server, request->opcode, start,
                            ATT_ERROR_ATTRIBUTE_NOT_FOUND);
    }
  uint8_t uuid_length = server->attributes[first].type_length;
  uint8_t format = uuid_length == 2 ? 1u : 2u;
  size_t entry_size = uuid_length == 2 ? 4u : 18u;
  size_t capacity = server->mtu - 2u;
  uint8_t entries[ATT_MAX_PDU];
  size_t used = 0;
  for (unsigned int i = (unsigned int)first; i < server->attribute_count;
       i++)
    {
      const struct hci_gatt_server_attribute_s *attribute =
        &server->attributes[i];
      if (attribute->handle > end || attribute->type_length != uuid_length ||
          used + entry_size > capacity)
        {
          break;
        }
      write16(entries + used, attribute->handle);
      memcpy(entries + used + 2, attribute->type, uuid_length);
      used += entry_size;
    }
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  ret = att_encode_find_information_response(format, entries, used, pdu,
                                              sizeof(pdu), &length);
  return ret < 0 ? fail(server, ret) :
    queue_pdu(server, pdu, length, HCI_GATT_SERVER_RESPONSE_QUEUED);
}

static uint16_t service_end(const struct hci_gatt_server_s *server,
                            unsigned int index, uint16_t requested_end)
{
  uint16_t end = requested_end;
  for (unsigned int i = index + 1; i < server->attribute_count; i++)
    {
      if (type_uuid16(&server->attributes[i],
                      HCI_GATT_SERVER_PRIMARY_SERVICE_UUID))
        {
          uint16_t next = server->attributes[i].handle - 1u;
          if (next < end)
            {
              end = next;
            }
          break;
        }
    }
  return end;
}

static int read_by_group(struct hci_gatt_server_s *server,
                         const struct att_pdu_s *request)
{
  struct att_read_by_type_request_s parsed;
  int ret = att_decode_read_by_group_type_request(request, &parsed);
  if (ret < 0 || parsed.uuid_length != 2 ||
      little16(parsed.uuid) != HCI_GATT_SERVER_PRIMARY_SERVICE_UUID)
    {
      return error_response(server, request->opcode, 0,
                            ATT_ERROR_UNSUPPORTED_GROUP_TYPE);
    }
  int first = -1;
  for (unsigned int i = 0; i < server->attribute_count; i++)
    {
      const struct hci_gatt_server_attribute_s *attribute =
        &server->attributes[i];
      if (attribute->handle >= parsed.start_handle &&
          attribute->handle <= parsed.end_handle &&
          type_uuid16(attribute, HCI_GATT_SERVER_PRIMARY_SERVICE_UUID))
        {
          first = (int)i;
          break;
        }
    }
  if (first < 0)
    {
      return error_response(server, request->opcode, parsed.start_handle,
                            ATT_ERROR_ATTRIBUTE_NOT_FOUND);
    }
  uint8_t uuid_length = server->attributes[first].value_length;
  if (uuid_length != 2 && uuid_length != 16)
    {
      return error_response(server, request->opcode, parsed.start_handle,
                            ATT_ERROR_UNLIKELY_ERROR);
    }
  size_t entry_length = 4u + uuid_length;
  size_t capacity = (server->mtu - 2u) / entry_length * entry_length;
  uint8_t entries[ATT_MAX_PDU];
  size_t used = 0;
  for (unsigned int i = (unsigned int)first; i < server->attribute_count;
       i++)
    {
      const struct hci_gatt_server_attribute_s *attribute =
        &server->attributes[i];
      if (attribute->handle > parsed.end_handle)
        {
          break;
        }
      if (!type_uuid16(attribute, HCI_GATT_SERVER_PRIMARY_SERVICE_UUID) ||
          attribute->value_length != uuid_length)
        {
          continue;
        }
      if (used + entry_length > capacity)
        {
          break;
        }
      write16(entries + used, attribute->handle);
      write16(entries + used + 2,
              service_end(server, i, parsed.end_handle));
      memcpy(entries + used + 4, attribute->value, uuid_length);
      used += entry_length;
    }
  if (used == 0)
    {
      return error_response(server, request->opcode, parsed.start_handle,
                            ATT_ERROR_ATTRIBUTE_NOT_FOUND);
    }
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  ret = att_encode_read_by_group_type_response((uint8_t)entry_length,
                                                entries, used, pdu,
                                                sizeof(pdu), &length);
  return ret < 0 ? fail(server, ret) :
    queue_pdu(server, pdu, length, HCI_GATT_SERVER_RESPONSE_QUEUED);
}

static int find_by_type(struct hci_gatt_server_s *server,
                        const struct att_pdu_s *request)
{
  struct att_find_by_type_value_request_s parsed;
  int ret = att_decode_find_by_type_value_request(request, &parsed);
  if (ret < 0)
    {
      return error_response(server, request->opcode, 0,
                            ATT_ERROR_INVALID_PDU);
    }
  uint8_t pairs[ATT_MAX_PDU];
  size_t used = 0;
  size_t capacity = (server->mtu - 1u) / 4u * 4u;
  for (unsigned int i = 0; i < server->attribute_count; i++)
    {
      const struct hci_gatt_server_attribute_s *attribute =
        &server->attributes[i];
      if (attribute->handle < parsed.start_handle ||
          attribute->handle > parsed.end_handle ||
          attribute->type_length != 2 ||
          little16(attribute->type) != parsed.attribute_type ||
          attribute->value_length != parsed.value_length ||
          (parsed.value_length != 0 &&
           memcmp(attribute->value, parsed.value, parsed.value_length)))
        {
          continue;
        }
      if (used + 4u > capacity)
        {
          break;
        }
      write16(pairs + used, attribute->handle);
      uint16_t end = attribute->handle;
      if (type_uuid16(attribute, HCI_GATT_SERVER_PRIMARY_SERVICE_UUID))
        {
          end = service_end(server, i, parsed.end_handle);
        }
      write16(pairs + used + 2, end);
      used += 4;
    }
  if (used == 0)
    {
      return error_response(server, request->opcode, parsed.start_handle,
                            ATT_ERROR_ATTRIBUTE_NOT_FOUND);
    }
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  ret = att_encode_find_by_type_value_response(pairs, used, pdu,
                                                sizeof(pdu), &length);
  return ret < 0 ? fail(server, ret) :
    queue_pdu(server, pdu, length, HCI_GATT_SERVER_RESPONSE_QUEUED);
}

static int read_by_type(struct hci_gatt_server_s *server,
                        const struct att_pdu_s *request)
{
  struct att_read_by_type_request_s parsed;
  int ret = att_decode_read_by_type_request(request, &parsed);
  if (ret < 0)
    {
      return error_response(server, request->opcode, 0,
                            ATT_ERROR_INVALID_PDU);
    }
  int first = -1;
  for (unsigned int i = 0; i < server->attribute_count; i++)
    {
      const struct hci_gatt_server_attribute_s *attribute =
        &server->attributes[i];
      if (attribute->handle >= parsed.start_handle &&
          attribute->handle <= parsed.end_handle &&
          type_is(attribute, parsed.uuid, parsed.uuid_length))
        {
          first = (int)i;
          break;
        }
    }
  if (first < 0)
    {
      return error_response(server, request->opcode, parsed.start_handle,
                            ATT_ERROR_ATTRIBUTE_NOT_FOUND);
    }
  const struct hci_gatt_server_attribute_s *initial =
    &server->attributes[first];
  size_t entry_length = 2u + initial->value_length;
  if (entry_length + 2u > server->mtu)
    {
      return error_response(server, request->opcode, initial->handle,
                            ATT_ERROR_INSUFFICIENT_RESOURCES);
    }
  size_t capacity = (server->mtu - 2u) / entry_length * entry_length;
  uint8_t entries[ATT_MAX_PDU];
  size_t used = 0;
  for (unsigned int i = (unsigned int)first; i < server->attribute_count;
       i++)
    {
      const struct hci_gatt_server_attribute_s *attribute =
        &server->attributes[i];
      if (attribute->handle > parsed.end_handle)
        {
          break;
        }
      if (!type_is(attribute, parsed.uuid, parsed.uuid_length) ||
          attribute->value_length != initial->value_length)
        {
          continue;
        }
      if (used + entry_length > capacity)
        {
          break;
        }
      write16(entries + used, attribute->handle);
      if (attribute->value_length != 0)
        {
          memcpy(entries + used + 2, attribute->value,
                 attribute->value_length);
        }
      used += entry_length;
    }
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  ret = att_encode_read_by_type_response((uint8_t)entry_length, entries,
                                         used, pdu, sizeof(pdu), &length);
  return ret < 0 ? fail(server, ret) :
    queue_pdu(server, pdu, length, HCI_GATT_SERVER_RESPONSE_QUEUED);
}

static int read_request(struct hci_gatt_server_s *server,
                        const struct att_pdu_s *request)
{
  uint16_t handle;
  int ret = att_decode_read_request(request, &handle);
  if (ret < 0)
    {
      return error_response(server, request->opcode, 0,
                            ATT_ERROR_INVALID_PDU);
    }
  int index = find_attribute(server, handle);
  if (index < 0)
    {
      return error_response(server, request->opcode, handle,
                            ATT_ERROR_INVALID_HANDLE);
    }
  const struct hci_gatt_server_attribute_s *attribute =
    &server->attributes[index];
  if ((attribute->permissions & HCI_GATT_SERVER_PERMISSION_READ) == 0)
    {
      return error_response(server, request->opcode, handle,
                            ATT_ERROR_READ_NOT_PERMITTED);
    }
  uint8_t error = security_error(server, attribute);
  if (error != 0)
    {
      return error_response(server, request->opcode, handle, error);
    }
  uint8_t auth_error;
  ret = authorize_access(server, request->opcode, handle, &auth_error);
  if (ret < 0)
    {
      return ret;
    }
  if (auth_error != 0)
    {
      return error_response(server, request->opcode, handle, auth_error);
    }
  size_t length = attribute->value_length < server->mtu - 1u ?
    attribute->value_length : server->mtu - 1u;
  uint8_t pdu[ATT_MAX_PDU];
  ret = att_encode_read_response(attribute->value, length, pdu,
                                 sizeof(pdu), &length);
  if (ret < 0)
    {
      return fail(server, ret);
    }
  server->last_handle = handle;
  return queue_pdu(server, pdu, length, HCI_GATT_SERVER_READ_COMPLETE);
}

static int read_blob(struct hci_gatt_server_s *server,
                     const struct att_pdu_s *request)
{
  struct att_read_blob_request_s parsed;
  int ret = att_decode_read_blob_request(request, &parsed);
  if (ret < 0)
    {
      return error_response(server, request->opcode, 0,
                            ATT_ERROR_INVALID_PDU);
    }
  int index = find_attribute(server, parsed.handle);
  if (index < 0)
    {
      return error_response(server, request->opcode, parsed.handle,
                            ATT_ERROR_INVALID_HANDLE);
    }
  const struct hci_gatt_server_attribute_s *attribute =
    &server->attributes[index];
  if ((attribute->permissions & HCI_GATT_SERVER_PERMISSION_READ) == 0)
    {
      return error_response(server, request->opcode, parsed.handle,
                            ATT_ERROR_READ_NOT_PERMITTED);
    }
  uint8_t error = security_error(server, attribute);
  if (error != 0)
    {
      return error_response(server, request->opcode, parsed.handle, error);
    }
  uint8_t auth_error;
  ret = authorize_access(server, request->opcode, parsed.handle,
                         &auth_error);
  if (ret < 0)
    {
      return ret;
    }
  if (auth_error != 0)
    {
      return error_response(server, request->opcode, parsed.handle,
                            auth_error);
    }
  if (attribute->value_length <= server->mtu - 1u)
    {
      return error_response(server, request->opcode, parsed.handle,
                            ATT_ERROR_ATTRIBUTE_NOT_LONG);
    }
  if (parsed.offset >= attribute->value_length)
    {
      return error_response(server, request->opcode, parsed.handle,
                            ATT_ERROR_INVALID_OFFSET);
    }
  size_t remaining = attribute->value_length - parsed.offset;
  size_t length = remaining < server->mtu - 1u ? remaining :
    server->mtu - 1u;
  uint8_t pdu[ATT_MAX_PDU];
  size_t encoded_length;
  ret = att_encode_read_response(attribute->value + parsed.offset, length,
                                 pdu, sizeof(pdu), &encoded_length);
  /* Read Blob Response shares the Read Response encoding except for opcode. */
  if (ret == 0)
    {
      pdu[0] = ATT_OP_READ_BLOB_RESPONSE;
      server->last_handle = parsed.handle;
      return queue_pdu(server, pdu, encoded_length,
                       HCI_GATT_SERVER_READ_BLOB_COMPLETE);
    }
  return fail(server, ret);
}

static uint8_t write_error(
  const struct hci_gatt_server_s *server,
  const struct hci_gatt_server_attribute_s *attribute, uint16_t len,
  uint8_t opcode)
{
  if (attribute == NULL)
    {
      return ATT_ERROR_INVALID_HANDLE;
    }
  if ((attribute->permissions & HCI_GATT_SERVER_PERMISSION_WRITE) == 0)
    {
      return ATT_ERROR_WRITE_NOT_PERMITTED;
    }
  uint8_t error = security_error(server, attribute);
  if (error != 0)
    {
      return error;
    }
  if (len > attribute->max_value_length)
    {
      return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
    }
  (void)opcode;
  return 0;
}

static int write_request(struct hci_gatt_server_s *server,
                         const struct att_pdu_s *request)
{
  struct att_handle_value_s write;
  int ret = att_decode_write(request, request->opcode, &write);
  if (ret < 0)
    {
      if (request->opcode == ATT_OP_WRITE_COMMAND)
        {
          server->error_code = ATT_ERROR_INVALID_PDU;
          server->result = HCI_GATT_SERVER_COMMAND_REJECTED;
          return 0;
        }
      return error_response(server, request->opcode, 0,
                            ATT_ERROR_INVALID_PDU);
    }
  int index = find_attribute(server, write.handle);
  const struct hci_gatt_server_attribute_s *attribute = index < 0 ? NULL :
    &server->attributes[index];
  uint8_t error = server->prepare_active &&
    write.handle == server->prepare_handle ?
    ATT_ERROR_PREPARE_QUEUE_FULL :
    write_error(server, attribute, write.value_length, request->opcode);
  if (error == 0 && type_uuid16(attribute, HCI_GATT_SERVER_CCCD_UUID) &&
      (write.value_length != 2 || little16(write.value) > 3u))
    {
      error = ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
    }
  if (error == 0)
    {
      uint8_t auth_error;
      ret = authorize_access(server, request->opcode, write.handle,
                             &auth_error);
      if (ret < 0)
        {
          return ret;
        }
      error = auth_error;
    }
  if (error != 0)
    {
      if (request->opcode == ATT_OP_WRITE_COMMAND)
        {
          server->error_code = error;
          server->last_handle = write.handle;
          server->result = HCI_GATT_SERVER_COMMAND_REJECTED;
          return 0;
        }
      return error_response(server, request->opcode, write.handle, error);
    }
  if (write.value_length != 0)
    {
      memcpy(attribute->value, write.value, write.value_length);
    }
  server->attributes[index].value_length = write.value_length;
  server->last_handle = write.handle;
  if (request->opcode == ATT_OP_WRITE_COMMAND)
    {
      server->result = HCI_GATT_SERVER_WRITE_COMMAND_COMPLETE;
      return 0;
    }
  uint8_t pdu[1];
  size_t length;
  ret = att_encode_write_response(pdu, sizeof(pdu), &length);
  return ret < 0 ? fail(server, ret) :
    queue_pdu(server, pdu, length, HCI_GATT_SERVER_WRITE_COMPLETE);
}

static void clear_prepare(struct hci_gatt_server_s *server)
{
  volatile uint8_t *bytes = server->prepare_value;
  for (size_t i = 0; i < sizeof(server->prepare_value); i++)
    {
      bytes[i] = 0;
    }
  server->prepare_active = false;
  server->prepare_chunks = 0;
  server->prepare_handle = 0;
  server->prepare_length = 0;
}

static int prepare_write(struct hci_gatt_server_s *server,
                         const struct att_pdu_s *request)
{
  struct att_prepare_write_s parsed;
  int ret = att_decode_prepare_write(request,
                                     ATT_OP_PREPARE_WRITE_REQUEST, &parsed);
  if (ret < 0 || parsed.value_length == 0)
    {
      return error_response(server, request->opcode, 0,
                            ATT_ERROR_INVALID_PDU);
    }
  int index = find_attribute(server, parsed.handle);
  const struct hci_gatt_server_attribute_s *attribute = index < 0 ? NULL :
    &server->attributes[index];
  if (attribute == NULL)
    {
      return error_response(server, request->opcode, parsed.handle,
                            ATT_ERROR_INVALID_HANDLE);
    }
  if ((attribute->permissions & HCI_GATT_SERVER_PERMISSION_WRITE) == 0)
    {
      return error_response(server, request->opcode, parsed.handle,
                            ATT_ERROR_WRITE_NOT_PERMITTED);
    }
  uint8_t error = security_error(server, attribute);
  if (error != 0)
    {
      return error_response(server, request->opcode, parsed.handle, error);
    }
  if (parsed.value_length > attribute->max_value_length ||
      parsed.offset > attribute->max_value_length ||
      parsed.value_length > attribute->max_value_length - parsed.offset)
    {
      return error_response(server, request->opcode, parsed.handle,
                            parsed.value_length > attribute->max_value_length ?
                            ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH :
                            ATT_ERROR_INVALID_OFFSET);
    }
  if (server->prepare_active &&
      (parsed.handle != server->prepare_handle ||
       server->prepare_chunks >= HCI_GATT_SERVER_PREPARE_CHUNKS))
    {
      return error_response(server, request->opcode, parsed.handle,
                            ATT_ERROR_PREPARE_QUEUE_FULL);
    }
  uint16_t expected = server->prepare_active ? server->prepare_length : 0;
  if (parsed.offset != expected)
    {
      return error_response(server, request->opcode, parsed.handle,
                            ATT_ERROR_INVALID_OFFSET);
    }
  uint8_t auth_error;
  ret = authorize_access(server, request->opcode, parsed.handle,
                         &auth_error);
  if (ret < 0)
    {
      return ret;
    }
  if (auth_error != 0)
    {
      return error_response(server, request->opcode, parsed.handle,
                            auth_error);
    }
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  ret = att_encode_prepare_write(
    ATT_OP_PREPARE_WRITE_RESPONSE, parsed.handle, parsed.offset,
    parsed.value, parsed.value_length, pdu, sizeof(pdu), &length);
  if (ret < 0)
    {
      return fail(server, ret);
    }
  ret = queue_pdu(server, pdu, length,
                  HCI_GATT_SERVER_PREPARE_WRITE_RESPONSE);
  if (ret < 0)
    {
      return ret;
    }
  if (!server->prepare_active)
    {
      server->prepare_active = true;
      server->prepare_handle = parsed.handle;
    }
  memcpy(server->prepare_value + parsed.offset, parsed.value,
         parsed.value_length);
  server->prepare_length = (uint16_t)(parsed.offset +
                                      parsed.value_length);
  server->prepare_chunks++;
  return 0;
}

static int execute_write(struct hci_gatt_server_s *server,
                         const struct att_pdu_s *request)
{
  uint8_t flags;
  int ret = att_decode_execute_write_request(request, &flags);
  if (ret < 0 || !server->prepare_active)
    {
      return error_response(server, request->opcode, 0,
                            ATT_ERROR_INVALID_PDU);
    }
  if (flags == 0)
    {
      uint8_t pdu[1];
      size_t length;
      ret = att_encode_execute_write_response(pdu, sizeof(pdu), &length);
      if (ret < 0)
        {
          return fail(server, ret);
        }
      ret = queue_pdu(server, pdu, length,
                      HCI_GATT_SERVER_EXECUTE_WRITE_CANCELLED);
      if (ret == 0)
        {
          clear_prepare(server);
        }
      return ret;
    }
  int index = find_attribute(server, server->prepare_handle);
  uint8_t error = 0;
  const struct hci_gatt_server_attribute_s *attribute = index < 0 ? NULL :
    &server->attributes[index];
  if (attribute == NULL)
    {
      error = ATT_ERROR_INVALID_HANDLE;
    }
  else if ((attribute->permissions & HCI_GATT_SERVER_PERMISSION_WRITE) == 0)
    {
      error = ATT_ERROR_WRITE_NOT_PERMITTED;
    }
  else
    {
      error = security_error(server, attribute);
      if (error == 0 &&
          server->prepare_length > attribute->max_value_length)
        {
          error = ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
        }
      else if (error == 0 &&
               type_uuid16(attribute, HCI_GATT_SERVER_CCCD_UUID) &&
               (server->prepare_length != 2 ||
                little16(server->prepare_value) > 3u))
        {
          error = ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
        }
    }
  if (error == 0)
    {
      uint8_t auth_error;
      ret = authorize_access(server, request->opcode,
                             server->prepare_handle, &auth_error);
      if (ret < 0)
        {
          return ret;
        }
      error = auth_error;
    }
  if (error != 0)
    {
      uint16_t failed_handle = server->prepare_handle;
      clear_prepare(server);
      return error_response(server, request->opcode,
                            failed_handle, error);
    }
  uint8_t pdu[1];
  size_t length;
  ret = att_encode_execute_write_response(pdu, sizeof(pdu), &length);
  if (ret < 0)
    {
      return fail(server, ret);
    }
  ret = queue_pdu(server, pdu, length,
                  HCI_GATT_SERVER_EXECUTE_WRITE_COMPLETE);
  if (ret < 0)
    {
      return ret;
    }
  if (server->prepare_length != 0)
    {
      memcpy(attribute->value, server->prepare_value,
             server->prepare_length);
    }
  server->attributes[index].value_length = server->prepare_length;
  server->last_handle = server->prepare_handle;
  clear_prepare(server);
  return 0;
}

static int process_pdu(struct hci_gatt_server_s *server,
                       const uint8_t *bytes, size_t length)
{
  struct att_pdu_s request;
  int ret = att_parse(bytes, length, &request);
  if (ret < 0)
    {
      return fail(server, ret);
    }
  server->last_opcode = request.opcode;
  server->error_code = 0;
  server->result = HCI_GATT_SERVER_NONE;
  if (length > server->mtu)
    {
      return fail(server, -EMSGSIZE);
    }
  switch (request.opcode)
    {
      case ATT_OP_EXCHANGE_MTU_REQUEST:
        {
          uint16_t peer;
          ret = att_decode_exchange_mtu(&request,
                                        ATT_OP_EXCHANGE_MTU_REQUEST, &peer);
          if (ret < 0)
            {
              return error_response(server, request.opcode, 0,
                                    ATT_ERROR_INVALID_PDU);
            }
          server->peer_mtu = peer;
          server->mtu = peer < server->local_mtu ? peer : server->local_mtu;
          uint8_t pdu[3];
          size_t response_length;
          ret = att_encode_exchange_mtu(ATT_OP_EXCHANGE_MTU_RESPONSE,
                                        server->local_mtu, pdu, sizeof(pdu),
                                        &response_length);
          return ret < 0 ? fail(server, ret) :
            queue_pdu(server, pdu, response_length,
                      HCI_GATT_SERVER_MTU_EXCHANGED);
        }
      case ATT_OP_FIND_INFORMATION_REQUEST:
        return find_information(server, &request);
      case ATT_OP_FIND_BY_TYPE_VALUE_REQUEST:
        return find_by_type(server, &request);
      case ATT_OP_READ_BY_TYPE_REQUEST:
        return read_by_type(server, &request);
      case ATT_OP_READ_BY_GROUP_TYPE_REQUEST:
        return read_by_group(server, &request);
      case ATT_OP_READ_REQUEST:
        return read_request(server, &request);
      case ATT_OP_READ_BLOB_REQUEST:
        return read_blob(server, &request);
      case ATT_OP_WRITE_REQUEST:
      case ATT_OP_WRITE_COMMAND:
        return write_request(server, &request);
      case ATT_OP_PREPARE_WRITE_REQUEST:
        return prepare_write(server, &request);
      case ATT_OP_EXECUTE_WRITE_REQUEST:
        return execute_write(server, &request);
      case ATT_OP_CONFIRMATION:
        ret = att_decode_confirmation(&request);
        if (ret < 0 || !server->indication_pending)
          {
            return fail(server, ret < 0 ? ret : -EPROTO);
          }
        server->indication_pending = false;
        server->confirmation_received = true;
        server->result = HCI_GATT_SERVER_CONFIRMATION_RECEIVED;
        return 0;
      case ATT_OP_ERROR_RESPONSE:
      case ATT_OP_EXCHANGE_MTU_RESPONSE:
      case ATT_OP_FIND_INFORMATION_RESPONSE:
      case ATT_OP_FIND_BY_TYPE_VALUE_RESPONSE:
      case ATT_OP_READ_BY_TYPE_RESPONSE:
      case ATT_OP_READ_BY_GROUP_TYPE_RESPONSE:
      case ATT_OP_READ_RESPONSE:
      case ATT_OP_READ_BLOB_RESPONSE:
      case ATT_OP_WRITE_RESPONSE:
      case ATT_OP_PREPARE_WRITE_RESPONSE:
      case ATT_OP_EXECUTE_WRITE_RESPONSE:
      case ATT_OP_NOTIFICATION:
      case ATT_OP_INDICATION:
        return fail(server, -EPROTO);
      default:
        return error_response(server, request.opcode, 0,
                              ATT_ERROR_REQUEST_NOT_SUPPORTED);
    }
}

static int server_acl(void *argument,
                      const struct hci_h4_acl_packet_s *packet)
{
  struct hci_gatt_server_s *server = argument;
  struct hci_acl_reassembly_result_s acl;
  int ret = hci_acl_reassembly_feed(&server->reassembly, packet, &acl);
  if (ret <= 0)
    {
      return ret < 0 ? fail(server, ret) : 0;
    }
  struct l2cap_basic_frame_s frame;
  ret = l2cap_frame_from_acl(&acl, &frame);
  if (ret < 0)
    {
      return fail(server, ret);
    }
  if (frame.cid != ATT_CID_FIXED || frame.payload_length > ATT_MAX_PDU)
    {
      return fail(server, frame.cid != ATT_CID_FIXED ?
                   -EPROTONOSUPPORT : -EMSGSIZE);
    }
  if (server->pending_input)
    {
      return fail(server, -EBUSY);
    }
  memcpy(server->pending_pdu, frame.payload, frame.payload_length);
  server->pending_length = frame.payload_length;
  server->pending_input = true;
  return 0;
}

struct server_event_route_s
{
  struct hci_gatt_server_s *server;
  hci_transport_event_fn callback;
  void *argument;
};

static int server_event(void *argument,
                        const struct hci_h4_event_packet_s *event)
{
  struct server_event_route_s *route = argument;
  if (route->callback == NULL)
    {
      return -ENOMSG;
    }
  int ret = route->callback(route->argument, event);
  return ret > 0 ? -EIO : ret;
}

int hci_gatt_server_initialize(
  struct hci_gatt_server_s *server, struct hci_acl_tx_s *tx,
  uint16_t handle, uint16_t local_mtu,
  const struct hci_gatt_server_attribute_s *attributes,
  unsigned int attribute_count)
{
  if (server == NULL || tx == NULL || attributes == NULL ||
      attribute_count == 0 ||
      attribute_count > HCI_GATT_SERVER_MAX_ATTRIBUTES ||
      tx->identity != tx || server->identity != NULL ||
      handle == 0 || handle > HCI_H4_ACL_HANDLE_MASK ||
      local_mtu < ATT_MIN_MTU || local_mtu > ATT_MAX_PDU)
    {
      return -EINVAL;
    }
  if (tx->fault || tx->transport == NULL ||
      tx->transport->identity != tx->transport || tx->transport->fault)
    {
      return -EUCLEAN;
    }
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      if (tx->slots[i].active && tx->slots[i].handle == handle)
        {
          return -EBUSY;
        }
    }
  uint16_t previous = 0;
  for (unsigned int i = 0; i < attribute_count; i++)
    {
      const struct hci_gatt_server_attribute_s *attribute = &attributes[i];
      if (attribute->handle == 0 || attribute->handle <= previous ||
          (attribute->type_length != 2 && attribute->type_length != 16) ||
          (attribute->permissions &
           (uint8_t)~(HCI_GATT_SERVER_PERMISSION_READ |
                      HCI_GATT_SERVER_PERMISSION_WRITE)) != 0 ||
          !attribute_security_valid(attribute) ||
          attribute->value_length > attribute->max_value_length ||
          attribute->max_value_length > HCI_GATT_SERVER_MAX_VALUE ||
          (attribute->max_value_length != 0 && attribute->value == NULL) ||
          (attribute->value_length != 0 && attribute->value == NULL))
        {
          return -EINVAL;
        }
      previous = attribute->handle;
    }
  memset(server, 0, sizeof(*server));
  memcpy(server->attributes, attributes,
         attribute_count * sizeof(*attributes));
  server->attribute_count = (uint8_t)attribute_count;
  server->tx = tx;
  server->handle = handle;
  server->local_mtu = local_mtu;
  server->peer_mtu = ATT_MIN_MTU;
  server->mtu = ATT_MIN_MTU;
  hci_acl_reassembly_begin(&server->reassembly);
  server->state = HCI_GATT_SERVER_WAITING;
  server->identity = server;
  return 0;
}

int hci_gatt_server_set_security(struct hci_gatt_server_s *server,
                                 uint8_t security_level,
                                 uint8_t encryption_key_size)
{
  int ret = access_ready(server);
  if (ret < 0)
    {
      return ret;
    }
  if (security_level > HCI_GATT_SERVER_SECURITY_AUTHENTICATED ||
      (security_level == HCI_GATT_SERVER_SECURITY_NONE ?
       encryption_key_size != 0 :
       encryption_key_size < HCI_GATT_SERVER_MIN_KEY_SIZE ||
       encryption_key_size > HCI_GATT_SERVER_MAX_KEY_SIZE))
    {
      return -EINVAL;
    }
  if (server->state != HCI_GATT_SERVER_WAITING || tx_active(server) ||
      server->pending_input || server->indication_pending ||
      server->prepare_active)
    {
      return -EBUSY;
    }
  server->security_level = security_level;
  server->encryption_key_size = security_level ==
    HCI_GATT_SERVER_SECURITY_NONE ? 0 : encryption_key_size;
  return 0;
}

int hci_gatt_server_get_security(
  const struct hci_gatt_server_s *server, uint8_t *security_level,
  uint8_t *encryption_key_size)
{
  if (server == NULL || security_level == NULL ||
      encryption_key_size == NULL)
    {
      return -EINVAL;
    }
  if (!valid(server))
    {
      return -ENODEV;
    }
  *security_level = server->security_level;
  *encryption_key_size = server->encryption_key_size;
  return 0;
}

int hci_gatt_server_set_authorize(
  struct hci_gatt_server_s *server, hci_gatt_server_authorize_fn callback,
  void *argument)
{
  int ret = access_ready(server);
  if (ret < 0)
    {
      return ret;
    }
  if (server->state != HCI_GATT_SERVER_WAITING || tx_active(server) ||
      server->pending_input || server->indication_pending ||
      server->prepare_active)
    {
      return -EBUSY;
    }
  server->authorize = callback;
  server->authorize_argument = callback == NULL ? NULL : argument;
  return 0;
}

int hci_gatt_server_notify(
  struct hci_gatt_server_s *server, uint16_t handle,
  const uint8_t *value, size_t value_length, bool indication)
{
  int ready = access_ready(server);
  if (ready < 0)
    {
      return ready;
    }
  int index = find_attribute(server, handle);
  if (index < 0 ||
      value_length > server->attributes[index].max_value_length ||
      value_length > HCI_GATT_SERVER_MAX_VALUE ||
      value_length > server->mtu - 3u ||
      (value_length != 0 && value == NULL) || (indication &&
      server->indication_pending))
    {
      return indication && server->indication_pending ? -EBUSY : -EINVAL;
    }
  if (server->state != HCI_GATT_SERVER_WAITING || tx_active(server))
    {
      return -EBUSY;
    }
  uint8_t pdu[ATT_MAX_PDU];
  size_t length;
  int ret = att_encode_notification(
    indication ? ATT_OP_INDICATION : ATT_OP_NOTIFICATION, handle, value,
    value_length, pdu, sizeof(pdu), &length);
  if (ret < 0)
    {
      return ret;
    }
  ret = queue_pdu(server, pdu, length, indication ?
                  HCI_GATT_SERVER_INDICATION_QUEUED :
                  HCI_GATT_SERVER_NOTIFICATION_QUEUED);
  if (ret == 0 && indication)
    {
      server->indication_pending = true;
      server->indication_handle = handle;
      server->confirmation_received = false;
    }
  return ret;
}

int hci_gatt_server_subscription(
  const struct hci_gatt_server_s *server, uint16_t cccd_handle,
  uint16_t *mask)
{
  if (!valid(server) || mask == NULL)
    {
      return -EINVAL;
    }
  int index = find_attribute(server, cccd_handle);
  if (index < 0)
    {
      return -ENOENT;
    }
  const struct hci_gatt_server_attribute_s *attribute =
    &server->attributes[index];
  if (!type_uuid16(attribute, HCI_GATT_SERVER_CCCD_UUID) ||
      attribute->value_length != 2)
    {
      return -ENOENT;
    }
  *mask = little16(attribute->value);
  return 0;
}

int hci_gatt_server_clear_indication(struct hci_gatt_server_s *server)
{
  int ret = access_ready(server);
  if (ret < 0)
    {
      return ret;
    }
  if (tx_active(server))
    {
      return -EBUSY;
    }
  server->indication_pending = false;
  server->indication_handle = 0;
  server->confirmation_received = false;
  return 0;
}

int hci_gatt_server_pump(struct hci_gatt_server_s *server,
                         unsigned int timeout_us)
{
  int ret = access_ready(server);
  if (ret < 0)
    {
      return ret;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  if (server->state != HCI_GATT_SERVER_SENDING)
    {
      return 0;
    }
  ret = hci_acl_tx_send_one(server->tx, timeout_us);
  if (ret <= 0)
    {
      return ret < 0 ? fail(server, ret) : 0;
    }
  bool sent;
  ret = hci_acl_tx_sent(server->tx, server->handle, &sent);
  if (ret < 0)
    {
      return fail(server, ret);
    }
  if (sent)
    {
      server->state = HCI_GATT_SERVER_WAITING;
    }
  return 1;
}

int hci_gatt_server_receive(
  struct hci_gatt_server_s *server, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received)
{
  int ready = access_ready(server);
  if (ready < 0)
    {
      return ready;
    }
  if (received == NULL || timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  if (server->state == HCI_GATT_SERVER_SENDING)
    {
      return -EBUSY;
    }
  if (server->pending_input && !tx_active(server))
    {
      server->pending_input = false;
      int ret = process_pdu(server, server->pending_pdu,
                            server->pending_length);
      *received = false;
      return ret < 0 ? fail(server, ret) : 0;
    }
  struct server_event_route_s route =
    {server, event_callback, event_argument};
  int ret = hci_acl_tx_receive(server->tx, timeout_us, server_event, &route,
                               server_acl, server, received);
  if (ret < 0 && ret != -ETIMEDOUT)
    {
      return fail(server, ret);
    }
  if (server->pending_input && !tx_active(server))
    {
      server->pending_input = false;
      ret = process_pdu(server, server->pending_pdu,
                        server->pending_length);
      if (ret < 0)
        {
          return fail(server, ret);
        }
    }
  return ret == -ETIMEDOUT ? -ETIMEDOUT : 0;
}

int hci_gatt_server_uninitialize(struct hci_gatt_server_s *server)
{
  int ret = access_ready(server);
  if (ret < 0)
    {
      return ret;
    }
  if (server->state != HCI_GATT_SERVER_WAITING || tx_active(server) ||
      server->pending_input || server->indication_pending)
    {
      return -EBUSY;
    }
  memset(server, 0, sizeof(*server));
  return 0;
}
