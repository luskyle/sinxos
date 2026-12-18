/****************************************************************************
 * tests/wireless/test_bdc.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/wireless/bcmf_bdc.h"

static void be16(uint8_t *p, uint16_t value)
{
  p[0] = value >> 8;
  p[1] = value;
}

static void be32(uint8_t *p, uint32_t value)
{
  p[0] = value >> 24;
  p[1] = value >> 16;
  p[2] = value >> 8;
  p[3] = value;
}

static void event_packet(uint8_t *p)
{
  memset(p, 0, 96);
  be16(p + 12, 0x886c);
  be16(p + 14, 0x8001);
  memcpy(p + 19, "\x00\x10\x18", 3);
  be16(p + 22, 1);
  be16(p + 24, 2);
  be16(p + 26, 0x1234);
  be32(p + 28, 26);
  be32(p + 32, 0x11223344);
  be32(p + 36, 0x55667788);
  be32(p + 40, 0x99aabbcc);
  be32(p + 44, 5);
  memcpy(p + 48, "\x02\x12\x34\x56\x78\x9a", 6);
  memcpy(p + 54, "abcdefghijklmnop", 16);
  memcpy(p + 72, "hello", 5);
}

int main(void)
{
  uint8_t packet[96];
  uint8_t bdc[108];
  uint8_t data[1600];
  uint8_t before[1600];
  struct bcmf_bdc_view_s view;
  struct bcmf_bdc_view_s old_view;
  struct bcmf_event_s event;
  struct bcmf_event_s old_event;
  size_t length;

  event_packet(packet);
  memset(bdc, 0, sizeof(bdc));
  bdc[0] = 0x24;
  bdc[1] = 0xf5;
  bdc[3] = 2;
  memcpy(bdc + 12, packet, sizeof(packet));
  assert(bcmf_bdc_decode(bdc, sizeof(bdc), &view) == 0);
  assert(view.frame == bdc + 12 && view.length == 96 && view.priority == 5);
  assert(view.interface == 0 && view.checksum_good);
  assert(bcmf_event_decode(view.frame, view.length, &event) == 0);
  assert(event.version == 2 && event.flags == 0x1234 && event.code == 26);
  assert(event.status == 0x11223344 && event.reason == 0x55667788);
  assert(event.auth_type == 0x99aabbcc && event.data_length == 5);
  assert(event.address[5] == 0x9a && event.interface == 0);
  assert(event.interface_name[16] == 0 && memcmp(event.data, "hello", 5) == 0);

  old_view = view;
  for (unsigned int fault = 0; fault < 4; fault++)
    {
      uint8_t bad[108];
      int ret;

      memcpy(bad, bdc, sizeof(bad));
      if (fault == 0) bad[0] = 0x10;
      if (fault == 1) bad[2] = 1;
      if (fault == 2) bad[3] = 255;
      ret = bcmf_bdc_decode(bad, fault == 3 ? 25 : sizeof(bad), &view);
      assert(ret == (fault == 1 ? -ENOTSUP : -EPROTO));
      assert(memcmp(&view, &old_view, sizeof(view)) == 0);
    }

  assert(bcmf_bdc_decode(bdc, 3, &view) == -EPROTO);
  assert(bcmf_bdc_decode(NULL, 3, &view) == -EINVAL);

  old_event = event;
  for (unsigned int fault = 0; fault < 8; fault++)
    {
      uint8_t bad[96];
      int ret;

      memcpy(bad, packet, sizeof(bad));
      if (fault == 0) bad[12] ^= 1;
      if (fault == 1) bad[14] ^= 1;
      if (fault == 2) bad[19] ^= 1;
      if (fault == 3) bad[23] = 2;
      if (fault == 4) be16(bad + 24, 3);
      if (fault == 5) be32(bad + 44, UINT32_MAX);
      if (fault == 6) bad[70] = 1;
      ret = bcmf_event_decode(bad, fault == 7 ? 71 : sizeof(bad), &event);
      assert(ret == (fault == 6 ? -ENOTSUP : -EPROTO));
      assert(memcmp(&event, &old_event, sizeof(event)) == 0);
    }

  memset(data, 0x5a, sizeof(data));
  memcpy(before, data, sizeof(data));
  assert(bcmf_bdc_encode(data, 1518, 7, data, sizeof(data), &length) == 0);
  assert(length == 1522 && data[0] == 0x20 && data[1] == 7);
  assert(data[2] == 0 && data[3] == 0);
  assert(memcmp(data + 4, before, 1518) == 0);
  memcpy(before, data, sizeof(data));
  assert(bcmf_bdc_encode(packet, 96, 0, data, 99, &length) == -EMSGSIZE);
  assert(length == 0 && memcmp(data, before, sizeof(data)) == 0);
  assert(bcmf_bdc_encode(packet, SIZE_MAX, 0, data, 1600, &length) == -EINVAL);
  assert(bcmf_bdc_encode(packet, 13, 0, data, 1600, &length) == -EINVAL);
  assert(bcmf_bdc_encode(packet, 96, 8, data, 1600, &length) == -EINVAL);
  assert(bcmf_bdc_encode(NULL, 96, 0, data, 1600, &length) == -EINVAL);
  assert(length == 0 && memcmp(data, before, sizeof(data)) == 0);
  puts("BDC framing and bounded BE event decoding tests passed");
  return 0;
}
