/****************************************************************************
 * drivers/bluetooth/l2cap_basic.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_acl_reassembly.h"

#define L2CAP_BASIC_HEADER_SIZE 4u
#define L2CAP_CID_SIGNALING 0x0001u
#define L2CAP_SIGNALING_HEADER_SIZE 4u

#define L2CAP_SIGNALING_COMMAND_REJECT 0x01u
#define L2CAP_SIGNALING_CONNECTION_REQUEST 0x02u
#define L2CAP_SIGNALING_CONNECTION_RESPONSE 0x03u
#define L2CAP_SIGNALING_CONFIGURE_REQUEST 0x04u
#define L2CAP_SIGNALING_CONFIGURE_RESPONSE 0x05u
#define L2CAP_SIGNALING_DISCONNECTION_REQUEST 0x06u
#define L2CAP_SIGNALING_DISCONNECTION_RESPONSE 0x07u
#define L2CAP_SIGNALING_ECHO_REQUEST 0x08u
#define L2CAP_SIGNALING_ECHO_RESPONSE 0x09u
#define L2CAP_SIGNALING_INFORMATION_REQUEST 0x0au
#define L2CAP_SIGNALING_INFORMATION_RESPONSE 0x0bu

struct l2cap_basic_frame_s
{
  uint16_t cid;
  const uint8_t *payload;
  uint16_t payload_length;
};

struct l2cap_signaling_command_s
{
  uint8_t code;
  uint8_t identifier;
  const uint8_t *data;
  uint16_t length;
};

struct l2cap_signaling_parser_s
{
  const uint8_t *payload;
  uint16_t length;
  uint16_t offset;
};

struct l2cap_connection_request_s
{
  uint16_t psm;
  uint16_t source_cid;
};

struct l2cap_connection_response_s
{
  uint16_t destination_cid;
  uint16_t source_cid;
  uint16_t result;
  uint16_t status;
};

struct l2cap_configure_request_s
{
  uint16_t destination_cid;
  uint16_t flags;
  const uint8_t *options;
  uint16_t options_length;
};

struct l2cap_configure_response_s
{
  uint16_t source_cid;
  uint16_t flags;
  uint16_t result;
  const uint8_t *options;
  uint16_t options_length;
};

struct l2cap_disconnection_s
{
  uint16_t destination_cid;
  uint16_t source_cid;
};

/* Validate a reassembled ACL result as one basic L2CAP frame. The returned
 * payload aliases the reassembly slot; no signaling or CID policy is applied.
 */
int l2cap_frame_from_acl(const struct hci_acl_reassembly_result_s *acl,
                         struct l2cap_basic_frame_s *frame);

/* Parse one or more signaling commands from a signaling-CID frame. begin
 * returns -EPROTONOSUPPORT for a non-signaling CID. next returns 1 with a
 * command, 0 at an exact boundary, or -EPROTO on a truncated/malformed entry.
 */
int l2cap_signaling_begin(struct l2cap_signaling_parser_s *parser,
                          const struct l2cap_basic_frame_s *frame);
int l2cap_signaling_next(struct l2cap_signaling_parser_s *parser,
                         struct l2cap_signaling_command_s *command);

/* Typed decoders require the exact signaling code and fixed/minimum sizes.
 * Failures return -ENOMSG for wrong code or -EPROTO for malformed data and
 * leave the caller output unchanged. Options alias command->data.
 */
int l2cap_decode_connection_request(
  const struct l2cap_signaling_command_s *command,
  struct l2cap_connection_request_s *request);
int l2cap_decode_connection_response(
  const struct l2cap_signaling_command_s *command,
  struct l2cap_connection_response_s *response);
int l2cap_decode_configure_request(
  const struct l2cap_signaling_command_s *command,
  struct l2cap_configure_request_s *request);
int l2cap_decode_configure_response(
  const struct l2cap_signaling_command_s *command,
  struct l2cap_configure_response_s *response);
int l2cap_decode_disconnection(
  const struct l2cap_signaling_command_s *command, uint8_t expected_code,
  struct l2cap_disconnection_s *disconnection);

/* Encoders validate lengths, capacity, pointer wrap and output-length alias
 * before changing output. Payload/options may overlap output and are copied
 * first. basic output is length_le16|cid_le16|payload; signaling command
 * output is code|identifier|length_le16|data.
 */
int l2cap_basic_encode(uint16_t cid, const uint8_t *payload,
                       size_t payload_length, uint8_t *output,
                       size_t capacity, size_t *output_length);
int l2cap_signaling_encode(uint8_t code, uint8_t identifier,
                           const uint8_t *data, size_t data_length,
                           uint8_t *output, size_t capacity,
                           size_t *output_length);
int l2cap_encode_connection_request(
  uint8_t identifier, uint16_t psm, uint16_t source_cid,
  uint8_t *output, size_t capacity, size_t *output_length);
int l2cap_encode_connection_response(
  uint8_t identifier, uint16_t destination_cid, uint16_t source_cid,
  uint16_t result, uint16_t status, uint8_t *output, size_t capacity,
  size_t *output_length);
int l2cap_encode_configure_request(
  uint8_t identifier, uint16_t destination_cid, uint16_t flags,
  const uint8_t *options, size_t options_length, uint8_t *output,
  size_t capacity, size_t *output_length);
int l2cap_encode_configure_response(
  uint8_t identifier, uint16_t source_cid, uint16_t flags, uint16_t result,
  const uint8_t *options, size_t options_length, uint8_t *output,
  size_t capacity, size_t *output_length);
int l2cap_encode_disconnection(
  uint8_t code, uint8_t identifier, uint16_t destination_cid,
  uint16_t source_cid, uint8_t *output, size_t capacity,
  size_t *output_length);
