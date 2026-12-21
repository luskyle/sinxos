/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_flow_control.h"

static void make_event(struct hci_h4_event_packet_s *event,
                       const uint8_t *payload, unsigned int length)
{
  assert(length <= sizeof(event->payload));
  memset(event, 0, sizeof(*event));
  event->event = HCI_EVENT_NUMBER_OF_COMPLETED_PACKETS;
  event->length = (uint8_t)length;
  memcpy(event->payload, payload, length);
}

int main(void)
{
  struct hci_h4_event_packet_s event;
  struct hci_completed_packets_entry_s entries[63], sentinel[63];
  const uint8_t payload[] =
    {2, 0x01, 0x02, 3, 0, 0x34, 0x0f, 2, 0};
  unsigned int count = 99;
  uint16_t pending = 0xaaaa;
  make_event(&event, payload, sizeof(payload));
  assert(!hci_decode_completed_packets(&event, entries, 4, &count) &&
         count == 2 && entries[0].handle == 0x0201 &&
         entries[0].count == 3 && entries[1].handle == 0x0f34 &&
         entries[1].count == 2);
  memset(sentinel, 0xa5, sizeof(sentinel));
  memcpy(entries, sentinel, sizeof(entries));
  count = 99;
  assert(hci_decode_completed_packets(&event, entries, 1, &count) ==
         -ENOSPC && count == 99 && !memcmp(entries, sentinel, sizeof(entries)));
  event.event = 0x0e;
  assert(hci_decode_completed_packets(&event, entries, 4, &count) ==
         -ENOMSG);
  make_event(&event, payload, 0);
  assert(hci_decode_completed_packets(&event, entries, 4, &count) ==
         -EPROTO);
  const uint8_t zero[] = {0};
  make_event(&event, zero, sizeof(zero));
  assert(hci_decode_completed_packets(&event, entries, 4, &count) ==
         -EPROTO);
  const uint8_t short_payload[] = {1, 0, 0, 1};
  make_event(&event, short_payload, sizeof(short_payload));
  assert(hci_decode_completed_packets(&event, entries, 4, &count) ==
         -EPROTO);
  const uint8_t high_handle[] = {1, 0x01, 0x10, 1, 0};
  make_event(&event, high_handle, sizeof(high_handle));
  assert(hci_decode_completed_packets(&event, entries, 4, &count) ==
         -EPROTO);
  assert(hci_decode_completed_packets(NULL, entries, 4, &count) == -EINVAL);
  assert(hci_decode_completed_packets(&event, NULL, 4, &count) == -EINVAL);
  assert(hci_decode_completed_packets(&event, entries, 4, NULL) == -EINVAL);

  uint8_t maximum[1 + HCI_ACL_FLOW_MAX_ENTRIES * 4];
  maximum[0] = HCI_ACL_FLOW_MAX_ENTRIES;
  for (unsigned int i = 0; i < HCI_ACL_FLOW_MAX_ENTRIES; i++)
    {
      maximum[1 + i * 4] = (uint8_t)(i + 1u);
      maximum[2 + i * 4] = 0;
      maximum[3 + i * 4] = (uint8_t)(i + 2u);
      maximum[4 + i * 4] = 0;
    }
  maximum[2 + (HCI_ACL_FLOW_MAX_ENTRIES - 1u) * 4u] = 0x0f;
  maximum[1 + (HCI_ACL_FLOW_MAX_ENTRIES - 1u) * 4u] = 0xff;
  make_event(&event, maximum, sizeof(maximum));
  assert(!hci_decode_completed_packets(&event, entries,
                                       HCI_ACL_FLOW_MAX_ENTRIES, &count) &&
         count == HCI_ACL_FLOW_MAX_ENTRIES &&
         entries[HCI_ACL_FLOW_MAX_ENTRIES - 1u].handle == 0x0fff &&
         entries[0].handle == 1 && entries[0].count == 2);
  const uint8_t too_many[] = {64};
  make_event(&event, too_many, 1);
  assert(hci_decode_completed_packets(&event, entries,
                                       HCI_ACL_FLOW_MAX_ENTRIES, &count) ==
         -EPROTO);

  struct hci_acl_flow_s flow;
  memset(&flow, 0, sizeof(flow));
  assert(hci_acl_flow_initialize(NULL, 4) == -EINVAL);
  assert(hci_acl_flow_initialize(&flow, 0) == -EINVAL);
  assert(!hci_acl_flow_initialize(&flow, 5));
  assert(hci_acl_flow_initialize(&flow, 5) == -EINVAL);
  assert(!hci_acl_flow_reserve(&flow, 0x101, 2) &&
         flow.available_packets == 3);
  assert(!hci_acl_flow_reserve(&flow, 0x102, 3) &&
         flow.available_packets == 0);
  assert(hci_acl_flow_reserve(&flow, 0x101, 1) == -ENOSPC &&
         flow.available_packets == 0);
  assert(hci_acl_flow_reserve(&flow, 0x103, 1) == -ENOSPC);
  assert(hci_acl_flow_pending(&flow, 0x103, &pending) == -ENODEV &&
         pending == 0xaaaa);
  assert(hci_acl_flow_reserve(&flow, 0x1000, 1) == -EINVAL);
  assert(hci_acl_flow_reserve(&flow, 0x101, 0) == -EINVAL);

  const uint8_t complete[] =
    {2, 0x01, 0x01, 1, 0, 0x02, 0x01, 2, 0};
  make_event(&event, complete, sizeof(complete));
  assert(!hci_acl_flow_complete(&flow, &event, &count) && count == 2 &&
         flow.available_packets == 3);
  assert(!hci_acl_flow_pending(&flow, 0x101, &pending) && pending == 1);
  assert(!hci_acl_flow_pending(&flow, 0x102, &pending) && pending == 1);

  const uint8_t partial_update[] =
    {2, 0x01, 0x01, 1, 0, 0x33, 0x01, 1, 0};
  make_event(&event, partial_update, sizeof(partial_update));
  count = 99;
  assert(hci_acl_flow_complete(&flow, &event, &count) == -ENODEV &&
         count == 99 && flow.available_packets == 3);
  assert(!hci_acl_flow_pending(&flow, 0x101, &pending) && pending == 1);

  const uint8_t duplicate[] =
    {2, 0x01, 0x01, 1, 0, 0x01, 0x01, 1, 0};
  make_event(&event, duplicate, sizeof(duplicate));
  count = 99;
  assert(hci_acl_flow_complete(&flow, &event, &count) == -EPROTO &&
         count == 99 && flow.available_packets == 3);
  assert(!hci_acl_flow_pending(&flow, 0x101, &pending) && pending == 1);

  const uint8_t unknown[] = {1, 0x33, 0x01, 1, 0};
  make_event(&event, unknown, sizeof(unknown));
  assert(hci_acl_flow_complete(&flow, &event, &count) == -ENODEV &&
         flow.available_packets == 3);
  const uint8_t zero_complete[] = {1, 0x01, 0x01, 0, 0};
  make_event(&event, zero_complete, sizeof(zero_complete));
  assert(!hci_acl_flow_complete(&flow, &event, &count) &&
         flow.available_packets == 3);
  assert(hci_acl_flow_forget(&flow, 0x101) == -EBUSY);
  const uint8_t final_complete[] =
    {2, 0x01, 0x01, 1, 0, 0x02, 0x01, 1, 0};
  make_event(&event, final_complete, sizeof(final_complete));
  assert(!hci_acl_flow_complete(&flow, &event, &count) &&
         flow.available_packets == 5);
  assert(!hci_acl_flow_forget(&flow, 0x101));
  assert(hci_acl_flow_pending(&flow, 0x101, &pending) == -ENODEV);

  memset(&flow, 0, sizeof(flow));
  assert(!hci_acl_flow_initialize(&flow, 20));
  for (unsigned int handle = 1; handle <= HCI_ACL_FLOW_MAX_HANDLES; handle++)
    assert(!hci_acl_flow_reserve(&flow, (uint16_t)handle, 1));
  assert(hci_acl_flow_reserve(&flow, 9, 1) == -ENOMEM &&
         flow.available_packets == 12);

  /* A defensive overflow check must leave the existing accounting intact. */
  memset(&flow, 0, sizeof(flow));
  assert(!hci_acl_flow_initialize(&flow, 3));
  assert(!hci_acl_flow_reserve(&flow, 1, 2));
  flow.slots[0].pending = UINT16_MAX;
  flow.available_packets = 1;
  assert(hci_acl_flow_reserve(&flow, 1, 1) == -EOVERFLOW);
  assert(flow.available_packets == 1 && !flow.slots[1].active &&
         flow.slots[0].pending == UINT16_MAX);

  const uint8_t malformed_length[] = {1, 1, 0, 1, 0, 0};
  make_event(&event, malformed_length, sizeof(malformed_length));
  memset(&flow, 0, sizeof(flow));
  assert(!hci_acl_flow_initialize(&flow, 1));
  assert(!hci_acl_flow_reserve(&flow, 1, 1));
  count = 99;
  assert(hci_acl_flow_complete(&flow, &event, &count) == -EPROTO &&
         count == 99 && flow.available_packets == 0 &&
         flow.slots[0].pending == 1);
  event.event = HCI_EVENT_COMMAND_STATUS;
  assert(hci_acl_flow_complete(&flow, &event, &count) == -ENOMSG &&
         flow.slots[0].pending == 1);
  assert(hci_acl_flow_complete(NULL, &event, &count) == -EINVAL);
  assert(hci_acl_flow_complete(&flow, NULL, &count) == -EINVAL);
  assert(hci_acl_flow_complete(&flow, &event, NULL) == -EINVAL);
  assert(hci_acl_flow_pending(NULL, 1, &pending) == -EINVAL);
  assert(hci_acl_flow_pending(&flow, 1, NULL) == -EINVAL);
  assert(hci_acl_flow_pending(&flow, 0x1000, &pending) == -EINVAL);
  assert(hci_acl_flow_forget(&flow, 0x1000) == -EINVAL);
  puts("HCI ACL flow control tests passed.");
  return 0;
}
