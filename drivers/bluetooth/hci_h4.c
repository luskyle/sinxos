/****************************************************************************
 * drivers/bluetooth/hci_h4.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_h4.h"

static bool wraps(const void *p, size_t size)
{
  return (uintptr_t)p > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

int hci_h4_encode_command(uint16_t opcode, const uint8_t *parameters,
                          size_t parameter_length, uint8_t *packet,
                          size_t capacity, size_t *packet_length)
{
  if (packet_length == NULL || packet == NULL ||
      parameter_length > HCI_H4_MAX_PARAMETERS ||
      (parameter_length != 0 && parameters == NULL) ||
      wraps(packet, capacity) ||
      overlaps(packet_length, sizeof(*packet_length), packet, capacity) ||
      (parameters != NULL && wraps(parameters, parameter_length)))
    {
      return -EINVAL;
    }
  if (capacity < HCI_H4_COMMAND_HEADER_SIZE + parameter_length)
    {
      return -ENOSPC;
    }

  uint8_t copy[HCI_H4_MAX_PARAMETERS];
  if (parameter_length != 0)
    {
      memcpy(copy, parameters, parameter_length);
    }
  packet[0] = HCI_H4_COMMAND_PACKET;
  packet[1] = (uint8_t)(opcode & 0xffu);
  packet[2] = (uint8_t)(opcode >> 8);
  packet[3] = (uint8_t)parameter_length;
  if (parameter_length != 0)
    {
      memcpy(packet + HCI_H4_COMMAND_HEADER_SIZE, copy, parameter_length);
    }
  *packet_length = HCI_H4_COMMAND_HEADER_SIZE + parameter_length;
  return 0;
}

void hci_h4_event_begin(struct hci_h4_event_parser_s *parser)
{
  if (parser != NULL)
    {
      memset(parser, 0, sizeof(*parser));
    }
}

int hci_h4_event_feed(struct hci_h4_event_parser_s *parser, uint8_t byte)
{
  if (parser == NULL || parser->state > 4u)
    {
      return -EINVAL;
    }
  switch (parser->state)
    {
      case 0:
        if (byte != HCI_H4_EVENT_PACKET)
          {
            memset(parser, 0, sizeof(*parser));
            return -EPROTO;
          }
        parser->state = 1;
        return 0;
      case 1:
        parser->packet.event = byte;
        parser->state = 2;
        return 0;
      case 2:
        parser->packet.length = byte;
        parser->filled = 0;
        parser->state = byte == 0 ? 3 : 4;
        return byte == 0 ? 1 : 0;
      case 3:
        return -EINVAL;
      case 4:
        parser->packet.payload[parser->filled++] = byte;
        if (parser->filled == parser->packet.length)
          {
            parser->state = 3;
            return 1;
          }
        return 0;
      default:
        return -EINVAL;
    }
}

static int result_base(const struct hci_h4_event_packet_s *packet,
                       uint8_t event, size_t minimum_length,
                       uint16_t opcode, struct hci_h4_command_result_s *result)
{
  if (packet == NULL || result == NULL)
    {
      return -EINVAL;
    }
  if (packet->event != event)
    {
      return -ENOMSG;
    }
  if (packet->length < minimum_length)
    {
      return -EINVAL;
    }
  uint16_t actual = event == HCI_EVENT_COMMAND_COMPLETE ?
    ((uint16_t)packet->payload[1] |
     (uint16_t)((uint16_t)packet->payload[2] << 8)) :
    ((uint16_t)packet->payload[2] |
     (uint16_t)((uint16_t)packet->payload[3] << 8));
  if (actual != opcode)
    {
      return -EAGAIN;
    }
  struct hci_h4_command_result_s value;
  memset(&value, 0, sizeof(value));
  value.opcode = actual;
  if (event == HCI_EVENT_COMMAND_COMPLETE)
    {
      value.num_hci_command_packets = packet->payload[0];
      value.status = packet->payload[3];
      value.return_parameters = packet->payload + 4;
      value.return_parameters_length = packet->length - 4u;
    }
  else
    {
      value.status = packet->payload[0];
      value.num_hci_command_packets = packet->payload[1];
    }
  *result = value;
  return 0;
}

int hci_h4_decode_command_complete(
  const struct hci_h4_event_packet_s *packet, uint16_t opcode,
  struct hci_h4_command_result_s *result)
{
  return result_base(packet, HCI_EVENT_COMMAND_COMPLETE, 4u, opcode, result);
}

int hci_h4_decode_command_status(
  const struct hci_h4_event_packet_s *packet, uint16_t opcode,
  struct hci_h4_command_result_s *result)
{
  if (packet == NULL || result == NULL)
    {
      return -EINVAL;
    }
  if (packet->event != HCI_EVENT_COMMAND_STATUS)
    {
      return -ENOMSG;
    }
  if (packet->length != 4u)
    {
      return -EINVAL;
    }
  return result_base(packet, HCI_EVENT_COMMAND_STATUS, 4u, opcode, result);
}

int hci_h4_encode_acl(uint16_t handle, uint8_t pb, uint8_t bc,
                      const uint8_t *payload, size_t payload_length,
                      uint8_t *packet, size_t capacity,
                      size_t *packet_length)
{
  if (packet_length == NULL || packet == NULL ||
      handle > HCI_H4_ACL_HANDLE_MASK || pb > 3u || bc > 3u ||
      payload_length > HCI_H4_ACL_MAX_PAYLOAD ||
      (payload_length != 0 && payload == NULL) || wraps(packet, capacity) ||
      overlaps(packet_length, sizeof(*packet_length), packet, capacity) ||
      (payload != NULL && wraps(payload, payload_length)))
    {
      return -EINVAL;
    }
  if (capacity < HCI_H4_ACL_HEADER_SIZE + payload_length)
    {
      return -ENOSPC;
    }
  if (payload_length != 0)
    {
      memmove(packet + HCI_H4_ACL_HEADER_SIZE, payload, payload_length);
    }
  uint16_t header = (uint16_t)(handle | ((uint16_t)pb << 12) |
                               ((uint16_t)bc << 14));
  packet[0] = HCI_H4_ACL_PACKET;
  packet[1] = (uint8_t)(header & 0xffu);
  packet[2] = (uint8_t)(header >> 8);
  packet[3] = (uint8_t)(payload_length & 0xffu);
  packet[4] = (uint8_t)(payload_length >> 8);
  *packet_length = HCI_H4_ACL_HEADER_SIZE + payload_length;
  return 0;
}

void hci_h4_acl_begin(struct hci_h4_acl_parser_s *parser)
{
  if (parser != NULL)
    {
      memset(parser, 0, sizeof(*parser));
    }
}

int hci_h4_acl_feed(struct hci_h4_acl_parser_s *parser, uint8_t byte)
{
  if (parser == NULL || parser->state > 5u)
    {
      return -EINVAL;
    }
  if (parser->state == 0)
    {
      if (byte != HCI_H4_ACL_PACKET)
        {
          memset(parser, 0, sizeof(*parser));
          return -EPROTO;
        }
      parser->state = 1;
      return 0;
    }
  if (parser->state <= 4)
    {
      parser->header[parser->header_filled++] = byte;
      if (parser->header_filled != 4u)
        {
          return 0;
        }
      uint16_t header = (uint16_t)parser->header[0] |
                        (uint16_t)((uint16_t)parser->header[1] << 8);
      uint16_t length = (uint16_t)parser->header[2] |
                        (uint16_t)((uint16_t)parser->header[3] << 8);
      if (length > HCI_H4_ACL_MAX_PAYLOAD)
        {
          memset(parser, 0, sizeof(*parser));
          return -ENOSPC;
        }
      parser->packet.handle = header & HCI_H4_ACL_HANDLE_MASK;
      parser->packet.pb = (uint8_t)((header >> 12) & 3u);
      parser->packet.bc = (uint8_t)((header >> 14) & 3u);
      parser->packet.length = length;
      if (length == 0)
        {
          parser->state = 5;
          return 1;
        }
      parser->state = 5;
      return 0;
    }
  if (parser->filled == parser->packet.length)
    {
      return -EINVAL;
    }
  parser->packet.payload[parser->filled++] = byte;
  if (parser->filled == parser->packet.length)
    {
      return 1;
    }
  return 0;
}
