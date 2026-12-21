/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_events.h"

static void classic_connection(void)
{
  const uint8_t packet[] =
    {0x04, HCI_EVENT_CONNECTION_COMPLETE, 11,
     0x00, 0x34, 0x02, 1, 2, 3, 4, 5, 6, 1, 1};
  struct hci_h4_event_packet_s event;
  struct hci_connection_complete_s result, sentinel;
  memset(&event, 0, sizeof(event));
  event.event = HCI_EVENT_CONNECTION_COMPLETE;
  event.length = 11;
  memcpy(event.payload, packet + 3, event.length);
  assert(!hci_decode_connection_complete(&event, &result));
  assert(result.status == 0 && result.handle == 0x0234 &&
         result.address[0] == 1 && result.address[5] == 6 &&
         result.link_type == 1 && result.encryption_enabled == 1);

  memset(&sentinel, 0xa5, sizeof(sentinel));
  result = sentinel;
  event.payload[0] = 8;
  assert(!hci_decode_connection_complete(&event, &result) &&
         result.status == 8 && result.handle == 0x0234);
  event.payload[0] = 0;
  event.payload[2] = 0x10;
  result = sentinel;
  assert(hci_decode_connection_complete(&event, &result) == -EPROTO &&
         !memcmp(&result, &sentinel, sizeof(result)));
  event.payload[2] = 0x02;
  event.payload[9] = 3;
  assert(hci_decode_connection_complete(&event, &result) == -EPROTO);
  event.payload[9] = 2;
  event.payload[10] = 0;
  assert(!hci_decode_connection_complete(&event, &result) &&
         result.link_type == 2 && result.encryption_enabled == 0);
  event.payload[10] = 2;
  assert(hci_decode_connection_complete(&event, &result) == -EPROTO);
  event.payload[10] = 0;
  event.length = 10;
  assert(hci_decode_connection_complete(&event, &result) == -EPROTO);
  event.length = 12;
  assert(hci_decode_connection_complete(&event, &result) == -EPROTO);
  event.length = 11;
  event.event = HCI_EVENT_DISCONNECTION_COMPLETE;
  assert(hci_decode_connection_complete(&event, &result) == -ENOMSG);
  assert(hci_decode_connection_complete(NULL, &result) == -EINVAL);
  assert(hci_decode_connection_complete(&event, NULL) == -EINVAL);
}

static void disconnection_and_error(void)
{
  struct hci_h4_event_packet_s event;
  struct hci_disconnection_complete_s result, sentinel;
  uint8_t code = 0xaa;
  memset(&event, 0, sizeof(event));
  event.event = HCI_EVENT_DISCONNECTION_COMPLETE;
  event.length = 4;
  event.payload[0] = 0;
  event.payload[1] = 0x23;
  event.payload[2] = 0x01;
  event.payload[3] = 0x13;
  assert(!hci_decode_disconnection_complete(&event, &result) &&
         result.status == 0 && result.handle == 0x0123 &&
         result.reason == 0x13);
  memset(&sentinel, 0x5a, sizeof(sentinel));
  result = sentinel;
  event.payload[2] = 0x10;
  assert(hci_decode_disconnection_complete(&event, &result) == -EPROTO &&
         !memcmp(&result, &sentinel, sizeof(result)));
  event.payload[2] = 0x01;
  event.length = 3;
  assert(hci_decode_disconnection_complete(&event, &result) == -EPROTO);
  event.length = 5;
  assert(hci_decode_disconnection_complete(&event, &result) == -EPROTO);
  event.event = HCI_EVENT_HARDWARE_ERROR;
  assert(hci_decode_disconnection_complete(&event, &result) == -ENOMSG);
  assert(hci_decode_disconnection_complete(NULL, &result) == -EINVAL);
  assert(hci_decode_disconnection_complete(&event, NULL) == -EINVAL);

  event.event = HCI_EVENT_HARDWARE_ERROR;
  event.length = 1;
  event.payload[0] = 0x42;
  assert(!hci_decode_hardware_error(&event, &code) && code == 0x42);
  code = 0xaa;
  event.length = 0;
  assert(hci_decode_hardware_error(&event, &code) == -EPROTO &&
         code == 0xaa);
  event.length = 2;
  assert(hci_decode_hardware_error(&event, &code) == -EPROTO);
  event.event = HCI_EVENT_DISCONNECTION_COMPLETE;
  assert(hci_decode_hardware_error(&event, &code) == -ENOMSG);
  assert(hci_decode_hardware_error(NULL, &code) == -EINVAL);
  assert(hci_decode_hardware_error(&event, NULL) == -EINVAL);
}

static void le_connection(void)
{
  struct hci_h4_event_packet_s event;
  struct hci_le_connection_complete_s result, sentinel;
  memset(&event, 0, sizeof(event));
  event.event = HCI_EVENT_LE_META;
  event.length = 19;
  uint8_t *p = event.payload;
  p[0] = HCI_LE_SUBEVENT_CONNECTION_COMPLETE;
  p[1] = 0;
  p[2] = 0x45;
  p[3] = 0x03;
  p[4] = 0;
  p[5] = 1;
  p[6] = 1; p[7] = 2; p[8] = 3; p[9] = 4; p[10] = 5; p[11] = 6;
  p[12] = 0x18; p[13] = 0;
  p[14] = 0x00; p[15] = 0;
  p[16] = 0xf4; p[17] = 0x01;
  p[18] = 7;
  assert(!hci_decode_le_connection_complete(&event, &result));
  assert(result.status == 0 && result.handle == 0x0345 && result.role == 0 &&
         result.address_type == 1 && result.address[0] == 1 &&
         result.address[5] == 6 && result.interval == 24 &&
         result.latency == 0 && result.supervision_timeout == 500 &&
         result.master_clock_accuracy == 7);

  memset(&sentinel, 0xa5, sizeof(sentinel));
  result = sentinel;
  p[3] = 0x10;
  assert(hci_decode_le_connection_complete(&event, &result) == -EPROTO &&
         !memcmp(&result, &sentinel, sizeof(result)));
  p[3] = 0x03;
  p[4] = 2;
  assert(hci_decode_le_connection_complete(&event, &result) == -EPROTO);
  p[4] = 1; p[5] = 4;
  assert(hci_decode_le_connection_complete(&event, &result) == -EPROTO);
  p[5] = 3;
  assert(!hci_decode_le_connection_complete(&event, &result) &&
         result.role == 1 && result.address_type == 3);
  event.length = 18;
  assert(hci_decode_le_connection_complete(&event, &result) == -EPROTO);
  event.length = 20;
  assert(hci_decode_le_connection_complete(&event, &result) == -EPROTO);
  event.length = 19;
  event.payload[0] = HCI_LE_SUBEVENT_ADVERTISING_REPORT;
  assert(hci_decode_le_connection_complete(&event, &result) == -ENOMSG);
  event.event = HCI_EVENT_CONNECTION_COMPLETE;
  assert(hci_decode_le_connection_complete(&event, &result) == -ENOMSG);
  assert(hci_decode_le_connection_complete(NULL, &result) == -EINVAL);
  assert(hci_decode_le_connection_complete(&event, NULL) == -EINVAL);
}

static void advertising_reports(void)
{
  struct hci_h4_event_packet_s event;
  struct hci_le_advertising_report_s reports[25], sentinel[25];
  unsigned int count = 99;
  memset(&event, 0, sizeof(event));
  event.event = HCI_EVENT_LE_META;
  event.length = 25;
  uint8_t *p = event.payload;
  p[0] = HCI_LE_SUBEVENT_ADVERTISING_REPORT;
  p[1] = 2;
  uint8_t *first = p + 2;
  first[0] = 0; first[1] = 1;
  first[2] = 1; first[3] = 2; first[4] = 3;
  first[5] = 4; first[6] = 5; first[7] = 6;
  first[8] = 3; first[9] = 0xaa; first[10] = 0xbb;
  first[11] = 0xcc; first[12] = 0xd0;
  uint8_t *second = first + 13;
  second[0] = 4; second[1] = 3;
  second[2] = 7; second[3] = 8; second[4] = 9;
  second[5] = 10; second[6] = 11; second[7] = 12;
  second[8] = 0; second[9] = 0x7f;
  assert(!hci_decode_le_advertising_reports(&event, reports, 2, &count) &&
         count == 2);
  assert(reports[0].event_type == 0 && reports[0].address_type == 1 &&
         reports[0].address[0] == 1 && reports[0].address[5] == 6 &&
         reports[0].data_length == 3 && reports[0].data == first + 9 &&
         reports[0].data[0] == 0xaa && reports[0].data[2] == 0xcc &&
         reports[0].rssi == -48);
  assert(reports[1].event_type == 4 && reports[1].address_type == 3 &&
         reports[1].data_length == 0 && reports[1].data == second + 9 &&
         reports[1].rssi == 127);

  memset(sentinel, 0x5a, sizeof(sentinel));
  memcpy(reports, sentinel, sizeof(reports));
  count = 99;
  assert(hci_decode_le_advertising_reports(&event, reports, 1, &count) ==
         -ENOSPC && count == 99 &&
         !memcmp(reports, sentinel, sizeof(reports)));

  p[1] = 0;
  event.length = 2;
  assert(hci_decode_le_advertising_reports(&event, reports, 25, &count) ==
         -EPROTO && count == 99);
  p[1] = 1;
  event.length = 10;
  assert(hci_decode_le_advertising_reports(&event, reports, 25, &count) ==
         -EPROTO && count == 99);
  p[1] = 1; first[8] = 32;
  assert(hci_decode_le_advertising_reports(&event, reports, 25, &count) ==
         -EPROTO && count == 99);
  first[8] = 3; event.length = 26;
  assert(hci_decode_le_advertising_reports(&event, reports, 25, &count) ==
         -EPROTO && count == 99);
  event.length = 25; p[1] = 2; first[0] = 5;
  assert(hci_decode_le_advertising_reports(&event, reports, 25, &count) ==
         -EPROTO && count == 99);
  first[0] = 0; first[1] = 4;
  assert(hci_decode_le_advertising_reports(&event, reports, 25, &count) ==
         -EPROTO && count == 99);
  first[1] = 1;
  p[0] = HCI_LE_SUBEVENT_CONNECTION_COMPLETE;
  assert(hci_decode_le_advertising_reports(&event, reports, 25, &count) ==
         -ENOMSG && count == 99);
  p[0] = HCI_LE_SUBEVENT_ADVERTISING_REPORT;
  event.event = HCI_EVENT_CONNECTION_COMPLETE;
  assert(hci_decode_le_advertising_reports(&event, reports, 25, &count) ==
         -ENOMSG && count == 99);
  assert(hci_decode_le_advertising_reports(NULL, reports, 25, &count) ==
         -EINVAL);
  assert(hci_decode_le_advertising_reports(&event, NULL, 25, &count) ==
         -EINVAL);
  assert(hci_decode_le_advertising_reports(&event, reports, 25, NULL) ==
         -EINVAL);

  event.event = HCI_EVENT_LE_META;
  event.length = 252;
  memset(event.payload, 0, event.length);
  p[0] = HCI_LE_SUBEVENT_ADVERTISING_REPORT;
  p[1] = 25;
  for (unsigned int i = 0; i < 25; i++)
    {
      p[2 + i * 10] = 0;
      p[3 + i * 10] = 0;
      p[10 + i * 10] = 0;
      p[11 + i * 10] = 0x7f;
    }
  assert(!hci_decode_le_advertising_reports(&event, reports, 25, &count) &&
         count == 25 && reports[24].data_length == 0 &&
         reports[24].rssi == 127);
}

static void encryption_and_le_security_events(void)
{
  struct hci_h4_event_packet_s event;
  struct hci_encryption_change_s change, change_sentinel;
  memset(&event, 0, sizeof(event));
  event.event = HCI_EVENT_ENCRYPTION_CHANGE;
  event.length = 4;
  event.payload[0] = 0;
  event.payload[1] = 0x45;
  event.payload[2] = 0x03;
  event.payload[3] = 1;
  assert(!hci_decode_encryption_change(&event, &change) &&
         change.status == 0 && change.handle == 0x345 &&
         change.encryption_enabled == 1);
  memset(&change_sentinel, 0xa5, sizeof(change_sentinel));
  change = change_sentinel;
  event.payload[0] = 5;
  assert(!hci_decode_encryption_change(&event, &change) &&
         change.status == 5 && change.handle == 0x345);
  event.payload[0] = 0;
  event.payload[2] = 0x10;
  change = change_sentinel;
  assert(hci_decode_encryption_change(&event, &change) == -EPROTO &&
         !memcmp(&change, &change_sentinel, sizeof(change)));
  event.payload[2] = 3;
  event.payload[3] = 2;
  assert(hci_decode_encryption_change(&event, &change) == -EPROTO);
  event.payload[3] = 0;
  event.length = 3;
  assert(hci_decode_encryption_change(&event, &change) == -EPROTO);
  event.event = HCI_EVENT_DISCONNECTION_COMPLETE;
  assert(hci_decode_encryption_change(&event, &change) == -ENOMSG);
  assert(hci_decode_encryption_change(NULL, &change) == -EINVAL);
  assert(hci_decode_encryption_change(&event, NULL) == -EINVAL);

  struct hci_le_ltk_request_s ltk, ltk_sentinel;
  memset(&event, 0, sizeof(event));
  event.event = HCI_EVENT_LE_META;
  event.length = 13;
  event.payload[0] = HCI_LE_SUBEVENT_LTK_REQUEST;
  event.payload[1] = 0x45;
  event.payload[2] = 0x03;
  for (unsigned int i = 0; i < 8; i++) event.payload[3 + i] = (uint8_t)i;
  event.payload[11] = 0x34;
  event.payload[12] = 0x12;
  assert(!hci_decode_le_ltk_request(&event, &ltk) &&
         ltk.handle == 0x345 && ltk.random[0] == 0 &&
         ltk.random[7] == 7 && ltk.ediv == 0x1234);
  memset(&ltk_sentinel, 0x5a, sizeof(ltk_sentinel));
  ltk = ltk_sentinel;
  event.payload[2] = 0x10;
  assert(hci_decode_le_ltk_request(&event, &ltk) == -EPROTO &&
         !memcmp(&ltk, &ltk_sentinel, sizeof(ltk)));
  event.payload[2] = 0x03;
  event.length = 12;
  assert(hci_decode_le_ltk_request(&event, &ltk) == -EPROTO);
  event.length = 13;
  event.payload[0] = HCI_LE_SUBEVENT_CONNECTION_COMPLETE;
  assert(hci_decode_le_ltk_request(&event, &ltk) == -ENOMSG);
  event.event = HCI_EVENT_CONNECTION_COMPLETE;
  assert(hci_decode_le_ltk_request(&event, &ltk) == -ENOMSG);
  assert(hci_decode_le_ltk_request(NULL, &ltk) == -EINVAL);
  assert(hci_decode_le_ltk_request(&event, NULL) == -EINVAL);

  struct hci_le_generate_dhkey_complete_s dhkey, dhkey_sentinel;
  memset(&event, 0, sizeof(event));
  event.event = HCI_EVENT_LE_META;
  event.length = 34;
  event.payload[0] = HCI_LE_SUBEVENT_GENERATE_DHKEY_COMPLETE;
  event.payload[1] = 0;
  for (unsigned int i = 0; i < 32; i++)
    {
      event.payload[2 + i] = (uint8_t)(0x80 + i);
    }
  assert(!hci_decode_le_generate_dhkey_complete(&event, &dhkey) &&
         dhkey.status == 0 && dhkey.dhkey[0] == 0x80 &&
         dhkey.dhkey[31] == 0x9f);
  memset(&dhkey_sentinel, 0xa5, sizeof(dhkey_sentinel));
  dhkey = dhkey_sentinel;
  event.payload[1] = 7;
  assert(!hci_decode_le_generate_dhkey_complete(&event, &dhkey) &&
         dhkey.status == 7 && dhkey.dhkey[0] == 0x80);
  event.payload[1] = 0;
  event.length = 33;
  dhkey = dhkey_sentinel;
  assert(hci_decode_le_generate_dhkey_complete(&event, &dhkey) == -EPROTO &&
         !memcmp(&dhkey, &dhkey_sentinel, sizeof(dhkey)));
  event.length = 34;
  event.payload[0] = HCI_LE_SUBEVENT_LTK_REQUEST;
  assert(hci_decode_le_generate_dhkey_complete(&event, &dhkey) == -ENOMSG);
  event.event = HCI_EVENT_CONNECTION_COMPLETE;
  assert(hci_decode_le_generate_dhkey_complete(&event, &dhkey) == -ENOMSG);
  assert(hci_decode_le_generate_dhkey_complete(NULL, &dhkey) == -EINVAL);
  assert(hci_decode_le_generate_dhkey_complete(&event, NULL) == -EINVAL);
}

int main(void)
{
  classic_connection();
  disconnection_and_error();
  le_connection();
  advertising_reports();
  encryption_and_le_security_events();
  puts("HCI event decoder tests passed.");
  return 0;
}
