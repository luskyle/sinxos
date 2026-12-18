/****************************************************************************
 * tests/usb/test_usb_hid_config.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define main usb_bulk_configuration_main
#include "test_usb_config.c"
#undef main
#include <stdbool.h>

static struct usb_hid_boot_match_s hid_match;
static unsigned int valid_hid;
static unsigned int invalid_hid;
static unsigned int hid_read_faults;
static unsigned int hid_fuzz;

static void hid_interface(unsigned int number, unsigned int alternate,
                            unsigned int protocol, bool output)
{
  uint8_t d[] = { 9, 4, number, alternate, output ? 2 : 1, 3, 1, protocol, 0,
                  9, 0x21, 0x11, 1, 0, 1, 0x22, 63, 0,
                  7, 5, 0x81, 3, 8, 0, 10 };
  append(d, sizeof(d));
  if (output)
    {
      uint8_t ep[] = { 7, 5, 1, 3, 8, 0, 10 };
      append(ep, sizeof(ep));
    }
}

static void hid_basic(unsigned int s, unsigned int protocol, bool output)
{
  start(s, 1);
  hid_match = (struct usb_hid_boot_match_s){ USB_CONFIG_ANY_INTERFACE, protocol };
  hid_interface(255u, 0, protocol, output);
  seal();
}

static struct usb_hid_boot_interface_s hid_parse(int expected)
{
  struct usb_hid_boot_interface_s selected, before;
  memset(&selected, 0xa5, sizeof(selected)); before = selected;
  uint8_t original[sizeof(bytes)]; memcpy(original, bytes, sizeof(bytes));
  int result = usb_config_select_hid_boot(bytes, used, speed, &hid_match, &selected);
  if (result != expected)
    { fprintf(stderr, "HID case%u expected%d result%d\n", valid_hid + invalid_hid, expected, result); }
  assert(result == expected && !memcmp(original, bytes, sizeof(bytes)));
  if (result == 0)
    {
      assert(selected.configuration_value == 7u && selected.in_address == 0x81u &&
             selected.protocol == hid_match.protocol && selected.attributes == 0xe0u &&
             selected.max_power_ma == 250u && selected.report_descriptor_length == 63u);
      valid_hid++;
    }
  else { assert(!memcmp(&selected, &before, sizeof(selected))); invalid_hid++; }
  return selected;
}

static void descriptors(void)
{
  for (unsigned int s = 1u; s <= 3u; s++)
    for (unsigned int protocol = 1u; protocol <= 2u; protocol++)
      for (unsigned int out = 0; out < 2u; out++)
        {
          hid_basic(s, protocol, out);
          struct usb_hid_boot_interface_s selected = hid_parse(0);
          assert(selected.interface_number == 255u && selected.in_interval == 10u &&
                 selected.in_max_packet == 8u && selected.out_address == out);
          /* Include LS1..9: USB2 Table9-13 and the xHCI conversion table
           * accept these descriptor values despite section5.7.4's
           * narrower description of LS desired periods.
           */
          for (unsigned int interval = 1; interval <= (s == 3u ? 16u : 255u); interval++)
            {
              bytes[33] = interval;
              assert(hid_parse(0).in_interval == interval);
            }
          for (unsigned int packet = 1; packet <= (s == 2u ? 8u : s == 1u ? 64u : 1024u); packet++)
            {
              bytes[33] = 10u; bytes[31] = packet; bytes[32] = packet >> 8;
              assert(hid_parse(0).in_max_packet == packet);
            }
          hid_basic(s, protocol, out);
          hid_match.interface_number = 254u; hid_parse(-ENODEV);
          hid_match.interface_number = 255u; hid_parse(0);
          hid_match.protocol = protocol == 1u ? 2u : 1u; hid_parse(-ENODEV);
          /* Same endpoint may be shared only by alternate settings of the
           * same interface; every interface still needs alternate zero. */
          hid_basic(s, protocol, out);
          hid_interface(255u, 1u, protocol, out); seal(); hid_parse(0);
          hid_basic(s, protocol, out);
          hid_interface(254u, 0, protocol, out); bytes[4] = 2u;
          bytes[used - (out ? 14u : 7u) + 2u] = 0x82u;
          if (out) { bytes[used - 7u + 2u] = 2u; }
          seal(); hid_parse(-EEXIST);
          hid_match.interface_number = 254u;
          struct usb_hid_boot_interface_s result;
          assert(usb_config_select_hid_boot(bytes, used, speed, &hid_match, &result) == 0 &&
                 result.in_address == 0x82u && result.interface_number == 254u);
          valid_hid++;
          /* Metadata from another class is opaque; it must not be treated
           * as a HID descriptor just because it has the same type byte. */
          hid_basic(s, protocol, out);
          uint8_t other[] = { 9, 4, 17, 0, 0, 0xff, 0, 0, 0, 2, 0x21 };
          append(other, sizeof(other)); bytes[4] = 2; seal(); hid_parse(0);
        }
  for (unsigned int burst = 1; burst <= 2u; burst++)
    for (unsigned int packet = burst == 1u ? 513u : 683u; packet <= 1024u; packet++)
      {
        hid_basic(3, 1, false);
        unsigned int wmax = packet | (burst << 11);
        bytes[31] = wmax; bytes[32] = wmax >> 8; bytes[33] = 1u;
        assert(hid_parse(0).in_max_packet == wmax);
      }
}

static void malformed(void)
{
  for (unsigned int s = 1; s <= 3u; s++)
    for (unsigned int protocol = 1; protocol <= 2u; protocol++)
      for (unsigned int mode = 0; mode < 31u; mode++)
        {
          hid_basic(s, protocol, false);
          int expected = -EPROTO;
          switch (mode)
            {
              case 0: bytes[18] = 8; break;
              case 1: bytes[23] = 0; break;
              case 2: bytes[23] = 2; break;
              case 3: bytes[24] = 0x23; break;
              case 4: bytes[25] = 0; break;
              case 5: bytes[20] = 0x1a; break;
              case 6: bytes[20] = 0x12; expected = -ENOTSUP; break;
              case 7: bytes[19] = 0xff; break;
              case 8: bytes[28] = 0x21; break;
              case 9: bytes[29] = 0x80; break;
              case 10: bytes[29] = 0x91; break;
              case 11: bytes[30] = 7; break;
              case 12: bytes[31] = bytes[32] = 0; break;
              case 13: bytes[32] = 0x80; break;
              case 14: bytes[31] = 0; bytes[32] = 0x1c; bytes[33] = 1; break;
              case 15: bytes[33] = 0; break;
              case 16: bytes[31] = 9; if (s != 2u) { expected = 0; } break;
              case 17: bytes[31] = 65; if (s == 3u) { expected = 0; } break;
              case 18: bytes[32] = 8; break;
              case 19: bytes[33] = 17; if (s != 3u) { expected = 0; } break;
              case 20: bytes[13] = 2; break;
              case 21: bytes[13] = 0; break;
              case 22: bytes[12] = 1; break;
              case 23: bytes[15] = 0; expected = -ENODEV; break;
              case 24: bytes[18] = 2; bytes[20] = 7; break;
              case 25: used--; seal(); break;
              case 26: bytes[4] = 2; break;
              case 27: hid_interface(255, 0, protocol, false); seal(); break;
              case 28: hid_interface(254, 0, protocol, false); bytes[4] = 2; seal(); break;
              case 29: bytes[30] = 2; if (s == 1u) { expected = -ENOTSUP; } break;
              case 30: bytes[31] = 0; bytes[32] = 4; if (s == 3u) { expected = 0; } break;
            }
          hid_parse(expected);
        }
  hid_basic(1, 1, false);
  uint8_t hid_descriptor[9];
  memcpy(hid_descriptor, bytes + 18, sizeof(hid_descriptor));
  memmove(bytes + 18, bytes + 27, 7u);
  memcpy(bytes + 25, hid_descriptor, sizeof(hid_descriptor));
  hid_parse(-EPROTO); /* HID must precede its endpoints, not just exist. */
  hid_basic(1, 1, false);
  hid_interface(254u, 0, 1u, false);
  bytes[4] = 2u; bytes[used - 5u] = 0x82u;
  bytes[34u + 11u] = 0x12u; /* Second matching HID version1.12 unsupported. */
  seal(); hid_parse(-EEXIST); /* Do not silently choose the supported one. */
  hid_basic(1, 1, false);
  const uint8_t physical[] = { 12, 0x21, 0x11, 1, 0, 2, 0x22, 63, 0, 0x23, 1, 0 };
  memmove(bytes + 18 + sizeof(physical), bytes + 27, 7);
  memcpy(bytes + 18, physical, sizeof(physical)); used += 3; seal(); hid_parse(0);
  bytes[27] = 0x24; hid_parse(-ENOTSUP);
  bytes[28] = 0; hid_parse(-EPROTO);
  struct usb_hid_boot_interface_s output;
  assert(usb_config_select_hid_boot(NULL, used, 1, &hid_match, &output) == -EINVAL);
  assert(usb_config_select_hid_boot(bytes, used, 1, NULL, &output) == -EINVAL);
  assert(usb_config_select_hid_boot(bytes, used, 1, &hid_match, NULL) == -EINVAL);
  hid_match.protocol = 0;
  assert(usb_config_select_hid_boot(bytes, used, 1, &hid_match, &output) == -EINVAL);
  hid_match.protocol = 1; hid_match.interface_number = 257;
  assert(usb_config_select_hid_boot(bytes, used, 1, &hid_match, &output) == -EINVAL);
  invalid_hid += 5;
}

static void reading(void)
{
  for (unsigned int s = 1; s <= 3; s++)
    for (unsigned int protocol = 1; protocol <= 2; protocol++)
      {
        hid_basic(s, protocol, true);
        uint8_t buffer[256];
        struct usb_hid_boot_interface_s selected, before;
        memset(&before, 0xa5, sizeof(before));
        struct reader_s reader;
        struct usb_config_control_s ctl = { read_transfer, &reader };
        for (unsigned int index = 0; index <= 255; index += 5)
          {
            reader = (struct reader_s){ .descriptor_index = index };
            assert(usb_config_read_hid_boot(&ctl, index, buffer, sizeof(buffer), s,
                                             &hid_match, &selected) == 0);
            assert(reader.calls == 2 && selected.interface_number == 255 &&
                   selected.configuration_value == 7); valid_hid++;
          }
        for (unsigned int point = 1; point <= 2; point++)
          for (unsigned int mode = 0; mode < (point == 1 ? 6u : 15u); mode++)
            {
              reader = (struct reader_s){ .fail_at = point, .mode = mode };
              selected = before;
              int expected = mode == 0 ? -ETIMEDOUT : mode == 1 ? -EPIPE :
                             mode == 2 ? -EIO : -EPROTO;
              assert(usb_config_read_hid_boot(&ctl, 0, buffer, sizeof(buffer), s,
                                               &hid_match, &selected) == expected);
              assert(reader.calls == point && !memcmp(&before, &selected, sizeof(before)));
              hid_read_faults++;
            }
        for (unsigned int capacity = 0; capacity < used; capacity++)
          {
            reader = (struct reader_s){ 0 }; selected = before;
            assert(usb_config_read_hid_boot(&ctl, 0, buffer, capacity, s,
                                 &hid_match, &selected) == (capacity < 9u ? -EINVAL : -ENOSPC));
            assert(!memcmp(&before, &selected, sizeof(before))); hid_read_faults++;
          }
      }
}

static void fuzz_hid(void)
{
  struct usb_hid_boot_interface_s selected, before;
  memset(&before, 0xa5, sizeof(before));
  for (unsigned int n = 0; n < 40000; n++)
    {
      hid_basic(n % 3 + 1, n % 2 + 1, n & 1);
      unsigned int changes = n % 7 + 1;
      for (unsigned int i = 0; i < changes; i++)
        { bytes[random_u32() % used] ^= (uint8_t)(1u << (random_u32() % 8)); }
      selected = before;
      int result = usb_config_select_hid_boot(bytes, used, speed, &hid_match, &selected);
      if (result != 0) { assert(!memcmp(&before, &selected, sizeof(before))); }
      else
        {
          assert(selected.in_address & 128u);
          assert(selected.in_interval && selected.in_max_packet && selected.report_descriptor_length);
        }
      hid_fuzz++;
    }
}

int main(void)
{
  descriptors(); malformed(); reading(); fuzz_hid();
  printf("USB HID boot configuration passed: %u valid, %u rejects, %u read faults, %u malformed inputs\n",
           valid_hid, invalid_hid, hid_read_faults, hid_fuzz);
  return 0;
}
