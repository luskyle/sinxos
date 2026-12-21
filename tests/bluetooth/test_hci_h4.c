/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_h4.h"

static int feed_event(struct hci_h4_event_parser_s *parser, uint8_t event,
                      const uint8_t *payload, uint8_t length)
{
  hci_h4_event_begin(parser);
  assert(hci_h4_event_feed(parser, 0x04) == 0);
  assert(hci_h4_event_feed(parser, event) == 0);
  int ret = hci_h4_event_feed(parser, length);
  if (length == 0)
    return ret;
  assert(ret == 0);
  for (unsigned int i = 0; i < length; i++)
    {
      ret = hci_h4_event_feed(parser, payload[i]);
      assert(i + 1 == length ? ret == 1 : ret == 0);
    }
  return ret;
}

static void encoding(void)
{
  uint8_t packet[259], parameters[255];
  size_t length = 999;
  memset(packet, 0xcc, sizeof(packet));
  assert(hci_h4_encode_command(0x0c03, NULL, 0, packet, sizeof(packet),
                               NULL) == -EINVAL);
  assert(hci_h4_encode_command(0x0c03, NULL, 0, NULL, sizeof(packet),
                               &length) == -EINVAL);
  assert(hci_h4_encode_command(0x0c03, NULL, 1, packet, sizeof(packet),
                               &length) == -EINVAL);
  assert(hci_h4_encode_command(0x0c03, parameters, 256, packet,
                               sizeof(packet), &length) == -EINVAL);
  assert(hci_h4_encode_command(0x0c03, NULL, 0, packet, 3, &length) ==
         -ENOSPC);
  assert(hci_h4_encode_command(0x0c03, NULL, 0, packet,
                               sizeof(packet), (void *)packet) == -EINVAL);
  assert(hci_h4_encode_command(0x0c03, NULL, 0,
                               (void *)(UINTPTR_MAX - 1), 2, &length) ==
         -EINVAL);
  for (unsigned int i = 0; i < sizeof(packet); i++)
    assert(packet[i] == 0xcc);

  assert(hci_h4_encode_command(0x0c03, NULL, 0, packet, sizeof(packet),
                               &length) == 0 && length == 4 &&
         packet[0] == 0x01 && packet[1] == 0x03 &&
         packet[2] == 0x0c && packet[3] == 0);
  parameters[0] = 0x4c; parameters[1] = 0xfc;
  assert(hci_h4_encode_command(0xfc4c, parameters, 2, packet,
                               sizeof(packet), &length) == 0 && length == 6 &&
         packet[0] == 1 && packet[1] == 0x4c && packet[2] == 0xfc &&
         packet[3] == 2 && packet[4] == 0x4c && packet[5] == 0xfc);

  for (unsigned int i = 0; i < sizeof(parameters); i++)
    parameters[i] = (uint8_t)(i * 19u + 7u);
  assert(hci_h4_encode_command(0xffff, parameters, 255, packet,
                               sizeof(packet), &length) == 0 &&
         length == 259 && packet[3] == 255 && packet[4] == parameters[0] &&
         packet[258] == parameters[254]);

  packet[4] = 0xa5;
  uint8_t *inside = packet + 4;
  assert(hci_h4_encode_command(0x1234, inside, 1, packet,
                               sizeof(packet), &length) == 0 &&
         length == 5 && packet[0] == 1 && packet[1] == 0x34 &&
         packet[2] == 0x12 && packet[3] == 1 && packet[4] == 0xa5);
  assert(hci_h4_encode_command(0x0c03, NULL, 0, packet, sizeof(packet),
                               (size_t *)(packet + 1)) == -EINVAL);
}

static void events(void)
{
  struct hci_h4_event_parser_s parser;
  uint8_t payload[255];
  assert(feed_event(&parser, 0x0e, NULL, 0) == 1 &&
         parser.packet.event == 0x0e && parser.packet.length == 0);
  for (unsigned int i = 0; i < sizeof(payload); i++)
    payload[i] = (uint8_t)(i * 13u + 5u);
  assert(feed_event(&parser, 0xff, payload, 255) == 1 &&
         parser.packet.event == 0xff && parser.packet.length == 255 &&
         !memcmp(parser.packet.payload, payload, sizeof(payload)));
  assert(hci_h4_event_feed(&parser, 0) == -EINVAL);

  uint8_t packet[] = {0x04, 0x0e, 0x05, 0x01, 0x02, 0x03, 0x04, 0x05};
  for (unsigned int split = 1; split < sizeof(packet); split++)
    {
      hci_h4_event_begin(&parser);
      for (unsigned int i = 0; i < split; i++)
        assert(hci_h4_event_feed(&parser, packet[i]) == 0);
      for (unsigned int i = split; i < sizeof(packet); i++)
        assert(hci_h4_event_feed(&parser, packet[i]) ==
               (i + 1 == sizeof(packet) ? 1 : 0));
      assert(parser.packet.event == 0x0e && parser.packet.length == 5 &&
             !memcmp(parser.packet.payload, packet + 3, 5));
    }

  hci_h4_event_begin(&parser);
  assert(hci_h4_event_feed(&parser, 0x02) == -EPROTO && parser.state == 0);
  assert(feed_event(&parser, 0x0e, payload, 4) == 1);
  hci_h4_event_begin(&parser);
  assert(hci_h4_event_feed(&parser, 0x04) == 0);
  assert(hci_h4_event_feed(&parser, 0x0e) == 0);
  hci_h4_event_begin(&parser);
  assert(feed_event(&parser, 0x0f, payload, 4) == 1);
  parser.state = 9;
  assert(hci_h4_event_feed(&parser, 0x04) == -EINVAL);
  assert(hci_h4_event_feed(NULL, 0x04) == -EINVAL);
  hci_h4_event_begin(NULL);
}

static void decoding(void)
{
  struct hci_h4_event_packet_s packet;
  struct hci_h4_command_result_s result, sentinel;
  memset(&packet, 0, sizeof(packet));
  packet.event = 0x0e;
  packet.length = 6;
  packet.payload[0] = 1;
  packet.payload[1] = 0x03;
  packet.payload[2] = 0x0c;
  packet.payload[3] = 0;
  packet.payload[4] = 0xaa;
  packet.payload[5] = 0xbb;
  assert(hci_h4_decode_command_complete(&packet, 0x0c03, &result) == 0 &&
         result.opcode == 0x0c03 && result.num_hci_command_packets == 1 &&
         result.status == 0 && result.return_parameters_length == 2 &&
         result.return_parameters == packet.payload + 4 &&
         result.return_parameters[0] == 0xaa &&
         result.return_parameters[1] == 0xbb);
  memset(&sentinel, 0xa5, sizeof(sentinel));
  result = sentinel;
  assert(hci_h4_decode_command_complete(&packet, 0x0c14, &result) ==
         -EAGAIN && !memcmp(&result, &sentinel, sizeof(result)));
  packet.event = 0x0f;
  assert(hci_h4_decode_command_complete(&packet, 0x0c03, &result) ==
         -ENOMSG);
  packet.event = 0x0e;
  packet.length = 3;
  assert(hci_h4_decode_command_complete(&packet, 0x0c03, &result) ==
         -EINVAL);
  packet.length = 4;
  packet.payload[3] = 0x0c;
  assert(hci_h4_decode_command_complete(&packet, 0x0c03, &result) == 0 &&
         result.status == 0x0c && result.return_parameters_length == 0);

  memset(&packet, 0, sizeof(packet));
  packet.event = 0x0f;
  packet.length = 4;
  packet.payload[0] = 0;
  packet.payload[1] = 1;
  packet.payload[2] = 0x03;
  packet.payload[3] = 0x0c;
  assert(hci_h4_decode_command_status(&packet, 0x0c03, &result) == 0 &&
         result.opcode == 0x0c03 && result.num_hci_command_packets == 1 &&
         result.status == 0 && result.return_parameters == NULL &&
         result.return_parameters_length == 0);
  result = sentinel;
  assert(hci_h4_decode_command_status(&packet, 0x0c14, &result) ==
         -EAGAIN && !memcmp(&result, &sentinel, sizeof(result)));
  packet.length = 5;
  assert(hci_h4_decode_command_status(&packet, 0x0c03, &result) == -EINVAL);
  packet.length = 4;
  packet.event = 0x0e;
  assert(hci_h4_decode_command_status(&packet, 0x0c03, &result) == -ENOMSG);
  assert(hci_h4_decode_command_complete(NULL, 0, &result) == -EINVAL);
  assert(hci_h4_decode_command_status(&packet, 0, NULL) == -EINVAL);
}

static void acl(void)
{
  uint8_t packet[1026], payload[1021];
  size_t length = 999;
  memset(packet, 0xcc, sizeof(packet));
  assert(hci_h4_encode_acl(0x0abc, 2, 1, NULL, 0, packet,
                           sizeof(packet), &length) == 0 &&
         length == 5 && packet[0] == 2 && packet[1] == 0xbc &&
         packet[2] == 0x6a && packet[3] == 0 && packet[4] == 0);
  const uint8_t data[] = {1, 2, 3, 4, 5};
  assert(hci_h4_encode_acl(0x0fff, 3, 2, data, sizeof(data), packet,
                           sizeof(packet), &length) == 0 &&
         length == 10 && packet[1] == 0xff && packet[2] == 0xbf &&
         packet[3] == 5 && packet[4] == 0 && packet[5] == 1 &&
         packet[9] == 5);
  for (unsigned int i = 0; i < sizeof(payload); i++) payload[i] = (uint8_t)i;
  assert(hci_h4_encode_acl(0x0123, 0, 3, payload, sizeof(payload), packet,
                           sizeof(packet), &length) == 0 && length == 1026 &&
         packet[3] == 0xfd && packet[4] == 3 && packet[5] == 0 &&
         packet[1025] == payload[1020]);

  memset(packet, 0xcc, sizeof(packet));
  assert(hci_h4_encode_acl(0, 0, 0, NULL, 0, packet, 4, &length) ==
         -ENOSPC);
  assert(hci_h4_encode_acl(0x1000, 0, 0, NULL, 0, packet,
                           sizeof(packet), &length) == -EINVAL);
  assert(hci_h4_encode_acl(0, 4, 0, NULL, 0, packet,
                           sizeof(packet), &length) == -EINVAL);
  assert(hci_h4_encode_acl(0, 0, 4, NULL, 0, packet,
                           sizeof(packet), &length) == -EINVAL);
  assert(hci_h4_encode_acl(0, 0, 0, payload, 1022, packet,
                           sizeof(packet), &length) == -EINVAL);
  assert(hci_h4_encode_acl(0, 0, 0, NULL, 0, packet,
                           sizeof(packet), (void *)packet) == -EINVAL);
  assert(packet[0] == 0xcc && packet[4] == 0xcc);

  packet[4] = 0xaa; packet[5] = 0xbb; packet[6] = 0xcc;
  assert(hci_h4_encode_acl(1, 0, 0, packet + 4, 3, packet,
                           sizeof(packet), &length) == 0 &&
         packet[5] == 0xaa && packet[6] == 0xbb && packet[7] == 0xcc);

  uint8_t wire[] = {2, 0x34, 0x22, 2, 0, 0xaa, 0xbb};
  struct hci_h4_acl_parser_s parser;
  for (unsigned int split = 1; split < sizeof(wire); split++)
    {
      hci_h4_acl_begin(&parser);
      for (unsigned int i = 0; i < split; i++)
        assert(hci_h4_acl_feed(&parser, wire[i]) == 0);
      for (unsigned int i = split; i < sizeof(wire); i++)
        assert(hci_h4_acl_feed(&parser, wire[i]) ==
               (i + 1 == sizeof(wire) ? 1 : 0));
      assert(parser.packet.handle == 0x0234 && parser.packet.pb == 2 &&
             parser.packet.bc == 0 && parser.packet.length == 2 &&
             parser.packet.payload[0] == 0xaa &&
             parser.packet.payload[1] == 0xbb);
    }
  assert(hci_h4_acl_feed(&parser, 0) == -EINVAL);

  hci_h4_acl_begin(&parser);
  assert(hci_h4_acl_feed(&parser, 1) == -EPROTO && parser.state == 0);
  const uint8_t empty[] = {2, 0x00, 0x20, 0, 0};
  hci_h4_acl_begin(&parser);
  for (unsigned int i = 0; i < sizeof(empty); i++)
    assert(hci_h4_acl_feed(&parser, empty[i]) ==
           (i + 1 == sizeof(empty) ? 1 : 0));
  assert(parser.packet.handle == 0 && parser.packet.pb == 2 &&
         parser.packet.bc == 0 && parser.packet.length == 0);
  assert(hci_h4_acl_feed(&parser, 0) == -EINVAL);

  hci_h4_acl_begin(&parser);
  for (unsigned int i = 0; i < sizeof(wire) - 1; i++)
    assert(hci_h4_acl_feed(&parser, wire[i]) == 0);
  assert(hci_h4_acl_feed(&parser, 0xbb) == 1 &&
         parser.packet.payload[1] == 0xbb);

  const uint8_t oversized[] = {2, 0, 0, 0xfe, 3};
  hci_h4_acl_begin(&parser);
  for (unsigned int i = 0; i < sizeof(oversized); i++)
    assert(hci_h4_acl_feed(&parser, oversized[i]) ==
           (i + 1 == sizeof(oversized) ? -ENOSPC : 0));
  assert(parser.state == 0);
  hci_h4_acl_begin(NULL);
  assert(hci_h4_acl_feed(NULL, 2) == -EINVAL);
  parser.state = 8;
  assert(hci_h4_acl_feed(&parser, 2) == -EINVAL);
}

int main(void)
{
  encoding();
  events();
  decoding();
  acl();
  puts("HCI H4 codec tests passed.");
  return 0;
}
