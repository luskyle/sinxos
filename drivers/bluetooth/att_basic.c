/****************************************************************************
 * drivers/bluetooth/att_basic.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "att_basic.h"

static bool wraps(const void *p, size_t size)
{
  return (uintptr_t)p > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static uint16_t little16(const uint8_t *value)
{
  return (uint16_t)value[0] | (uint16_t)((uint16_t)value[1] << 8);
}

static bool output_ready(uint8_t *output, size_t capacity,
                         size_t *output_length)
{
  return output != NULL && output_length != NULL && !wraps(output, capacity) &&
         !overlaps(output_length, sizeof(*output_length), output, capacity);
}

static int encode_value(uint8_t opcode, bool has_handle, uint16_t handle,
                        const uint8_t *value, size_t value_length,
                        uint8_t *output, size_t capacity,
                        size_t *output_length)
{
  size_t header = 1u + (has_handle ? 2u : 0u);
  if (!output_ready(output, capacity, output_length) ||
      value_length > ATT_MAX_PDU - header ||
      (value_length != 0 && value == NULL) ||
      (value != NULL && wraps(value, value_length)))
    {
      return -EINVAL;
    }
  size_t total = header + value_length;
  if (capacity < total)
    {
      return -ENOSPC;
    }
  if (value_length != 0)
    {
      memmove(output + header, value, value_length);
    }
  output[0] = opcode;
  if (has_handle)
    {
      output[1] = (uint8_t)handle;
      output[2] = (uint8_t)(handle >> 8);
    }
  *output_length = total;
  return 0;
}

static bool valid_range(uint16_t start_handle, uint16_t end_handle)
{
  return start_handle != 0 && start_handle <= end_handle;
}

static int encode_prefix_blob(uint8_t opcode, const uint8_t *prefix,
                              size_t prefix_length, const uint8_t *value,
                              size_t value_length, uint8_t *output,
                              size_t capacity, size_t *output_length)
{
  size_t header = 1u + prefix_length;
  if (!output_ready(output, capacity, output_length) ||
      (prefix_length != 0 && prefix == NULL) ||
      prefix_length > ATT_MAX_PDU ||
      value_length > ATT_MAX_PDU - header ||
      (value_length != 0 && value == NULL) ||
      (value != NULL && wraps(value, value_length)))
    {
      return -EINVAL;
    }
  size_t total = header + value_length;
  if (capacity < total)
    {
      return -ENOSPC;
    }
  if (value_length != 0)
    {
      memmove(output + header, value, value_length);
    }
  output[0] = opcode;
  if (prefix_length != 0)
    {
      memcpy(output + 1, prefix, prefix_length);
    }
  *output_length = total;
  return 0;
}

int att_parse(const uint8_t *bytes, size_t length, struct att_pdu_s *pdu)
{
  if (bytes == NULL || pdu == NULL || wraps(bytes, length) ||
      overlaps(pdu, sizeof(*pdu), bytes, length))
    {
      return -EINVAL;
    }
  if (length == 0 || length > ATT_MAX_PDU)
    {
      return -EPROTO;
    }
  pdu->opcode = bytes[0];
  pdu->parameters = bytes + 1;
  pdu->length = (uint16_t)(length - 1);
  return 0;
}

int att_decode_error_response(const struct att_pdu_s *pdu,
                              struct att_error_response_s *response)
{
  if (pdu == NULL || response == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_ERROR_RESPONSE)
    {
      return -ENOMSG;
    }
  if (pdu->length != 4)
    {
      return -EPROTO;
    }
  struct att_error_response_s parsed =
    {pdu->parameters[0], little16(pdu->parameters + 1),
     pdu->parameters[3]};
  *response = parsed;
  return 0;
}

int att_decode_exchange_mtu(const struct att_pdu_s *pdu, uint8_t opcode,
                            uint16_t *mtu)
{
  if (pdu == NULL || mtu == NULL)
    {
      return -EINVAL;
    }
  if ((opcode != ATT_OP_EXCHANGE_MTU_REQUEST &&
       opcode != ATT_OP_EXCHANGE_MTU_RESPONSE) || pdu->opcode != opcode)
    {
      return -ENOMSG;
    }
  if (pdu->length != 2)
    {
      return -EPROTO;
    }
  uint16_t parsed = little16(pdu->parameters);
  if (parsed < ATT_MIN_MTU)
    {
      return -EPROTO;
    }
  *mtu = parsed;
  return 0;
}

int att_decode_read_request(const struct att_pdu_s *pdu, uint16_t *handle)
{
  if (pdu == NULL || handle == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_READ_REQUEST)
    {
      return -ENOMSG;
    }
  if (pdu->length != 2)
    {
      return -EPROTO;
    }
  *handle = little16(pdu->parameters);
  return 0;
}

int att_decode_find_information_request(
  const struct att_pdu_s *pdu, uint16_t *start_handle,
  uint16_t *end_handle)
{
  if (pdu == NULL || start_handle == NULL || end_handle == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_FIND_INFORMATION_REQUEST)
    {
      return -ENOMSG;
    }
  if (pdu->length != 4)
    {
      return -EPROTO;
    }
  uint16_t start = little16(pdu->parameters);
  uint16_t end = little16(pdu->parameters + 2);
  if (!valid_range(start, end))
    {
      return -EPROTO;
    }
  *start_handle = start;
  *end_handle = end;
  return 0;
}

int att_decode_read_blob_request(const struct att_pdu_s *pdu,
                                 struct att_read_blob_request_s *request)
{
  if (pdu == NULL || request == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_READ_BLOB_REQUEST)
    {
      return -ENOMSG;
    }
  if (pdu->length != 4)
    {
      return -EPROTO;
    }
  struct att_read_blob_request_s parsed =
    {little16(pdu->parameters), little16(pdu->parameters + 2)};
  *request = parsed;
  return 0;
}

int att_decode_read_response(const struct att_pdu_s *pdu,
                             struct att_handle_value_s *response)
{
  if (pdu == NULL || response == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_READ_RESPONSE &&
      pdu->opcode != ATT_OP_READ_BLOB_RESPONSE)
    {
      return -ENOMSG;
    }
  struct att_handle_value_s parsed = {0, pdu->parameters, pdu->length};
  *response = parsed;
  return 0;
}

static int decode_handle_value(const struct att_pdu_s *pdu, uint8_t opcode,
                               struct att_handle_value_s *value)
{
  if (pdu == NULL || value == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != opcode)
    {
      return -ENOMSG;
    }
  if (pdu->length < 2)
    {
      return -EPROTO;
    }
  struct att_handle_value_s parsed =
    {little16(pdu->parameters), pdu->parameters + 2,
     (uint16_t)(pdu->length - 2u)};
  *value = parsed;
  return 0;
}

int att_decode_write(const struct att_pdu_s *pdu, uint8_t opcode,
                     struct att_handle_value_s *write)
{
  if (opcode != ATT_OP_WRITE_REQUEST && opcode != ATT_OP_WRITE_COMMAND)
    {
      return -EINVAL;
    }
  return decode_handle_value(pdu, opcode, write);
}

int att_decode_notification(const struct att_pdu_s *pdu, uint8_t opcode,
                            struct att_handle_value_s *notification)
{
  if (opcode != ATT_OP_NOTIFICATION && opcode != ATT_OP_INDICATION)
    {
      return -EINVAL;
    }
  return decode_handle_value(pdu, opcode, notification);
}

int att_decode_write_response(const struct att_pdu_s *pdu)
{
  if (pdu == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_WRITE_RESPONSE)
    {
      return -ENOMSG;
    }
  return pdu->length == 0 ? 0 : -EPROTO;
}

int att_decode_confirmation(const struct att_pdu_s *pdu)
{
  if (pdu == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_CONFIRMATION)
    {
      return -ENOMSG;
    }
  return pdu->length == 0 ? 0 : -EPROTO;
}

int att_decode_prepare_write(const struct att_pdu_s *pdu, uint8_t opcode,
                             struct att_prepare_write_s *prepare)
{
  if (opcode != ATT_OP_PREPARE_WRITE_REQUEST &&
      opcode != ATT_OP_PREPARE_WRITE_RESPONSE)
    {
      return -EINVAL;
    }
  if (pdu == NULL || prepare == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != opcode)
    {
      return -ENOMSG;
    }
  if (pdu->length < 4)
    {
      return -EPROTO;
    }
  struct att_prepare_write_s parsed =
    {little16(pdu->parameters), little16(pdu->parameters + 2),
     pdu->parameters + 4, (uint16_t)(pdu->length - 4u)};
  *prepare = parsed;
  return 0;
}

int att_decode_execute_write_request(const struct att_pdu_s *pdu,
                                     uint8_t *flags)
{
  if (pdu == NULL || flags == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_EXECUTE_WRITE_REQUEST)
    {
      return -ENOMSG;
    }
  if (pdu->length != 1 || pdu->parameters[0] > 1u)
    {
      return -EPROTO;
    }
  *flags = pdu->parameters[0];
  return 0;
}

int att_decode_execute_write_response(const struct att_pdu_s *pdu)
{
  if (pdu == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_EXECUTE_WRITE_RESPONSE)
    {
      return -ENOMSG;
    }
  return pdu->length == 0 ? 0 : -EPROTO;
}

int att_decode_find_information_response(
  const struct att_pdu_s *pdu, struct att_find_information_response_s *response)
{
  if (pdu == NULL || response == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_FIND_INFORMATION_RESPONSE)
    {
      return -ENOMSG;
    }
  if (pdu->length < 2)
    {
      return -EPROTO;
    }
  uint8_t format = pdu->parameters[0];
  uint16_t entry_size = format == 1 ? 4u : format == 2 ? 18u : 0u;
  uint16_t bytes = (uint16_t)(pdu->length - 1u);
  if (entry_size == 0 || bytes < entry_size || bytes % entry_size != 0)
    {
      return -EPROTO;
    }
  struct att_find_information_response_s parsed =
    {format, entry_size, (uint16_t)(bytes / entry_size), pdu->parameters + 1};
  *response = parsed;
  return 0;
}

int att_decode_find_by_type_value_request(
  const struct att_pdu_s *pdu,
  struct att_find_by_type_value_request_s *request)
{
  if (pdu == NULL || request == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_FIND_BY_TYPE_VALUE_REQUEST)
    {
      return -ENOMSG;
    }
  if (pdu->length < 6)
    {
      return -EPROTO;
    }
  uint16_t start = little16(pdu->parameters);
  uint16_t end = little16(pdu->parameters + 2);
  if (!valid_range(start, end))
    {
      return -EPROTO;
    }
  struct att_find_by_type_value_request_s parsed =
    {start, end, little16(pdu->parameters + 4),
     pdu->parameters + 6, (uint16_t)(pdu->length - 6u)};
  *request = parsed;
  return 0;
}

int att_decode_find_by_type_value_response(
  const struct att_pdu_s *pdu, const uint8_t **pairs,
  uint16_t *pair_count)
{
  if (pdu == NULL || pairs == NULL || pair_count == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_FIND_BY_TYPE_VALUE_RESPONSE)
    {
      return -ENOMSG;
    }
  if (pdu->length < 4 || pdu->length % 4 != 0)
    {
      return -EPROTO;
    }
  *pairs = pdu->parameters;
  *pair_count = (uint16_t)(pdu->length / 4u);
  return 0;
}

int att_decode_read_by_type_request(
  const struct att_pdu_s *pdu, struct att_read_by_type_request_s *request)
{
  if (pdu == NULL || request == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_READ_BY_TYPE_REQUEST)
    {
      return -ENOMSG;
    }
  if (pdu->length != 6 && pdu->length != 20)
    {
      return -EPROTO;
    }
  uint16_t start = little16(pdu->parameters);
  uint16_t end = little16(pdu->parameters + 2);
  if (!valid_range(start, end))
    {
      return -EPROTO;
    }
  uint8_t uuid_length = pdu->length == 6 ? 2u : 16u;
  struct att_read_by_type_request_s parsed =
    {start, end, uuid_length, pdu->parameters + 4};
  *request = parsed;
  return 0;
}

int att_decode_read_by_type_response(
  const struct att_pdu_s *pdu, struct att_read_by_type_response_s *response)
{
  if (pdu == NULL || response == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_READ_BY_TYPE_RESPONSE)
    {
      return -ENOMSG;
    }
  if (pdu->length < 2)
    {
      return -EPROTO;
    }
  uint8_t entry_length = pdu->parameters[0];
  uint16_t bytes = (uint16_t)(pdu->length - 1u);
  if (entry_length == 0 || bytes % entry_length != 0)
    {
      return -EPROTO;
    }
  struct att_read_by_type_response_s parsed =
    {entry_length, (uint16_t)(bytes / entry_length), pdu->parameters + 1};
  *response = parsed;
  return 0;
}

int att_decode_read_by_group_type_request(
  const struct att_pdu_s *pdu, struct att_read_by_type_request_s *request)
{
  if (pdu == NULL || request == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_READ_BY_GROUP_TYPE_REQUEST)
    {
      return -ENOMSG;
    }
  if (pdu->length != 6 && pdu->length != 20)
    {
      return -EPROTO;
    }
  uint16_t start = little16(pdu->parameters);
  uint16_t end = little16(pdu->parameters + 2);
  if (!valid_range(start, end))
    {
      return -EPROTO;
    }
  struct att_read_by_type_request_s parsed =
    {start, end, pdu->length == 6 ? 2u : 16u, pdu->parameters + 4};
  *request = parsed;
  return 0;
}

int att_decode_read_by_group_type_response(
  const struct att_pdu_s *pdu, struct att_read_by_type_response_s *response)
{
  if (pdu == NULL || response == NULL)
    {
      return -EINVAL;
    }
  if (pdu->opcode != ATT_OP_READ_BY_GROUP_TYPE_RESPONSE)
    {
      return -ENOMSG;
    }
  if (pdu->length < 2)
    {
      return -EPROTO;
    }
  uint8_t entry_length = pdu->parameters[0];
  uint16_t bytes = (uint16_t)(pdu->length - 1u);
  if (entry_length < 2 || bytes % entry_length != 0)
    {
      return -EPROTO;
    }
  struct att_read_by_type_response_s parsed =
    {entry_length, (uint16_t)(bytes / entry_length), pdu->parameters + 1};
  *response = parsed;
  return 0;
}

int att_encode_error_response(uint8_t request_opcode, uint16_t handle,
                              uint8_t error_code, uint8_t *output,
                              size_t capacity, size_t *output_length)
{
  if (!output_ready(output, capacity, output_length))
    {
      return -EINVAL;
    }
  if (capacity < 5)
    {
      return -ENOSPC;
    }
  output[0] = ATT_OP_ERROR_RESPONSE;
  output[1] = request_opcode;
  output[2] = (uint8_t)handle;
  output[3] = (uint8_t)(handle >> 8);
  output[4] = error_code;
  *output_length = 5;
  return 0;
}

int att_encode_exchange_mtu(uint8_t opcode, uint16_t mtu, uint8_t *output,
                            size_t capacity, size_t *output_length)
{
  if ((opcode != ATT_OP_EXCHANGE_MTU_REQUEST &&
       opcode != ATT_OP_EXCHANGE_MTU_RESPONSE) || mtu < ATT_MIN_MTU)
    {
      return -EINVAL;
    }
  if (!output_ready(output, capacity, output_length))
    {
      return -EINVAL;
    }
  if (capacity < 3)
    {
      return -ENOSPC;
    }
  output[0] = opcode;
  output[1] = (uint8_t)mtu;
  output[2] = (uint8_t)(mtu >> 8);
  *output_length = 3;
  return 0;
}

int att_encode_read_request(uint16_t handle, uint8_t *output, size_t capacity,
                            size_t *output_length)
{
  if (!output_ready(output, capacity, output_length))
    {
      return -EINVAL;
    }
  if (capacity < 3)
    {
      return -ENOSPC;
    }
  output[0] = ATT_OP_READ_REQUEST;
  output[1] = (uint8_t)handle;
  output[2] = (uint8_t)(handle >> 8);
  *output_length = 3;
  return 0;
}

int att_encode_read_blob_request(uint16_t handle, uint16_t offset,
                                 uint8_t *output, size_t capacity,
                                 size_t *output_length)
{
  if (!output_ready(output, capacity, output_length))
    {
      return -EINVAL;
    }
  if (capacity < 5)
    {
      return -ENOSPC;
    }
  output[0] = ATT_OP_READ_BLOB_REQUEST;
  output[1] = (uint8_t)handle;
  output[2] = (uint8_t)(handle >> 8);
  output[3] = (uint8_t)offset;
  output[4] = (uint8_t)(offset >> 8);
  *output_length = 5;
  return 0;
}

int att_encode_read_response(const uint8_t *value, size_t value_length,
                             uint8_t *output, size_t capacity,
                             size_t *output_length)
{
  return encode_value(ATT_OP_READ_RESPONSE, false, 0, value, value_length,
                      output, capacity, output_length);
}

int att_encode_write(uint8_t opcode, uint16_t handle, const uint8_t *value,
                     size_t value_length, uint8_t *output, size_t capacity,
                     size_t *output_length)
{
  if (opcode != ATT_OP_WRITE_REQUEST && opcode != ATT_OP_WRITE_COMMAND)
    {
      return -EINVAL;
    }
  return encode_value(opcode, true, handle, value, value_length, output,
                      capacity, output_length);
}

int att_encode_write_response(uint8_t *output, size_t capacity,
                              size_t *output_length)
{
  if (!output_ready(output, capacity, output_length))
    {
      return -EINVAL;
    }
  if (capacity < 1)
    {
      return -ENOSPC;
    }
  output[0] = ATT_OP_WRITE_RESPONSE;
  *output_length = 1;
  return 0;
}

int att_encode_notification(uint8_t opcode, uint16_t handle,
                            const uint8_t *value, size_t value_length,
                            uint8_t *output, size_t capacity,
                            size_t *output_length)
{
  if (opcode != ATT_OP_NOTIFICATION && opcode != ATT_OP_INDICATION)
    {
      return -EINVAL;
    }
  return encode_value(opcode, true, handle, value, value_length, output,
                      capacity, output_length);
}

int att_encode_confirmation(uint8_t *output, size_t capacity,
                            size_t *output_length)
{
  if (!output_ready(output, capacity, output_length))
    {
      return -EINVAL;
    }
  if (capacity < 1)
    {
      return -ENOSPC;
    }
  output[0] = ATT_OP_CONFIRMATION;
  *output_length = 1;
  return 0;
}

int att_encode_prepare_write(uint8_t opcode, uint16_t handle,
                             uint16_t offset, const uint8_t *value,
                             size_t value_length, uint8_t *output,
                             size_t capacity, size_t *output_length)
{
  if (opcode != ATT_OP_PREPARE_WRITE_REQUEST &&
      opcode != ATT_OP_PREPARE_WRITE_RESPONSE)
    {
      return -EINVAL;
    }
  uint8_t prefix[4] =
    {(uint8_t)handle, (uint8_t)(handle >> 8),
     (uint8_t)offset, (uint8_t)(offset >> 8)};
  return encode_prefix_blob(opcode, prefix, sizeof(prefix), value,
                            value_length, output, capacity, output_length);
}

int att_encode_execute_write_request(uint8_t flags, uint8_t *output,
                                     size_t capacity, size_t *output_length)
{
  if (flags > 1u || !output_ready(output, capacity, output_length))
    {
      return -EINVAL;
    }
  if (capacity < 2)
    {
      return -ENOSPC;
    }
  output[0] = ATT_OP_EXECUTE_WRITE_REQUEST;
  output[1] = flags;
  *output_length = 2;
  return 0;
}

int att_encode_execute_write_response(uint8_t *output, size_t capacity,
                                      size_t *output_length)
{
  if (!output_ready(output, capacity, output_length))
    {
      return -EINVAL;
    }
  if (capacity < 1)
    {
      return -ENOSPC;
    }
  output[0] = ATT_OP_EXECUTE_WRITE_RESPONSE;
  *output_length = 1;
  return 0;
}

int att_encode_find_information_request(
  uint16_t start_handle, uint16_t end_handle, uint8_t *output,
  size_t capacity, size_t *output_length)
{
  if (!valid_range(start_handle, end_handle) ||
      !output_ready(output, capacity, output_length))
    {
      return -EINVAL;
    }
  if (capacity < 5)
    {
      return -ENOSPC;
    }
  output[0] = ATT_OP_FIND_INFORMATION_REQUEST;
  output[1] = (uint8_t)start_handle;
  output[2] = (uint8_t)(start_handle >> 8);
  output[3] = (uint8_t)end_handle;
  output[4] = (uint8_t)(end_handle >> 8);
  *output_length = 5;
  return 0;
}

int att_encode_find_information_response(
  uint8_t format, const uint8_t *entries, size_t entries_length,
  uint8_t *output, size_t capacity, size_t *output_length)
{
  size_t entry_size = format == 1 ? 4u : format == 2 ? 18u : 0u;
  if (entry_size == 0 || entries_length == 0 ||
      entries_length % entry_size != 0)
    {
      return -EINVAL;
    }
  return encode_prefix_blob(ATT_OP_FIND_INFORMATION_RESPONSE, &format, 1,
                            entries, entries_length, output, capacity,
                            output_length);
}

int att_encode_find_by_type_value_request(
  uint16_t start_handle, uint16_t end_handle, uint16_t attribute_type,
  const uint8_t *value, size_t value_length, uint8_t *output,
  size_t capacity, size_t *output_length)
{
  if (!valid_range(start_handle, end_handle))
    {
      return -EINVAL;
    }
  uint8_t prefix[6] =
    {(uint8_t)start_handle, (uint8_t)(start_handle >> 8),
     (uint8_t)end_handle, (uint8_t)(end_handle >> 8),
     (uint8_t)attribute_type, (uint8_t)(attribute_type >> 8)};
  return encode_prefix_blob(ATT_OP_FIND_BY_TYPE_VALUE_REQUEST, prefix,
                            sizeof(prefix), value, value_length, output,
                            capacity, output_length);
}

int att_encode_find_by_type_value_response(
  const uint8_t *pairs, size_t pairs_length, uint8_t *output,
  size_t capacity, size_t *output_length)
{
  if (pairs_length == 0 || pairs_length % 4 != 0)
    {
      return -EINVAL;
    }
  return encode_prefix_blob(ATT_OP_FIND_BY_TYPE_VALUE_RESPONSE, NULL, 0,
                            pairs, pairs_length, output, capacity,
                            output_length);
}

int att_encode_read_by_type_request(
  uint16_t start_handle, uint16_t end_handle, const uint8_t *uuid,
  size_t uuid_length, uint8_t *output, size_t capacity,
  size_t *output_length)
{
  if (!valid_range(start_handle, end_handle) ||
      (uuid_length != 2 && uuid_length != 16) || uuid == NULL)
    {
      return -EINVAL;
    }
  uint8_t prefix[20];
  prefix[0] = (uint8_t)start_handle;
  prefix[1] = (uint8_t)(start_handle >> 8);
  prefix[2] = (uint8_t)end_handle;
  prefix[3] = (uint8_t)(end_handle >> 8);
  memcpy(prefix + 4, uuid, uuid_length);
  return encode_prefix_blob(ATT_OP_READ_BY_TYPE_REQUEST, prefix,
                            4u + uuid_length, NULL, 0, output, capacity,
                            output_length);
}

int att_encode_read_by_type_response(
  uint8_t entry_length, const uint8_t *entries, size_t entries_length,
  uint8_t *output, size_t capacity, size_t *output_length)
{
  if (entry_length == 0 || entries_length == 0 ||
      entries_length % entry_length != 0)
    {
      return -EINVAL;
    }
  return encode_prefix_blob(ATT_OP_READ_BY_TYPE_RESPONSE, &entry_length, 1,
                            entries, entries_length, output, capacity,
                            output_length);
}

int att_encode_read_by_group_type_request(
  uint16_t start_handle, uint16_t end_handle, const uint8_t *uuid,
  size_t uuid_length, uint8_t *output, size_t capacity,
  size_t *output_length)
{
  if (!valid_range(start_handle, end_handle) ||
      (uuid_length != 2 && uuid_length != 16) || uuid == NULL)
    {
      return -EINVAL;
    }
  uint8_t prefix[20];
  prefix[0] = (uint8_t)start_handle;
  prefix[1] = (uint8_t)(start_handle >> 8);
  prefix[2] = (uint8_t)end_handle;
  prefix[3] = (uint8_t)(end_handle >> 8);
  memcpy(prefix + 4, uuid, uuid_length);
  return encode_prefix_blob(ATT_OP_READ_BY_GROUP_TYPE_REQUEST, prefix,
                            4u + uuid_length, NULL, 0, output, capacity,
                            output_length);
}

int att_encode_read_by_group_type_response(
  uint8_t entry_length, const uint8_t *entries, size_t entries_length,
  uint8_t *output, size_t capacity, size_t *output_length)
{
  if (entry_length < 2 || entries_length == 0 ||
      entries_length % entry_length != 0)
    {
      return -EINVAL;
    }
  return encode_prefix_blob(ATT_OP_READ_BY_GROUP_TYPE_RESPONSE,
                            &entry_length, 1, entries, entries_length,
                            output, capacity, output_length);
}
