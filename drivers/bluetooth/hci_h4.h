/****************************************************************************
 * drivers/bluetooth/hci_h4.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define HCI_H4_COMMAND_PACKET 0x01u
#define HCI_H4_ACL_PACKET 0x02u
#define HCI_H4_EVENT_PACKET 0x04u
#define HCI_H4_COMMAND_HEADER_SIZE 4u
#define HCI_H4_EVENT_HEADER_SIZE 3u
#define HCI_H4_ACL_HEADER_SIZE 5u
#define HCI_H4_MAX_PARAMETERS 255u
#define HCI_H4_ACL_MAX_PAYLOAD 1021u
#define HCI_H4_ACL_HANDLE_MASK 0x0fffu
#define HCI_ACL_PB_FIRST 0u
#define HCI_ACL_PB_CONTINUATION 1u
#define HCI_ACL_PB_FIRST_FLUSHABLE 2u
#define HCI_ACL_PB_COMPLETE 3u

#define HCI_EVENT_COMMAND_COMPLETE 0x0eu
#define HCI_EVENT_COMMAND_STATUS 0x0fu

struct hci_h4_event_packet_s
{
  uint8_t event;
  uint8_t length;
  uint8_t payload[HCI_H4_MAX_PARAMETERS];
};

struct hci_h4_event_parser_s
{
  struct hci_h4_event_packet_s packet;
  uint8_t state;
  uint8_t filled;
};

struct hci_h4_acl_packet_s
{
  uint16_t handle;
  uint8_t pb;
  uint8_t bc;
  uint16_t length;
  uint8_t payload[HCI_H4_ACL_MAX_PAYLOAD];
};

struct hci_h4_acl_parser_s
{
  struct hci_h4_acl_packet_s packet;
  uint8_t header[4];
  uint8_t state;
  uint8_t header_filled;
  uint16_t filled;
};

struct hci_h4_command_result_s
{
  uint16_t opcode;
  uint8_t num_hci_command_packets;
  uint8_t status;
  const uint8_t *return_parameters;
  size_t return_parameters_length;
};

/* Encode HCI Command H4: indicator, 16-bit little-endian opcode, u8
 * parameter length and payload. The output length is 4+parameter_length.
 * All input is validated before output changes; overlapping input/output is
 * supported through a bounded temporary parameter buffer.
 */
int hci_h4_encode_command(uint16_t opcode, const uint8_t *parameters,
                          size_t parameter_length, uint8_t *packet,
                          size_t capacity, size_t *packet_length);

/* Event-only byte-stream parser. begin discards any prior partial packet;
 * feed consumes exactly one byte and returns 1 only after the declared event
 * payload is complete. An unexpected packet indicator resets the parser and
 * returns -EPROTO. No bytes are copied into the payload beyond its declared
 * u8 length; a completed packet requires begin before another feed.
 */
void hci_h4_event_begin(struct hci_h4_event_parser_s *parser);
int hci_h4_event_feed(struct hci_h4_event_parser_s *parser, uint8_t byte);

/* Decode a complete HCI Command Complete event for the exact opcode.
 * A different opcode returns -EAGAIN without publishing result. The returned
 * parameter pointer aliases parser->packet and excludes the leading status.
 */
int hci_h4_decode_command_complete(
  const struct hci_h4_event_packet_s *packet, uint16_t opcode,
  struct hci_h4_command_result_s *result);

/* Decode the fixed four-byte Command Status payload for the exact opcode.
 * A nonzero command status is published for caller policy and is not turned
 * into a transport error here.
 */
int hci_h4_decode_command_status(
  const struct hci_h4_event_packet_s *packet, uint16_t opcode,
  struct hci_h4_command_result_s *result);

/* Encode HCI ACL H4: indicator 0x02, handle|pb<<12|bc<<14, payload length
 * little endian and payload. Handle is 0..0x0fff, PB/BC 0..3 and payload
 * 0..1021 bytes. Output length is 5+payload_length; failures do not modify it.
 */
int hci_h4_encode_acl(uint16_t handle, uint8_t pb, uint8_t bc,
                      const uint8_t *payload, size_t payload_length,
                      uint8_t *packet, size_t capacity,
                      size_t *packet_length);

/* ACL-only streaming parser with the same one-byte/reset/completion rules as
 * the Event parser. Oversized declared length fails with -ENOSPC. */
void hci_h4_acl_begin(struct hci_h4_acl_parser_s *parser);
int hci_h4_acl_feed(struct hci_h4_acl_parser_s *parser, uint8_t byte);
