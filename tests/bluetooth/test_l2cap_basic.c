/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/l2cap_basic.h"

static void command(struct l2cap_signaling_command_s *command,
                    uint8_t code, uint16_t length, const uint8_t *data)
{
  command->code = code;
  command->identifier = 9;
  command->length = length;
  command->data = data;
}

static void encoding(void)
{
  uint8_t output[32], sentinel[32];
  size_t length = 999;
  const uint8_t payload[] = {0xaa, 0xbb, 0xcc};
  assert(!l2cap_basic_encode(0x0040, payload, sizeof(payload), output,
                             sizeof(output), &length) && length == 7 &&
         output[0] == 3 && output[1] == 0 && output[2] == 0x40 &&
         output[3] == 0 && output[4] == 0xaa && output[6] == 0xcc);
  memset(output, 0x5a, sizeof(output));
  assert(l2cap_basic_encode(0x0040, payload, sizeof(payload), output, 6,
                            &length) == -ENOSPC && output[0] == 0x5a);
  assert(l2cap_basic_encode(0x0040, payload, sizeof(payload), output,
                            sizeof(output), (void *)output) == -EINVAL);
  assert(l2cap_basic_encode(0x0040, payload, UINT16_MAX + 1u, output,
                            sizeof(output), &length) == -EINVAL);
  output[4] = 0xaa; output[5] = 0xbb; output[6] = 0xcc;
  assert(!l2cap_basic_encode(0x0001, output + 4, 3, output,
                             sizeof(output), &length) && length == 7 &&
         output[4] == 0xaa && output[6] == 0xcc);

  const uint8_t command_data[] = {1, 2, 3};
  assert(!l2cap_signaling_encode(0x7e, 9, command_data,
                                 sizeof(command_data), output,
                                 sizeof(output), &length) && length == 7 &&
         output[0] == 0x7e && output[1] == 9 && output[2] == 3 &&
         output[3] == 0 && output[4] == 1 && output[6] == 3);
  assert(l2cap_signaling_encode(0x7e, 9, command_data,
                                UINT16_MAX, output, sizeof(output),
                                &length) == -EINVAL);
  assert(l2cap_signaling_encode(0x7e, 9, command_data,
                                 sizeof(command_data), output,
                                 sizeof(output), (void *)output) == -EINVAL);

  assert(!l2cap_encode_connection_request(1, 3, 0x0040, output,
                                          sizeof(output), &length) &&
         length == 8);
  const uint8_t connection_request[] =
    {2, 1, 4, 0, 3, 0, 0x40, 0};
  assert(!memcmp(output, connection_request, sizeof(connection_request)));

  assert(!l2cap_encode_connection_response(2, 0x41, 0x40, 0, 1, output,
                                            sizeof(output), &length) &&
         length == 12);
  const uint8_t connection_response[] =
    {3, 2, 8, 0, 0x41, 0, 0x40, 0, 0, 0, 1, 0};
  assert(!memcmp(output, connection_response, sizeof(connection_response)));

  const uint8_t options[] = {0xaa, 0xbb};
  assert(!l2cap_encode_configure_request(3, 0x41, 8, options, 2, output,
                                          sizeof(output), &length) &&
         length == 10);
  const uint8_t configure_request[] =
    {4, 3, 6, 0, 0x41, 0, 8, 0, 0xaa, 0xbb};
  assert(!memcmp(output, configure_request, sizeof(configure_request)));

  assert(!l2cap_encode_configure_response(4, 0x40, 0, 0, options, 1,
                                           output, sizeof(output),
                                           &length) && length == 11);
  const uint8_t configure_response[] =
    {5, 4, 7, 0, 0x40, 0, 0, 0, 0, 0, 0xaa};
  assert(!memcmp(output, configure_response, sizeof(configure_response)));

  assert(!l2cap_encode_disconnection(6, 5, 0x42, 0x41, output,
                                     sizeof(output), &length) && length == 8);
  const uint8_t disconnection[] =
    {6, 5, 4, 0, 0x42, 0, 0x41, 0};
  assert(!memcmp(output, disconnection, sizeof(disconnection)));
  assert(l2cap_encode_disconnection(2, 5, 1, 1, output, sizeof(output),
                                    &length) == -EINVAL);

  memcpy(sentinel, output, sizeof(sentinel));
  assert(l2cap_encode_configure_request(1, 1, 0, options, 2, output, 9,
                                        &length) == -ENOSPC &&
         !memcmp(output, sentinel, sizeof(sentinel)));
  assert(l2cap_encode_configure_response(1, 1, 0, 0, NULL, 1, output,
                                         sizeof(output), &length) == -EINVAL);
  assert(l2cap_encode_configure_response(1, 1, 0, 0, options,
                                         UINT16_MAX, output, sizeof(output),
                                         &length) == -EINVAL);
  assert(l2cap_basic_encode(0, NULL, 0, output, sizeof(output),
                            (void *)output) == -EINVAL);
}

int main(void)
{
  const uint8_t payload[] = {1, 2, 3, 4};
  struct hci_acl_reassembly_result_s acl =
    {.handle = 1,.connection_channel = 0x0040,.payload = payload,
     .payload_length = 4,.pdu_length = 8};
  struct l2cap_basic_frame_s frame, sentinel_frame;
  memset(&frame, 0, sizeof(frame));
  assert(!l2cap_frame_from_acl(&acl, &frame) && frame.cid == 0x0040 &&
         frame.payload == payload && frame.payload_length == 4);
  memset(&sentinel_frame, 0xa5, sizeof(sentinel_frame));
  frame = sentinel_frame; acl.pdu_length = 9;
  assert(l2cap_frame_from_acl(&acl, &frame) == -EINVAL &&
         !memcmp(&frame, &sentinel_frame, sizeof(frame)));
  acl.pdu_length = 8; acl.payload = NULL;
  assert(l2cap_frame_from_acl(&acl, &frame) == -EINVAL);
  acl.payload = payload;

  const uint8_t signaling[] =
    {0x02, 0x01, 4, 0, 0x03, 0, 0x40, 0,
     0x05, 0x02, 8, 0, 0x40, 0, 0, 0, 0, 0, 0xaa, 0xbb,
     0x7e, 0x03, 0, 0};
  struct l2cap_basic_frame_s signaling_frame =
    {.cid = L2CAP_CID_SIGNALING,.payload = signaling,
     .payload_length = sizeof(signaling)};
  struct l2cap_signaling_parser_s parser;
  struct l2cap_signaling_command_s entry;
  assert(!l2cap_signaling_begin(&parser, &signaling_frame));
  assert(l2cap_signaling_next(&parser, &entry) == 1 &&
         entry.code == 2 && entry.identifier == 1 && entry.length == 4);
  struct l2cap_connection_request_s request;
  assert(!l2cap_decode_connection_request(&entry, &request) &&
         request.psm == 3 && request.source_cid == 0x0040);
  assert(l2cap_signaling_next(&parser, &entry) == 1 &&
         entry.code == 5 && entry.length == 8);
  struct l2cap_configure_response_s configure_response;
  assert(!l2cap_decode_configure_response(&entry, &configure_response) &&
         configure_response.source_cid == 0x0040 &&
         configure_response.flags == 0 && configure_response.result == 0 &&
         configure_response.options_length == 2 &&
         configure_response.options[0] == 0xaa &&
         configure_response.options[1] == 0xbb);
  assert(l2cap_signaling_next(&parser, &entry) == 1 &&
         entry.code == 0x7e && entry.length == 0);
  assert(l2cap_signaling_next(&parser, &entry) == 0);

  const uint8_t response_data[] =
    {0x41, 0, 0x40, 0, 0, 0, 1, 0};
  struct l2cap_connection_response_s response;
  command(&entry, L2CAP_SIGNALING_CONNECTION_RESPONSE,
          sizeof(response_data), response_data);
  assert(!l2cap_decode_connection_response(&entry, &response) &&
         response.destination_cid == 0x0041 &&
         response.source_cid == 0x0040 && response.result == 0 &&
         response.status == 1);

  const uint8_t configure_data[] = {0x41, 0, 0x08, 0, 0xaa, 0xbb};
  struct l2cap_configure_request_s configure_request;
  command(&entry, L2CAP_SIGNALING_CONFIGURE_REQUEST,
          sizeof(configure_data), configure_data);
  assert(!l2cap_decode_configure_request(&entry, &configure_request) &&
         configure_request.destination_cid == 0x0041 &&
         configure_request.flags == 8 &&
         configure_request.options_length == 2 &&
         configure_request.options == configure_data + 4);

  const uint8_t disconnect_data[] = {0x42, 0, 0x41, 0};
  struct l2cap_disconnection_s disconnection;
  command(&entry, L2CAP_SIGNALING_DISCONNECTION_REQUEST, 4,
          disconnect_data);
  assert(!l2cap_decode_disconnection(&entry, 6, &disconnection) &&
         disconnection.destination_cid == 0x0042 &&
         disconnection.source_cid == 0x0041);
  assert(l2cap_decode_disconnection(&entry, 7, &disconnection) == -ENOMSG);

  /* Wrong code, exact lengths and failed outputs. */
  const uint8_t short_data[] = {1, 2, 3};
  command(&entry, 2, 3, short_data);
  request = (struct l2cap_connection_request_s){.psm = 0xaaaa,
                                                .source_cid = 0xbbbb};
  assert(l2cap_decode_connection_request(&entry, &request) == -EPROTO &&
         request.psm == 0xaaaa && request.source_cid == 0xbbbb);
  command(&entry, 9, 4, response_data);
  assert(l2cap_decode_connection_response(&entry, &response) == -ENOMSG);
  command(&entry, 3, 7, response_data);
  assert(l2cap_decode_connection_response(&entry, &response) == -EPROTO);
  command(&entry, 4, 3, configure_data);
  assert(l2cap_decode_configure_request(&entry, &configure_request) == -EPROTO);
  command(&entry, 5, 5, configure_data);
  assert(l2cap_decode_configure_response(&entry, &configure_response) ==
         -EPROTO);
  command(&entry, 6, 3, disconnect_data);
  assert(l2cap_decode_disconnection(&entry, 6, &disconnection) == -EPROTO);
  assert(l2cap_decode_disconnection(&entry, 8, &disconnection) == -EINVAL);

  struct l2cap_basic_frame_s other =
    {.cid = 0x0004,.payload = payload,.payload_length = 4};
  assert(l2cap_signaling_begin(&parser, &other) == -EPROTONOSUPPORT);
  other.cid = 1; other.payload = NULL;
  assert(l2cap_signaling_begin(&parser, &other) == -EINVAL);

  const uint8_t truncated[] = {2, 1, 4, 0, 3};
  signaling_frame.payload = truncated;
  signaling_frame.payload_length = sizeof(truncated);
  assert(!l2cap_signaling_begin(&parser, &signaling_frame));
  assert(l2cap_signaling_next(&parser, &entry) == -EPROTO);
  const uint8_t short_header[] = {1, 2, 3};
  signaling_frame.payload = short_header;
  signaling_frame.payload_length = sizeof(short_header);
  assert(!l2cap_signaling_begin(&parser, &signaling_frame));
  assert(l2cap_signaling_next(&parser, &entry) == -EPROTO);
  assert(l2cap_signaling_next(NULL, &entry) == -EINVAL);
  assert(l2cap_signaling_next(&parser, NULL) == -EINVAL);
  assert(l2cap_frame_from_acl(NULL, &frame) == -EINVAL);
  assert(l2cap_frame_from_acl(&acl, NULL) == -EINVAL);
  encoding();
  puts("L2CAP basic signaling tests passed.");
  return 0;
}
