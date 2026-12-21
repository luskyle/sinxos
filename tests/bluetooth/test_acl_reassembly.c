/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_acl_reassembly.h"

static void packet(struct hci_h4_acl_packet_s *p, uint16_t handle,
                   uint8_t pb, const uint8_t *bytes, unsigned int length)
{
  assert(length <= sizeof(p->payload));
  memset(p, 0, sizeof(*p));
  p->handle = handle; p->pb = pb; p->length = (uint16_t)length;
  memcpy(p->payload, bytes, length);
}

int main(void)
{
  struct hci_acl_reassembly_s state;
  struct hci_h4_acl_packet_s p;
  struct hci_acl_reassembly_result_s result, sentinel;
  memset(&sentinel, 0xa5, sizeof(sentinel));
  const uint8_t complete[] =
    {3, 0, 0x40, 0, 0xaa, 0xbb, 0xcc};
  hci_acl_reassembly_begin(&state);
  packet(&p, 0x123, HCI_ACL_PB_FIRST, complete, sizeof(complete));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 1);
  assert(result.handle == 0x123 && result.connection_channel == 0x0040 &&
         result.payload_length == 3 && result.pdu_length == 7 &&
         result.payload[0] == 0xaa && result.payload[2] == 0xcc);

  packet(&p, 1, HCI_ACL_PB_FIRST_FLUSHABLE, complete,
         sizeof(complete));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 1);
  packet(&p, 1, HCI_ACL_PB_COMPLETE, complete, sizeof(complete));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 1);

  const uint8_t first[] = {6, 0, 0x41, 0, 1, 2};
  const uint8_t second[] = {3, 4, 5, 6};
  hci_acl_reassembly_begin(&state);
  packet(&p, 0x111, HCI_ACL_PB_FIRST, first, sizeof(first));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 0);
  packet(&p, 0x222, HCI_ACL_PB_FIRST, first, sizeof(first));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 0);
  packet(&p, 0x222, HCI_ACL_PB_CONTINUATION, second, sizeof(second));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 1 &&
         result.handle == 0x222);
  packet(&p, 0x111, HCI_ACL_PB_CONTINUATION, second, sizeof(second));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 1 &&
         result.handle == 0x111 && result.connection_channel == 0x0041 &&
         result.payload[0] == 1 && result.payload[5] == 6);

  const uint8_t one[] = {5}; /* Length 5, total PDU 9: one-byte start. */
  const uint8_t rest[] = {0, 0, 0x12, 0x34, 0x55, 0x66, 0x77, 0x88};
  hci_acl_reassembly_begin(&state);
  packet(&p, 7, HCI_ACL_PB_FIRST, one, sizeof(one));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 0);
  packet(&p, 7, HCI_ACL_PB_CONTINUATION, rest, sizeof(rest));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 1 &&
         result.payload_length == 5 && result.payload[4] == 0x88);

  /* A new start replaces an incomplete PDU for the same handle. */
  hci_acl_reassembly_begin(&state);
  packet(&p, 9, HCI_ACL_PB_FIRST, first, sizeof(first));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 0);
  packet(&p, 9, HCI_ACL_PB_FIRST, complete, sizeof(complete));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 1 &&
         result.payload[0] == 0xaa);

  packet(&p, 10, HCI_ACL_PB_CONTINUATION, second, sizeof(second));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -EPROTO);
  packet(&p, 10, HCI_ACL_PB_CONTINUATION, second, 0);
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -EINVAL);
  packet(&p, 10, HCI_ACL_PB_FIRST, first, sizeof(first));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 0);
  packet(&p, 10, HCI_ACL_PB_CONTINUATION, second, 0);
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -EINVAL);
  packet(&p, 10, HCI_ACL_PB_CONTINUATION, second, sizeof(second));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -EPROTO);

  const uint8_t too_much[] = {2, 0, 0x40, 0, 1, 2, 3};
  packet(&p, 11, HCI_ACL_PB_FIRST, too_much, sizeof(too_much));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -EPROTO);
  const uint8_t overflow_cont[] = {1, 2, 3, 4, 5};
  packet(&p, 11, HCI_ACL_PB_FIRST, first, sizeof(first));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 0);
  packet(&p, 11, HCI_ACL_PB_CONTINUATION, overflow_cont,
         sizeof(overflow_cont));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -EPROTO);

  const uint8_t huge[] = {0xfd, 7, 0, 0}; /* 2045 payload + 4 > 2048. */
  packet(&p, 12, HCI_ACL_PB_FIRST, huge, sizeof(huge));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -ENOSPC);

  const uint8_t partial[] = {4, 0}; /* total 8 */
  const uint8_t finish4[] = {0, 0x01, 0x00, 0xaa, 0xbb, 0xcc};
  hci_acl_reassembly_begin(&state);
  for (unsigned int handle = 1; handle <= 4; handle++)
    {
      packet(&p, handle, HCI_ACL_PB_FIRST, partial, sizeof(partial));
      assert(hci_acl_reassembly_feed(&state, &p, &result) == 0);
    }
  packet(&p, 5, HCI_ACL_PB_FIRST, partial, sizeof(partial));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -ENOSPC);
  packet(&p, 1, HCI_ACL_PB_CONTINUATION, finish4, sizeof(finish4));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == 1 &&
         result.handle == 1);

  hci_acl_reassembly_begin(&state);
  packet(&p, 13, HCI_ACL_PB_COMPLETE, first, sizeof(first));
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -EPROTO);
  packet(&p, 13, HCI_ACL_PB_FIRST, first, 0);
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -EPROTO);
  packet(&p, 13, HCI_ACL_PB_FIRST, first, sizeof(first));
  p.pb = 4;
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -EINVAL);
  packet(&p, 13, HCI_ACL_PB_FIRST, first, sizeof(first));
  p.length = HCI_H4_ACL_MAX_PAYLOAD + 1;
  assert(hci_acl_reassembly_feed(&state, &p, &result) == -EINVAL);

  result = sentinel;
  assert(hci_acl_reassembly_feed(NULL, &p, &result) == -EINVAL);
  assert(hci_acl_reassembly_feed(&state, NULL, &result) == -EINVAL);
  packet(&p, 1, HCI_ACL_PB_FIRST, partial, sizeof(partial));
  assert(hci_acl_reassembly_feed(&state, &p, NULL) == -EINVAL);
  assert(!memcmp(&result, &sentinel, sizeof(result)));
  hci_acl_reassembly_begin(NULL);
  puts("HCI ACL reassembly tests passed.");
  return 0;
}
