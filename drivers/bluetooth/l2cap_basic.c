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
