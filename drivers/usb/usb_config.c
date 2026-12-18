/****************************************************************************
 * drivers/usb/usb_config.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdbool.h"
#include "sinxos/string.h"

#include "usb_config.h"

#define USB_CONFIG_HEADER_SIZE 9u
#define USB_DESCRIPTOR_CONFIG  2u
#define USB_DESCRIPTOR_INTERFACE 4u
#define USB_DESCRIPTOR_ENDPOINT 5u

struct usb_config_interface_s
{
  struct usb_bulk_interface_s bulk;
  struct usb_hid_boot_interface_s hid;
  unsigned int expected;
  unsigned int endpoints;
  unsigned int bulk_endpoints;
  unsigned int interrupt_endpoints;
  uint32_t addresses;
  bool active;
  bool matches;
  bool hid_class;
  bool hid_descriptor;
  bool hid_unsupported;
};

static uint16_t usb_config_le16(const uint8_t *bytes)
{
  return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static bool usb_config_mark(uint8_t *bits, unsigned int value)
{
  uint8_t mask = (uint8_t)(1u << (value & 7u));
  bool prior = (bits[value / 8u] & mask) != 0;
  bits[value / 8u] |= mask;
  return prior;
}

static int usb_config_header(const uint8_t *bytes, size_t *length)
{
  if (bytes[0] != USB_CONFIG_HEADER_SIZE ||
      bytes[1] != USB_DESCRIPTOR_CONFIG || bytes[4] == 0 || bytes[5] == 0 ||
      (bytes[7] & 0x9fu) != 0x80u)
    {
      return -EPROTO;
    }
  *length = usb_config_le16(bytes + 2);
  if (*length < USB_CONFIG_HEADER_SIZE) { return -EPROTO; }
  return *length > USB_CONFIG_MAX_LENGTH ? -E2BIG : 0;
}

static int usb_config_finish(const struct usb_config_interface_s *interface,
                              struct usb_bulk_interface_s *found,
                              struct usb_hid_boot_interface_s *hid_found,
                              unsigned int *matches, bool *unsupported)
{
  if (!interface->active) { return 0; }
  if (interface->endpoints != interface->expected) { return -EPROTO; }
  if (hid_found != NULL && interface->hid_class && !interface->hid_descriptor)
    { return -EPROTO; }
  if (interface->matches)
    {
      if (hid_found != NULL)
        {
          if (!interface->hid_unsupported && interface->hid.in_address != 0 &&
              interface->expected == interface->interrupt_endpoints &&
              interface->expected == (interface->hid.out_address ? 2u : 1u))
            {
              *hid_found = interface->hid;
              (*matches)++;
            }
          else { *unsupported = true; }
        }
      else if (interface->expected == 2u && interface->bulk_endpoints == 2u &&
          interface->bulk.in_address != 0 && interface->bulk.out_address != 0)
        {
          *found = interface->bulk;
          (*matches)++;
        }
      else { *unsupported = true; }
    }
  return 0;
}

/* Prior descriptors have already passed the length walk. Bounded rescan
 * avoids an 8-KiB (interface, alternate) bitmap on the kernel stack and
 * accepts noncontiguous interface numbers and interleaved alternates.
 */
static bool usb_config_duplicate(const uint8_t *bytes, size_t offset,
                                  uint8_t number, uint8_t alternate)
{
  for (size_t prior = USB_CONFIG_HEADER_SIZE; prior < offset;
       prior += bytes[prior])
    {
      if (bytes[prior + 1u] == USB_DESCRIPTOR_INTERFACE &&
          bytes[prior + 2u] == number && bytes[prior + 3u] == alternate)
        {
          return true;
        }
    }
  return false;
}

static int usb_config_select(const void *descriptors, size_t length,
                               unsigned int speed,
                               const struct usb_bulk_match_s *match,
                               struct usb_bulk_interface_s *selected,
                               struct usb_hid_boot_interface_s *hid_selected)
{
  const uint8_t *bytes = descriptors;
  struct usb_config_interface_s interface = { 0 };
  struct usb_bulk_interface_s found = { 0 };
  struct usb_hid_boot_interface_s hid_found = { 0 };
  uint8_t interfaces[32] = { 0 };
  uint8_t defaults[32] = { 0 };
  uint16_t owners[32] = { 0 };
  unsigned int interface_count = 0;
  unsigned int default_count = 0;
  unsigned int matches = 0;
  unsigned int candidates = 0;
  bool unsupported = false;
  size_t total;
  int ret;

  if (bytes == NULL || match == NULL ||
      (selected == NULL && hid_selected == NULL) ||
      match->interface_number > USB_CONFIG_ANY_INTERFACE)
    {
      return -EINVAL;
    }
  if (speed != 1u && speed != 3u &&
      !(speed == 2u && hid_selected != NULL)) { return -ENOTSUP; }
  if (length > USB_CONFIG_MAX_LENGTH) { return -E2BIG; }
  if (length < USB_CONFIG_HEADER_SIZE ||
      length - 1u > UINTPTR_MAX - (uintptr_t)bytes)
    {
      return -EPROTO;
    }
  ret = usb_config_header(bytes, &total);
  if (ret < 0) { return ret; }
  if (total != length) { return -EPROTO; }

  for (size_t offset = USB_CONFIG_HEADER_SIZE; offset < length; )
    {
      const uint8_t *d = bytes + offset;
      unsigned int size = d[0];
      unsigned int type;
      if (length - offset < 2u || size < 2u || size > length - offset)
        {
          return -EPROTO;
        }
      type = d[1];
      if (type == USB_DESCRIPTOR_INTERFACE)
        {
          if (size < 9u || d[4] > 30u ||
              usb_config_duplicate(bytes, offset, d[2], d[3]))
            {
              return -EPROTO;
            }
          ret = usb_config_finish(&interface, &found,
                     hid_selected ? &hid_found : NULL, &matches, &unsupported);
          if (ret < 0) { return ret; }
          if (!usb_config_mark(interfaces, d[2])) { interface_count++; }
          if (d[3] == 0 && !usb_config_mark(defaults, d[2]))
            {
              default_count++;
            }
          memset(&interface, 0, sizeof(interface));
          interface.active = true;
          interface.expected = d[4];
          interface.bulk.configuration_value = bytes[5];
          interface.bulk.interface_number = d[2];
          interface.bulk.alternate_setting = d[3];
          interface.bulk.max_power_ma = (uint16_t)bytes[8] * 2u;
          interface.bulk.attributes = bytes[7];
          interface.hid.configuration_value = bytes[5];
          interface.hid.interface_number = d[2];
          interface.hid.protocol = d[7];
          interface.hid.max_power_ma = (uint16_t)bytes[8] * 2u;
          interface.hid.attributes = bytes[7];
          interface.hid_class = d[5] == 3u;
          interface.matches = d[3] == 0 && d[5] == match->class_code &&
            d[6] == match->subclass && d[7] == match->protocol &&
            (match->interface_number == USB_CONFIG_ANY_INTERFACE ||
             match->interface_number == d[2]);
          if (interface.matches) { candidates++; }
        }
      else if (type == USB_DESCRIPTOR_ENDPOINT)
        {
          unsigned int id;
          unsigned int transfer_type;
          unsigned int packet;
          uint32_t mask;
          if (!interface.active || size < 7u ||
              (d[2] & 0x70u) != 0 || (d[2] & 15u) == 0)
            {
              return -EPROTO;
            }
          id = 2u * (d[2] & 15u) + ((d[2] & 0x80u) != 0);
          transfer_type = d[3] & 3u;
          /* A control endpoint's direction bit is ignored by USB. */
          mask = transfer_type == 0 ? 3u << (id & ~1u) : 1u << id;
          if ((interface.addresses & mask) != 0) { return -EPROTO; }
          interface.addresses |= mask;
          for (unsigned int ep = 2u; ep < 32u; ep++)
            {
              if ((mask & (1u << ep)) == 0) { continue; }
              if (owners[ep] != 0 &&
                  owners[ep] != (unsigned int)interface.bulk.interface_number + 1u)
                {
                  return -EPROTO;
                }
              owners[ep] = (uint16_t)interface.bulk.interface_number + 1u;
            }
          interface.endpoints++;
          if (interface.endpoints > interface.expected) { return -EPROTO; }
          if (transfer_type == 2u)
            {
              packet = usb_config_le16(d + 4);
              if (speed == 2u || (speed == 3u && packet != 512u) ||
                  (speed == 1u && packet != 8u && packet != 16u &&
                   packet != 32u && packet != 64u))
                {
                  return -EPROTO;
                }
              interface.bulk_endpoints++;
              if ((id & 1u) != 0)
                {
                  interface.bulk.in_address = d[2];
                  interface.bulk.in_max_packet = (uint16_t)packet;
                }
              else
                {
                  interface.bulk.out_address = d[2];
                  interface.bulk.out_max_packet = (uint16_t)packet;
                }
            }
          else if (transfer_type == 3u && hid_selected != NULL)
            {
              /* USB2 Table9-13 permits FS/LS bInterval1..255, as does
               * xHCI's interval conversion table. Section5.7.4's LS
               * desired-period text says10..255; keep the descriptor
               * table's range rather than impose a new class policy.
               */
              packet = usb_config_le16(d + 4);
              unsigned int payload = packet & 0x7ffu;
              unsigned int burst = (packet >> 11) & 3u;
              if ((d[3] & ~3u) != 0 || (packet & 0xe000u) != 0 ||
                  payload == 0 || burst == 3u || d[6] == 0 ||
                  (speed != 3u &&
                   (burst != 0 || payload > (speed == 2u ? 8u : 64u))) ||
                  (speed == 3u &&
                   (payload > 1024u || d[6] > 16u ||
                    (burst != 0 && (d[6] != 1u ||
                     payload < (burst == 1u ? 513u : 683u))))))
                { return -EPROTO; }
              interface.interrupt_endpoints++;
              if (id & 1u)
                {
                  interface.hid.in_address = d[2];
                  interface.hid.in_max_packet = packet;
                  interface.hid.in_interval = d[6];
                }
              else
                {
                  interface.hid.out_address = d[2];
                  interface.hid.out_max_packet = packet;
                  interface.hid.out_interval = d[6];
                }
            }
        }
      else if (type == 0x21u && hid_selected != NULL &&
               interface.active && interface.hid_class)
        {
          if (size < 9u || d[5] == 0 || size != 6u + 3u * d[5] ||
              interface.hid_descriptor || interface.endpoints != 0 ||
              d[6] != 0x22u || usb_config_le16(d + 7) == 0)
            { return -EPROTO; }
          unsigned int version = usb_config_le16(d + 2);
          for (unsigned int shift = 0; shift < 16u; shift += 4u)
            if (((version >> shift) & 15u) > 9u) { return -EPROTO; }
          if (version < 0x0100u || version > 0x0111u)
            { interface.hid_unsupported = true; }
          interface.hid_descriptor = true;
          interface.hid.report_descriptor_length = usb_config_le16(d + 7);
          for (unsigned int entry = 1u; entry < d[5]; entry++)
            {
              const uint8_t *extra = d + 6u + 3u * entry;
              if (usb_config_le16(extra + 1) == 0) { return -EPROTO; }
              if (extra[0] != 0x23u) { interface.hid_unsupported = true; }
            }
        }
      else if (type == 1u || type == 2u || type == 3u ||
               type == 6u || type == 7u)
        {
          /* These device-level descriptors cannot be nested here. */
          return -EPROTO;
        }
      /* Other descriptor types are opaque, including class/vendor data.
       * This validates their bounds, not their class-specific semantics.
       */
      offset += size;
    }
  ret = usb_config_finish(&interface, &found,
             hid_selected ? &hid_found : NULL, &matches, &unsupported);
  if (ret < 0) { return ret; }
  if (interface_count != bytes[4] || default_count != interface_count)
    {
      return -EPROTO;
    }
  if (matches > 1u || (hid_selected != NULL && candidates > 1u))
    { return -EEXIST; }
  if (matches == 0) { return unsupported ? -ENOTSUP : -ENODEV; }
  if (hid_selected != NULL) { *hid_selected = hid_found; }
  else { *selected = found; }
  return 0;
}

int usb_config_select_bulk(const void *descriptors, size_t length,
                            unsigned int speed,
                            const struct usb_bulk_match_s *match,
                            struct usb_bulk_interface_s *selected)
{
  if (selected == NULL) { return -EINVAL; }
  return usb_config_select(descriptors, length, speed, match, selected, NULL);
}

int usb_config_select_hid_boot(const void *descriptors, size_t length,
                                unsigned int speed,
                                const struct usb_hid_boot_match_s *match,
                                struct usb_hid_boot_interface_s *selected)
{
  if (match == NULL || selected == NULL ||
      (match->protocol != USB_HID_BOOT_KEYBOARD &&
       match->protocol != USB_HID_BOOT_MOUSE))
    { return -EINVAL; }
  struct usb_bulk_match_s common =
    { match->interface_number, 3u, 1u, match->protocol };
  return usb_config_select(descriptors, length, speed, &common, NULL, selected);
}

static int usb_config_read(const struct usb_config_control_s *control,
                          unsigned int descriptor_index, void *buffer,
                          size_t capacity, unsigned int speed,
                          const struct usb_bulk_match_s *match,
                          struct usb_bulk_interface_s *selected,
                          struct usb_hid_boot_interface_s *hid_selected)
{
  uint8_t header[USB_CONFIG_HEADER_SIZE];
  size_t transferred = 0;
  size_t total;
  int ret;
  if (control == NULL || control->transfer == NULL || buffer == NULL ||
      capacity < sizeof(header) || descriptor_index > 255u ||
      match == NULL || (selected == NULL && hid_selected == NULL) ||
      match->interface_number > USB_CONFIG_ANY_INTERFACE)
    {
      return -EINVAL;
    }
  if (speed != 1u && speed != 3u &&
      !(speed == 2u && hid_selected != NULL)) { return -ENOTSUP; }
  if (sizeof(header) - 1u > UINTPTR_MAX - (uintptr_t)buffer)
    {
      return -EINVAL;
    }
  ret = control->transfer(control->context, 0x80u, 6u,
                           (USB_DESCRIPTOR_CONFIG << 8) | descriptor_index,
                           0, buffer, sizeof(header), &transferred);
  if (ret != 0) { return ret < 0 ? ret : -EIO; }
  if (transferred != sizeof(header)) { return -EPROTO; }
  memcpy(header, buffer, sizeof(header));
  ret = usb_config_header(header, &total);
  if (ret < 0) { return ret; }
  if (total > capacity || total - 1u > UINTPTR_MAX - (uintptr_t)buffer)
    {
      return -ENOSPC;
    }
  transferred = 0;
  ret = control->transfer(control->context, 0x80u, 6u,
                           (USB_DESCRIPTOR_CONFIG << 8) | descriptor_index,
                           0, buffer, total, &transferred);
  if (ret != 0) { return ret < 0 ? ret : -EIO; }
  if (transferred != total || memcmp(buffer, header, sizeof(header)) != 0)
    {
      return -EPROTO;
    }
  return usb_config_select(buffer, total, speed, match, selected, hid_selected);
}

int usb_config_read_bulk(const struct usb_config_control_s *control,
                          unsigned int descriptor_index, void *buffer,
                          size_t capacity, unsigned int speed,
                          const struct usb_bulk_match_s *match,
                          struct usb_bulk_interface_s *selected)
{
  if (selected == NULL) { return -EINVAL; }
  return usb_config_read(control, descriptor_index, buffer, capacity, speed,
                           match, selected, NULL);
}

int usb_config_read_hid_boot(const struct usb_config_control_s *control,
                              unsigned int descriptor_index, void *buffer,
                              size_t capacity, unsigned int speed,
                              const struct usb_hid_boot_match_s *match,
                              struct usb_hid_boot_interface_s *selected)
{
  if (match == NULL || selected == NULL ||
      (match->protocol != USB_HID_BOOT_KEYBOARD &&
       match->protocol != USB_HID_BOOT_MOUSE))
    { return -EINVAL; }
  struct usb_bulk_match_s common =
    { match->interface_number, 3u, 1u, match->protocol };
  return usb_config_read(control, descriptor_index, buffer, capacity, speed,
                           &common, NULL, selected);
}
