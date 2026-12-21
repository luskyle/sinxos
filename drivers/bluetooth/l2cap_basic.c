/****************************************************************************
 * drivers/bluetooth/l2cap_basic.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "l2cap_basic.h"

static uint16_t little16(const uint8_t *value)
{
  return (uint16_t)value[0] | (uint16_t)((uint16_t)value[1] << 8);
}

static void put16(uint8_t *value, uint16_t data)
{
  value[0] = (uint8_t)(data & 0xffu);
  value[1] = (uint8_t)(data >> 8);
}

static bool wraps(const void *p, size_t size)
{
  return (uintptr_t)p > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

int l2cap_frame_from_acl(const struct hci_acl_reassembly_result_s *acl,
                         struct l2cap_basic_frame_s *frame)
{
  if (acl == NULL || frame == NULL ||
      acl->pdu_length != (uint32_t)acl->payload_length + 4u ||
      (acl->payload_length != 0 && acl->payload == NULL))
    {
      return -EINVAL;
    }
  struct l2cap_basic_frame_s value =
    {.cid = acl->connection_channel,.payload = acl->payload,
     .payload_length = acl->payload_length};
  *frame = value;
  return 0;
}

int l2cap_signaling_begin(struct l2cap_signaling_parser_s *parser,
                          const struct l2cap_basic_frame_s *frame)
{
  if (parser == NULL || frame == NULL ||
      (frame->payload_length != 0 && frame->payload == NULL))
    {
      return -EINVAL;
    }
  if (frame->cid != L2CAP_CID_SIGNALING)
    {
      return -EPROTONOSUPPORT;
    }
  parser->payload = frame->payload;
  parser->length = frame->payload_length;
  parser->offset = 0;
  return 0;
}

int l2cap_signaling_next(struct l2cap_signaling_parser_s *parser,
                         struct l2cap_signaling_command_s *command)
{
  if (parser == NULL || command == NULL ||
      (parser->length != 0 && parser->payload == NULL) ||
      parser->offset > parser->length)
    {
      return -EINVAL;
    }
  if (parser->offset == parser->length)
    {
      return 0;
    }
  if ((uint32_t)parser->offset + L2CAP_SIGNALING_HEADER_SIZE > parser->length)
    {
      return -EPROTO;
    }
  const uint8_t *entry = parser->payload + parser->offset;
  uint16_t length = little16(entry + 2);
  uint32_t end = (uint32_t)parser->offset + 4u + length;
  if (end > parser->length)
    {
      return -EPROTO;
    }
  struct l2cap_signaling_command_s value =
    {.code = entry[0],.identifier = entry[1],
     .data = entry + L2CAP_SIGNALING_HEADER_SIZE,.length = length};
  parser->offset = (uint16_t)end;
  *command = value;
  return 1;
}

int l2cap_decode_connection_request(
  const struct l2cap_signaling_command_s *command,
  struct l2cap_connection_request_s *request)
{
  if (command == NULL || request == NULL || command->data == NULL)
    {
      return -EINVAL;
    }
  if (command->code != L2CAP_SIGNALING_CONNECTION_REQUEST)
    {
      return -ENOMSG;
    }
  if (command->length != 4u)
    {
      return -EPROTO;
    }
  request->psm = little16(command->data);
  request->source_cid = little16(command->data + 2);
  return 0;
}

int l2cap_decode_connection_response(
  const struct l2cap_signaling_command_s *command,
  struct l2cap_connection_response_s *response)
{
  if (command == NULL || response == NULL || command->data == NULL)
    {
      return -EINVAL;
    }
  if (command->code != L2CAP_SIGNALING_CONNECTION_RESPONSE)
    {
      return -ENOMSG;
    }
  if (command->length != 8u)
    {
      return -EPROTO;
    }
  struct l2cap_connection_response_s value =
    {.destination_cid = little16(command->data),
     .source_cid = little16(command->data + 2),
     .result = little16(command->data + 4),
     .status = little16(command->data + 6)};
  *response = value;
  return 0;
}

int l2cap_decode_configure_request(
  const struct l2cap_signaling_command_s *command,
  struct l2cap_configure_request_s *request)
{
  if (command == NULL || request == NULL || command->data == NULL)
    {
      return -EINVAL;
    }
  if (command->code != L2CAP_SIGNALING_CONFIGURE_REQUEST)
    {
      return -ENOMSG;
    }
  if (command->length < 4u)
    {
      return -EPROTO;
    }
  struct l2cap_configure_request_s value =
    {.destination_cid = little16(command->data),
     .flags = little16(command->data + 2),
     .options = command->data + 4,
     .options_length = (uint16_t)(command->length - 4u)};
  *request = value;
  return 0;
}

int l2cap_decode_configure_response(
  const struct l2cap_signaling_command_s *command,
  struct l2cap_configure_response_s *response)
{
  if (command == NULL || response == NULL || command->data == NULL)
    {
      return -EINVAL;
    }
  if (command->code != L2CAP_SIGNALING_CONFIGURE_RESPONSE)
    {
      return -ENOMSG;
    }
  if (command->length < 6u)
    {
      return -EPROTO;
    }
  struct l2cap_configure_response_s value =
    {.source_cid = little16(command->data),
     .flags = little16(command->data + 2),
     .result = little16(command->data + 4),
     .options = command->data + 6,
     .options_length = (uint16_t)(command->length - 6u)};
  *response = value;
  return 0;
}

int l2cap_decode_disconnection(
  const struct l2cap_signaling_command_s *command, uint8_t expected_code,
  struct l2cap_disconnection_s *disconnection)
{
  if (command == NULL || disconnection == NULL || command->data == NULL ||
      (expected_code != L2CAP_SIGNALING_DISCONNECTION_REQUEST &&
       expected_code != L2CAP_SIGNALING_DISCONNECTION_RESPONSE))
    {
      return -EINVAL;
    }
  if (command->code != expected_code)
    {
      return -ENOMSG;
    }
  if (command->length != 4u)
    {
      return -EPROTO;
    }
  struct l2cap_disconnection_s value =
    {.destination_cid = little16(command->data),
     .source_cid = little16(command->data + 2)};
  *disconnection = value;
  return 0;
}

int l2cap_basic_encode(uint16_t cid, const uint8_t *payload,
                       size_t payload_length, uint8_t *output,
                       size_t capacity, size_t *output_length)
{
  if (output == NULL || output_length == NULL ||
      payload_length > UINT16_MAX ||
      (payload_length != 0 && payload == NULL) || wraps(output, capacity) ||
      overlaps(output_length, sizeof(*output_length), output, capacity) ||
      (payload != NULL && wraps(payload, payload_length)))
    {
      return -EINVAL;
    }
  if (capacity < L2CAP_BASIC_HEADER_SIZE + payload_length)
    {
      return -ENOSPC;
    }
  if (payload_length != 0)
    {
      memmove(output + L2CAP_BASIC_HEADER_SIZE, payload, payload_length);
    }
  put16(output, (uint16_t)payload_length);
  put16(output + 2, cid);
  *output_length = L2CAP_BASIC_HEADER_SIZE + payload_length;
  return 0;
}

static int prepare_signaling(uint8_t *output, size_t capacity,
                             size_t *output_length, size_t data_length)
{
  if (output == NULL || output_length == NULL ||
      data_length > UINT16_MAX - L2CAP_SIGNALING_HEADER_SIZE ||
      wraps(output, capacity) ||
      overlaps(output_length, sizeof(*output_length), output, capacity))
    {
      return -EINVAL;
    }
  if (capacity < L2CAP_SIGNALING_HEADER_SIZE + data_length)
    {
      return -ENOSPC;
    }
  return 0;
}

static void write_signaling(uint8_t *output, uint8_t code,
                            uint8_t identifier, size_t data_length)
{
  output[0] = code;
  output[1] = identifier;
  put16(output + 2, (uint16_t)data_length);
}

int l2cap_signaling_encode(uint8_t code, uint8_t identifier,
                           const uint8_t *data, size_t data_length,
                           uint8_t *output, size_t capacity,
                           size_t *output_length)
{
  if (data_length > UINT16_MAX - L2CAP_SIGNALING_HEADER_SIZE ||
      (data_length != 0 && data == NULL))
    {
      return -EINVAL;
    }
  if (data != NULL && wraps(data, data_length))
    {
      return -EINVAL;
    }
  int ret = prepare_signaling(output, capacity, output_length, data_length);
  if (ret < 0)
    {
      return ret;
    }
  if (data_length != 0)
    {
      memmove(output + L2CAP_SIGNALING_HEADER_SIZE, data, data_length);
    }
  write_signaling(output, code, identifier, data_length);
  *output_length = L2CAP_SIGNALING_HEADER_SIZE + data_length;
  return 0;
}

int l2cap_encode_connection_request(
  uint8_t identifier, uint16_t psm, uint16_t source_cid,
  uint8_t *output, size_t capacity, size_t *output_length)
{
  uint8_t data[4];
  put16(data, psm);
  put16(data + 2, source_cid);
  return l2cap_signaling_encode(L2CAP_SIGNALING_CONNECTION_REQUEST,
                                identifier, data, sizeof(data), output,
                                capacity, output_length);
}

int l2cap_encode_connection_response(
  uint8_t identifier, uint16_t destination_cid, uint16_t source_cid,
  uint16_t result, uint16_t status, uint8_t *output, size_t capacity,
  size_t *output_length)
{
  uint8_t data[8];
  put16(data, destination_cid);
  put16(data + 2, source_cid);
  put16(data + 4, result);
  put16(data + 6, status);
  return l2cap_signaling_encode(L2CAP_SIGNALING_CONNECTION_RESPONSE,
                                identifier, data, sizeof(data), output,
                                capacity, output_length);
}

int l2cap_encode_configure_request(
  uint8_t identifier, uint16_t destination_cid, uint16_t flags,
  const uint8_t *options, size_t options_length, uint8_t *output,
  size_t capacity, size_t *output_length)
{
  if (options_length > UINT16_MAX - 4u ||
      (options_length != 0 &&
       (options == NULL || wraps(options, options_length))))
    {
      return -EINVAL;
    }
  size_t data_length = 4u + options_length;
  int ret = prepare_signaling(output, capacity, output_length, data_length);
  if (ret < 0)
    {
      return ret;
    }
  if (options_length != 0)
    {
      memmove(output + L2CAP_SIGNALING_HEADER_SIZE + 4u, options,
              options_length);
    }
  put16(output + L2CAP_SIGNALING_HEADER_SIZE, destination_cid);
  put16(output + L2CAP_SIGNALING_HEADER_SIZE + 2, flags);
  write_signaling(output, L2CAP_SIGNALING_CONFIGURE_REQUEST,
                  identifier, data_length);
  *output_length = L2CAP_SIGNALING_HEADER_SIZE + data_length;
  return 0;
}

int l2cap_encode_configure_response(
  uint8_t identifier, uint16_t source_cid, uint16_t flags, uint16_t result,
  const uint8_t *options, size_t options_length, uint8_t *output,
  size_t capacity, size_t *output_length)
{
  if (options_length > UINT16_MAX - 6u ||
      (options_length != 0 &&
       (options == NULL || wraps(options, options_length))))
    {
      return -EINVAL;
    }
  size_t data_length = 6u + options_length;
  int ret = prepare_signaling(output, capacity, output_length, data_length);
  if (ret < 0)
    {
      return ret;
    }
  if (options_length != 0)
    {
      memmove(output + L2CAP_SIGNALING_HEADER_SIZE + 6u, options,
              options_length);
    }
  put16(output + L2CAP_SIGNALING_HEADER_SIZE, source_cid);
  put16(output + L2CAP_SIGNALING_HEADER_SIZE + 2, flags);
  put16(output + L2CAP_SIGNALING_HEADER_SIZE + 4, result);
  write_signaling(output, L2CAP_SIGNALING_CONFIGURE_RESPONSE,
                  identifier, data_length);
  *output_length = L2CAP_SIGNALING_HEADER_SIZE + data_length;
  return 0;
}

int l2cap_encode_disconnection(
  uint8_t code, uint8_t identifier, uint16_t destination_cid,
  uint16_t source_cid, uint8_t *output, size_t capacity,
  size_t *output_length)
{
  if (code != L2CAP_SIGNALING_DISCONNECTION_REQUEST &&
      code != L2CAP_SIGNALING_DISCONNECTION_RESPONSE)
    {
      return -EINVAL;
    }
  uint8_t data[4];
  put16(data, destination_cid);
  put16(data + 2, source_cid);
  return l2cap_signaling_encode(code, identifier, data, sizeof(data),
                                output, capacity, output_length);
}
