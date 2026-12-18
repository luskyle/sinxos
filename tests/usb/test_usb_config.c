/****************************************************************************
 * tests/usb/test_usb_config.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/usb/usb_config.h"

static uint8_t bytes[USB_CONFIG_MAX_LENGTH + 2u];
static size_t used;
static unsigned int speed;
static unsigned int successes;
static unsigned int rejections;
static unsigned int read_faults;
static unsigned int fuzz_cases;
static struct usb_bulk_match_s match = { USB_CONFIG_ANY_INTERFACE, 8, 6, 0x50 };

static void append(const uint8_t *data, size_t length)
{
  assert(used + length <= sizeof(bytes));
  memcpy(bytes + used, data, length);
  used += length;
}

static void interface(unsigned int number, unsigned int alternate,
                        unsigned int endpoints, unsigned int class_code)
{
  uint8_t d[] = { 9, 4, number, alternate, endpoints, class_code, 6, 0x50, 0 };
  append(d, sizeof(d));
}

static void endpoint(unsigned int address, unsigned int type,
                       unsigned int packet)
{
  uint8_t d[] = { 7, 5, address, type, packet, packet >> 8, 0 };
  append(d, sizeof(d));
}

static void start(unsigned int operating_speed, unsigned int count)
{
  const uint8_t header[] = { 9, 2, 0, 0, count, 7, 0, 0xe0, 125 };
  memset(bytes, 0, sizeof(bytes));
  used = 0;
  speed = operating_speed;
  match = (struct usb_bulk_match_s){ USB_CONFIG_ANY_INTERFACE, 8, 6, 0x50 };
  append(header, sizeof(header));
}

static void pair(unsigned int number, unsigned int alternate)
{
  interface(number, alternate, 2, 8);
  endpoint(0x8f, 2, speed == 3u ? 512u : 64u);
  endpoint(1, 2, speed == 3u ? 512u : 16u);
}

static void seal(void)
{
  bytes[2] = used;
  bytes[3] = used >> 8;
}

static void basic(unsigned int operating_speed)
{
  start(operating_speed, 1);
  pair(255, 0);
  seal();
}

static struct usb_bulk_interface_s parse(int expected)
{
  struct usb_bulk_interface_s result;
  struct usb_bulk_interface_s before;
  memset(&result, 0xa5, sizeof(result));
  before = result;
  int ret = usb_config_select_bulk(bytes, used, speed, &match, &result);
  if (ret != expected)
    {
      fprintf(stderr, "parse #%u length=%zu expected=%d got=%d\n",
              successes + rejections, used, expected, ret);
    }
  assert(ret == expected);
  if (expected == 0)
    {
      assert(result.configuration_value == bytes[5]);
      assert(result.alternate_setting == 0 && result.in_address == 0x8f &&
             result.out_address == 1 && result.max_power_ma == 250 &&
             result.attributes == 0xe0);
      assert(result.in_max_packet == (speed == 3u ? 512u : 64u));
      assert(result.out_max_packet == (speed == 3u ? 512u : 16u));
      successes++;
    }
  else
    {
      assert(!memcmp(&result, &before, sizeof(result)));
      rejections++;
    }
  return result;
}

static void check_valid(void)
{
  for (unsigned int s = 1u; s <= 3u; s += 2u)
    {
      basic(s);
      assert(parse(0).interface_number == 255);
      bytes[5] = 255;
      parse(0);
      /* Descriptors are unaligned and input bytes are not modified. */
      memmove(bytes + 1, bytes, used);
      struct usb_bulk_interface_s selected;
      uint8_t saved[32];
      assert(used == sizeof(saved));
      memcpy(saved, bytes + 1, used);
      assert(usb_config_select_bulk(bytes + 1, used, s, &match, &selected) == 0);
      assert(!memcmp(saved, bytes + 1, used));
      successes++;
    }
  for (unsigned int packet = 8; packet <= 64u; packet *= 2u)
    {
      basic(1);
      bytes[22] = packet; /* IN max packet. */
      struct usb_bulk_interface_s result;
      assert(usb_config_select_bulk(bytes, used, speed, &match, &result) == 0);
      assert(result.in_max_packet == packet);
      successes++;
    }
  /* Unknown class/vendor descriptors and extended standard descriptors
   * remain in the bounded walk. Reserved endpoint attributes are ignored.
   */
  start(3, 1);
  append((uint8_t[]){ 8, 11, 0, 1, 8, 6, 0x50, 0 }, 8);
  append((uint8_t[]){ 11, 4, 17, 0, 2, 8, 6, 0x50, 0, 0xaa, 0xbb }, 11);
  append((uint8_t[]){ 5, 0x24, 9, 8, 7 }, 5);
  append((uint8_t[]){ 9, 5, 1, 0xfe, 0, 2, 255, 8, 9 }, 9);
  endpoint(0x8f, 0xfe, 512);
  append((uint8_t[]){ 2, 0xff }, 2);
  seal();
  assert(parse(0).interface_number == 17);

  /* Reused addresses across alternates of one interface are legal, and
   * alternates need not be consecutive or encountered after default zero.
   */
  start(1, 2);
  pair(17, 9);
  interface(200, 0, 1, 3);
  endpoint(0x82, 3, 8);
  pair(17, 0);
  pair(17, 255);
  seal();
  assert(parse(0).interface_number == 17);
  match.interface_number = 17;
  parse(0);
  match.interface_number = 200;
  parse(-ENODEV);
  match.interface_number = USB_CONFIG_ANY_INTERFACE;
  match.protocol = 0x62;
  parse(-ENODEV);
  match.protocol = 0x50; match.subclass = 5;
  parse(-ENODEV);
  match.subclass = 6; match.class_code = 7;
  parse(-ENODEV);

  /* Exactly at the profile's size limit, including a two-byte tail. */
  basic(3);
  while (used < USB_CONFIG_MAX_LENGTH)
    {
      size_t size = USB_CONFIG_MAX_LENGTH - used;
      if (size > 255u) { size = 254u; }
      if (USB_CONFIG_MAX_LENGTH - used - size == 1u) { size--; }
      assert(size >= 2u);
      bytes[used] = size;
      bytes[used + 1u] = 0xff;
      used += size;
    }
  seal();
  parse(0);
}

static void check_rejections(void)
{
  for (size_t length = 0; length < 32u; length++)
    {
      basic(3);
      used = length;
      parse(-EPROTO);
    }
  /* Each structural field independently corrupts an otherwise valid set. */
  static const struct { unsigned int offset; uint8_t value; } bad[] =
    {
      { 0, 8 }, { 0, 10 }, { 1, 7 }, { 2, 31 }, { 2, 33 }, { 3, 1 },
      { 4, 0 }, { 4, 2 }, { 5, 0 }, { 7, 0x60 }, { 7, 0xe1 },
      { 9, 0 }, { 9, 1 }, { 9, 8 }, { 9, 255 }, { 12, 1 }, { 13, 1 },
      { 13, 3 }, { 13, 31 }, { 18, 0 }, { 18, 1 }, { 18, 6 },
      { 18, 255 }, { 20, 0 }, { 20, 0x80 }, { 20, 0xff }, { 20, 1 },
      { 22, 1 }, { 22, 64 }, { 23, 0 }, { 23, 0x12 }, { 23, 0x82 },
      { 25, 6 }, { 27, 0 }, { 29, 1 }
    };
  for (unsigned int i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    {
      basic(3);
      bytes[bad[i].offset] = bad[i].value;
      parse(-EPROTO);
    }
  for (unsigned int type = 1; type <= 7u; type++)
    {
      if (type == 4u || type == 5u) { continue; }
      basic(3);
      append((uint8_t[]){ 2, type }, 2);
      seal();
      parse(-EPROTO);
    }
  basic(3);
  append((uint8_t[]){ 1 }, 1); seal(); parse(-EPROTO);
  basic(3);
  append((uint8_t[]){ 0, 0xff }, 2); seal(); parse(-EPROTO);
  basic(3);
  append((uint8_t[]){ 3, 0xff }, 2); seal(); parse(-EPROTO);
  /* A valid candidate cannot hide a corrupt later interface or endpoint. */
  basic(3);
  interface(7, 0, 1, 3); seal(); parse(-EPROTO);
  basic(3);
  endpoint(0x83, 3, 8); seal(); parse(-EPROTO);
  start(3, 1);
  endpoint(0x81, 2, 512); pair(0, 0); seal(); parse(-EPROTO);
  start(3, 1);
  pair(5, 0); pair(5, 0); seal(); parse(-EPROTO);
  start(3, 1);
  pair(5, 0); pair(5, 1); pair(5, 1); seal(); parse(-EPROTO);
  start(3, 2);
  pair(5, 0); pair(8, 0); seal(); parse(-EPROTO); /* Shared across interfaces. */
  start(3, 2);
  pair(5, 0); interface(8, 0, 1, 3); endpoint(0x81, 0, 64);
  seal(); parse(-EPROTO); /* Control aliases both EP1 directions. */
  start(3, 2);
  pair(5, 0); interface(8, 1, 0, 3); seal(); parse(-EPROTO); /* No default. */

  /* Unambiguous class match still needs exactly the supported bulk pair. */
  start(3, 1);
  interface(3, 0, 0, 8); seal(); parse(-ENOTSUP);
  start(3, 1);
  interface(3, 0, 2, 8); endpoint(0x81, 2, 512); endpoint(0x82, 2, 512);
  seal(); parse(-ENOTSUP);
  start(3, 1);
  interface(3, 0, 3, 8); endpoint(0x8f, 2, 512); endpoint(1, 2, 512);
  endpoint(0x82, 3, 8); seal(); parse(-ENOTSUP);
  basic(3); bytes[21] = 3; parse(-ENOTSUP);
  basic(3); bytes[12] = 1; /* Class only in alternate one. */
  interface(255, 0, 0, 3); seal(); parse(-ENODEV);

  /* Two matching interfaces have disjoint endpoints but need explicit choice. */
  start(3, 2);
  pair(5, 0); interface(9, 0, 2, 8);
  endpoint(0x83, 2, 512); endpoint(4, 2, 512); seal();
  parse(-EEXIST);
  match.interface_number = 5;
  assert(parse(0).interface_number == 5);
  match.interface_number = 9;
  struct usb_bulk_interface_s selected;
  assert(usb_config_select_bulk(bytes, used, speed, &match, &selected) == 0);
  assert(selected.interface_number == 9 && selected.in_address == 0x83 &&
         selected.out_address == 4);
  successes++;
  match.interface_number = 10;
  parse(-ENODEV);

  basic(3); bytes[2] = 1; bytes[3] = 16; parse(-E2BIG);
  basic(3); used = USB_CONFIG_MAX_LENGTH + 1u; parse(-E2BIG);
  for (unsigned int s = 0; s < 6u; s++)
    {
      if (s == 1u || s == 3u) { continue; }
      basic(3); speed = s; parse(-ENOTSUP);
    }
  basic(3);
  match.interface_number = 257;
  parse(-EINVAL);
  match.interface_number = USB_CONFIG_ANY_INTERFACE;
  assert(usb_config_select_bulk(NULL, used, 3, &match, &selected) == -EINVAL);
  assert(usb_config_select_bulk(bytes, used, 3, NULL, &selected) == -EINVAL);
  assert(usb_config_select_bulk(bytes, used, 3, &match, NULL) == -EINVAL);
}

struct reader_s
{
  unsigned int calls;
  unsigned int fail_at;
  unsigned int mode;
  unsigned int descriptor_index;
};

static int read_transfer(void *context, uint8_t request_type, uint8_t request,
                           uint16_t value, uint16_t index, void *buffer,
                           size_t length, size_t *transferred)
{
  struct reader_s *reader = context;
  assert(reader && request_type == 0x80 && request == 6 &&
         value == (0x0200u | reader->descriptor_index) && index == 0);
  reader->calls++;
  assert(reader->calls <= 2u && length == (reader->calls == 1u ? 9u : used));
  memcpy(buffer, bytes, length);
  *transferred = length;
  if (reader->fail_at == reader->calls)
    {
      if (reader->mode == 0) { return -ETIMEDOUT; }
      if (reader->mode == 1) { return -EPIPE; }
      if (reader->mode == 2) { return 1; }
      if (reader->mode == 3) { *transferred = length - 1u; }
      if (reader->mode == 4) { *transferred = length + 1u; }
      if (reader->mode == 5) { *transferred = 0; }
      if (reader->mode >= 6u)
        {
          assert(reader->calls == 2u && reader->mode < 15u);
          ((uint8_t *)buffer)[reader->mode - 6u] ^= 1u;
        }
    }
  return 0;
}

static void check_reader(void)
{
  uint8_t workspace[USB_CONFIG_MAX_LENGTH];
  struct usb_bulk_interface_s result;
  struct usb_bulk_interface_s before;
  struct reader_s reader = { 0 };
  struct usb_config_control_s control = { read_transfer, &reader };
  basic(3);
  memset(&result, 0xa5, sizeof(result)); before = result;
  for (unsigned int index = 0; index <= 255u; index += 5u)
    {
      reader = (struct reader_s){ .descriptor_index = index };
      assert(usb_config_read_bulk(&control, index, workspace, sizeof(workspace),
                                   3, &match, &result) == 0);
      assert(reader.calls == 2u && result.configuration_value == 7u &&
             result.interface_number == 255u);
      successes++;
    }
  for (unsigned int point = 1; point <= 2u; point++)
    for (unsigned int mode = 0; mode < (point == 1u ? 6u : 15u); mode++)
      {
        reader = (struct reader_s){ .fail_at = point, .mode = mode };
        result = before;
        int error = mode == 0 ? -ETIMEDOUT : mode == 1 ? -EPIPE :
                    mode == 2 ? -EIO : -EPROTO;
        assert(usb_config_read_bulk(&control, 0, workspace, sizeof(workspace),
                                     3, &match, &result) == error);
        assert(reader.calls == point && !memcmp(&before, &result, sizeof(result)));
        read_faults++;
      }
  for (size_t capacity = 0; capacity < 32u; capacity++)
    {
      reader = (struct reader_s){ 0 }; result = before;
      int error = capacity < 9u ? -EINVAL : -ENOSPC;
      assert(usb_config_read_bulk(&control, 0, workspace, capacity, 3, &match,
                                   &result) == error);
      assert(reader.calls == (capacity < 9u ? 0u : 1u));
      assert(!memcmp(&before, &result, sizeof(result)));
      read_faults++;
    }
  /* Invalid header/oversized length must stop before a second request. */
  for (unsigned int mode = 0; mode < 3u; mode++)
    {
      basic(3); reader = (struct reader_s){ 0 }; result = before;
      if (mode == 0) { bytes[0] = 8; }
      if (mode == 1) { bytes[5] = 0; }
      if (mode == 2) { bytes[2] = 1; bytes[3] = 16; }
      assert(usb_config_read_bulk(&control, 0, workspace, sizeof(workspace),
                                   3, &match, &result) == (mode == 2u ? -E2BIG : -EPROTO));
      assert(reader.calls == 1u && !memcmp(&before, &result, sizeof(result)));
      read_faults++;
    }
  basic(3);
  reader = (struct reader_s){ 0 };
  assert(usb_config_read_bulk(&control, 256, workspace, sizeof(workspace),
                               3, &match, &result) == -EINVAL);
  assert(usb_config_read_bulk(&control, 0, workspace, sizeof(workspace),
                               4, &match, &result) == -ENOTSUP);
  assert(usb_config_read_bulk(NULL, 0, workspace, sizeof(workspace),
                               3, &match, &result) == -EINVAL);
  struct usb_config_control_s absent = { 0 };
  assert(usb_config_read_bulk(&absent, 0, workspace, sizeof(workspace),
                               3, &match, &result) == -EINVAL);
  assert(usb_config_read_bulk(&control, 0, NULL, sizeof(workspace),
                               3, &match, &result) == -EINVAL);
  assert(usb_config_read_bulk(&control, 0, workspace, sizeof(workspace),
                               3, NULL, &result) == -EINVAL);
  assert(usb_config_read_bulk(&control, 0, workspace, sizeof(workspace),
                               3, &match, NULL) == -EINVAL);
  assert(usb_config_read_bulk(&control, 0, (void *)(UINTPTR_MAX - 3u),
                               sizeof(workspace), 3, &match, &result) == -EINVAL);
  match.interface_number = 257;
  assert(usb_config_read_bulk(&control, 0, workspace, sizeof(workspace),
                               3, &match, &result) == -EINVAL);
  assert(!reader.calls);
  basic(3);
  interface(8, 0, 1, 3); seal();
  result = before;
  assert(usb_config_read_bulk(&control, 0, workspace, sizeof(workspace),
                               3, &match, &result) == -EPROTO);
  assert(reader.calls == 2u && !memcmp(&before, &result, sizeof(result)));
  read_faults++;
}

static uint32_t random_state = 0x243f6a88u;
static uint32_t random_u32(void)
{
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state;
}

static void check_fuzz(void)
{
  struct usb_bulk_interface_s result;
  struct usb_bulk_interface_s before;
  uint8_t original[sizeof(bytes)];
  for (unsigned int n = 0; n < 40000u; n++)
    {
      basic(n & 1u ? 1u : 3u);
      if (n & 2u)
        {
          used = random_u32() % sizeof(bytes);
          for (size_t i = 0; i < used; i++) { bytes[i] = random_u32(); }
        }
      else
        {
          for (unsigned int i = 0; i <= n % 7u; i++)
            { bytes[random_u32() % used] = random_u32(); }
        }
      memcpy(original, bytes, sizeof(bytes));
      memset(&result, 0xa5, sizeof(result)); before = result;
      /* Exact allocation makes reads past the declared length visible to
       * ASan even when the malformed buffer ends in a partial descriptor.
       */
      uint8_t *guarded = malloc(used ? used : 1u);
      assert(guarded);
      memcpy(guarded, bytes, used);
      int ret = usb_config_select_bulk(guarded, used, speed, &match, &result);
      if (ret != 0) { assert(!memcmp(&result, &before, sizeof(result))); }
      else
        {
          assert(used >= 9u && used <= USB_CONFIG_MAX_LENGTH);
          assert(result.configuration_value && result.alternate_setting == 0);
          assert(result.in_address & 0x80u);
          assert(result.out_address && !(result.out_address & 0x80u));
        }
      assert(!memcmp(original, bytes, sizeof(bytes)));
      assert(!memcmp(guarded, bytes, used));
      free(guarded);
      fuzz_cases++;
    }
}

int main(void)
{
  check_valid();
  check_rejections();
  check_reader();
  check_fuzz();
  printf("USB configuration selection passed: %u valid, %u structural/profile "
         "rejections, %u read faults, %u deterministic malformed inputs; "
         "complete-set/alternate/ownership/ambiguity/header stability verified.\n",
         successes, rejections, read_faults, fuzz_cases);
  return 0;
}
