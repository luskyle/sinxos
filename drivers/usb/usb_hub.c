/****************************************************************************
 * drivers/usb/usb_hub.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "usb_hub.h"

#define USB_HUB_DESCRIPTOR 0x29u
#define USB_GET_DESCRIPTOR 6u
#define USB_GET_STATUS     0u
#define USB_HUB_REQUEST    0xa0u
#define USB_PORT_REQUEST   0xa3u

static uint16_t usb_hub_le16(const uint8_t *bytes)
{
  return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

int usb_hub_probe(struct usb_hub_s *hub,
                   const struct usb_hub_control_s *control)
{
  struct usb_hub_s found;
  uint8_t descriptor[15];
  uint8_t header[7];
  size_t transferred;
  size_t bitmap_size;
  size_t required;
  unsigned int index;
  int ret;

  if (hub == NULL || control == NULL || control->transfer == NULL)
    {
      return -EINVAL;
    }

  memset(hub, 0, sizeof(*hub));
  memset(&found, 0, sizeof(found));
  ret = control->transfer(control->context, USB_HUB_REQUEST,
                           USB_GET_DESCRIPTOR, USB_HUB_DESCRIPTOR << 8, 0,
                           header, sizeof(header), &transferred);
  if (ret < 0)
    {
      return ret;
    }

  if (transferred != sizeof(header) || header[1] != USB_HUB_DESCRIPTOR ||
      header[2] == 0 || header[2] > USB_HUB_MAX_PORTS)
    {
      return -EPROTO;
    }

  bitmap_size = ((size_t)header[2] + 8u) / 8u;
  required = sizeof(header) + 2u * bitmap_size;
  if (header[0] != required || required > sizeof(descriptor))
    {
      return -EPROTO;
    }

  ret = control->transfer(control->context, USB_HUB_REQUEST,
                           USB_GET_DESCRIPTOR, USB_HUB_DESCRIPTOR << 8, 0,
                           descriptor, required, &transferred);
  if (ret < 0)
    {
      return ret;
    }

  if (transferred != required ||
      memcmp(descriptor, header, sizeof(header)) != 0)
    {
      return -EPROTO;
    }

  found.control = *control;
  found.ports = descriptor[2];
  found.characteristics = usb_hub_le16(descriptor + 3);
  found.power_good_ms = (unsigned int)descriptor[5] * 2u;
  found.current_ma = descriptor[6];
  for (index = 0; index < bitmap_size; index++)
    {
      found.non_removable |=
        (uint32_t)descriptor[7u + index] << (index * 8u);
    }

  *hub = found;
  return 0;
}

static int usb_hub_get_status(const struct usb_hub_s *hub,
                               unsigned int port,
                               struct usb_hub_status_s *status)
{
  uint8_t bytes[4];
  size_t transferred;
  int ret;

  if (hub == NULL || status == NULL || hub->control.transfer == NULL ||
      hub->ports == 0 || hub->ports > USB_HUB_MAX_PORTS || port > hub->ports)
    {
      return -EINVAL;
    }

  ret = hub->control.transfer(hub->control.context,
                               port == 0 ? USB_HUB_REQUEST : USB_PORT_REQUEST,
                               USB_GET_STATUS, 0, (uint16_t)port,
                               bytes, sizeof(bytes), &transferred);
  if (ret < 0)
    {
      return ret;
    }

  if (transferred != sizeof(bytes))
    {
      return -EPROTO;
    }

  status->status = usb_hub_le16(bytes);
  status->change = usb_hub_le16(bytes + 2);
  return 0;
}

int usb_hub_read_status(const struct usb_hub_s *hub,
                         struct usb_hub_status_s *status)
{
  return usb_hub_get_status(hub, 0, status);
}

int usb_hub_read_port_status(const struct usb_hub_s *hub, unsigned int port,
                              struct usb_hub_status_s *status)
{
  return port == 0 ? -EINVAL : usb_hub_get_status(hub, port, status);
}
