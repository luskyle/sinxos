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
  uint8_t descriptor[15] = { 0 };
  uint8_t header[7] = { 0 };
  size_t transferred = 0;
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
  if (ret != 0)
    {
      return ret < 0 ? ret : -EIO;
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
  if (ret != 0)
    {
      return ret < 0 ? ret : -EIO;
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
  uint8_t bytes[4] = { 0 };
  size_t transferred = 0;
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
  if (ret != 0)
    {
      return ret < 0 ? ret : -EIO;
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

static int usb_hub_port_feature(const struct usb_hub_s *hub, unsigned int port,
                                 unsigned int feature, bool set)
{
  size_t transferred = 0;
  int ret;

  if (hub == NULL || hub->control.transfer == NULL ||
      hub->ports == 0 || hub->ports > USB_HUB_MAX_PORTS ||
      port == 0 || port > hub->ports)
    {
      return -EINVAL;
    }
  ret = hub->control.transfer(hub->control.context, 0x23u, set ? 3u : 1u,
                                (uint16_t)feature, (uint16_t)port,
                                NULL, 0, &transferred);
  if (ret != 0)
    {
      return ret < 0 ? ret : -EIO;
    }
  return transferred == 0 ? 0 : -EPROTO;
}

int usb_hub_port_power(const struct usb_hub_s *hub, unsigned int port, bool on)
{
  return usb_hub_port_feature(hub, port, 8u, on);
}

int usb_hub_port_disable(const struct usb_hub_s *hub, unsigned int port)
{
  struct usb_hub_status_s state;
  int ret = usb_hub_port_feature(hub, port, 1u, false);

  if (ret == 0)
    {
      ret = usb_hub_read_port_status(hub, port, &state);
    }
  if (ret < 0)
    {
      return ret;
    }
  return (state.status & (USB_HUB_PORT_ENABLE | USB_HUB_PORT_RESET)) == 0 ?
         0 : -EIO;
}

struct usb_hub_wait_s
{
  const struct usb_hub_timing_s *timing;
  uint64_t last;
  uint64_t end;
  unsigned int polls;
};

static int usb_hub_time(struct usb_hub_wait_s *wait)
{
  uint64_t now = wait->last;
  int ret = wait->timing->time_ms(wait->timing->context, &now);
  if (ret != 0 || now < wait->last)
    {
      return ret < 0 ? ret : -EIO;
    }
  wait->last = now;
  return now >= wait->end ? -ETIMEDOUT : 0;
}

static int usb_hub_delay(struct usb_hub_wait_s *wait, unsigned int ms)
{
  int ret = usb_hub_time(wait);
  if (ret < 0)
    {
      return ret;
    }
  if (ms >= wait->end - wait->last || wait->polls++ >= 512u)
    {
      return -ETIMEDOUT;
    }
  wait->timing->delay_ms(wait->timing->context, ms);
  return usb_hub_time(wait);
}

static int usb_hub_port_health(const struct usb_hub_status_s *state)
{
  if ((state->status & USB_HUB_PORT_CONNECTION) == 0)
    {
      return -ENODEV;
    }
  if ((state->status & USB_HUB_PORT_POWER) == 0 ||
      (state->status & USB_HUB_PORT_OVERCURRENT) != 0 ||
      (state->change & 8u) != 0)
    {
      return -EIO;
    }
  if ((state->status & USB_HUB_PORT_SUSPEND) != 0 ||
      (state->change & 4u) != 0)
    {
      return -EBUSY;
    }
  return 0;
}

static int usb_hub_port_sample(const struct usb_hub_s *hub, unsigned int port,
                                struct usb_hub_wait_s *wait,
                                struct usb_hub_status_s *state)
{
  int ret = usb_hub_time(wait);
  if (ret == 0)
    {
      ret = usb_hub_read_port_status(hub, port, state);
    }
  if (ret == 0)
    {
      ret = usb_hub_time(wait);
    }
  return ret < 0 ? ret : usb_hub_port_health(state);
}

int usb_hub_port_reset(const struct usb_hub_s *hub, unsigned int port,
                        const struct usb_hub_timing_s *timing,
                        struct usb_hub_port_result_s *result)
{
  struct usb_hub_port_result_s found;
  struct usb_hub_wait_s wait;
  uint64_t stable;
  uint16_t speed;
  int ret;

  if (hub == NULL || result == NULL || timing == NULL ||
      timing->time_ms == NULL || timing->delay_ms == NULL ||
      timing->timeout_ms < 200u || timing->timeout_ms > 5000u ||
      hub->control.transfer == NULL || hub->ports == 0 ||
      hub->ports > USB_HUB_MAX_PORTS || port == 0 || port > hub->ports)
    {
      return -EINVAL;
    }
  memset(&wait, 0, sizeof(wait));
  wait.timing = timing;
  ret = timing->time_ms(timing->context, &wait.last);
  if (ret != 0)
    {
      return ret < 0 ? ret : -EIO;
    }
  if (wait.last > UINT64_MAX - timing->timeout_ms)
    {
      return -EOVERFLOW;
    }
  wait.end = wait.last + timing->timeout_ms;
  stable = wait.last;
  for (;;)
    {
      ret = usb_hub_port_sample(hub, port, &wait, &found.state);
      if (ret < 0)
        {
          return ret;
        }
      if ((found.state.status & USB_HUB_PORT_RESET) != 0)
        {
          return -EBUSY;
        }
      if ((found.state.change & 1u) != 0)
        {
          ret = usb_hub_port_feature(hub, port, 16u, false);
          if (ret < 0)
            {
              return ret;
            }
          ret = usb_hub_time(&wait);
          if (ret < 0)
            {
              return ret;
            }
          stable = wait.last;
        }
      else if (wait.last - stable >= 100u)
        {
          break;
        }
      ret = usb_hub_delay(&wait, 10u);
      if (ret < 0)
        {
          return ret;
        }
    }
  if ((found.state.change & 16u) != 0)
    {
      ret = usb_hub_port_feature(hub, port, 20u, false);
      if (ret < 0) { return ret; }
    }
  if ((found.state.change & 2u) != 0)
    {
      ret = usb_hub_port_feature(hub, port, 17u, false);
      if (ret < 0) { return ret; }
    }
  /* An ACK alone does not prove that the old completion bit cleared.
   * Without a read-back, a dropped CLEAR(C_RESET) plus a dropped RESET
   * could mistake an already enabled port for a newly completed reset.
   */
  ret = usb_hub_port_sample(hub, port, &wait, &found.state);
  if (ret < 0) { return ret; }
  if ((found.state.change & 17u) != 0 ||
      (found.state.status & USB_HUB_PORT_RESET) != 0)
    {
      return -EIO;
    }
  ret = usb_hub_time(&wait);
  if (ret < 0) { return ret; }
  ret = usb_hub_port_feature(hub, port, 4u, true);
  if (ret < 0) { return ret; }
  ret = usb_hub_delay(&wait, 50u);
  if (ret < 0) { return ret; }
  for (;;)
    {
      ret = usb_hub_port_sample(hub, port, &wait, &found.state);
      if (ret < 0) { return ret; }
      if ((found.state.change & 1u) != 0) { return -ENODEV; }
      if ((found.state.status & USB_HUB_PORT_RESET) == 0 &&
          (found.state.change & 16u) != 0)
        {
          if ((found.state.status & USB_HUB_PORT_ENABLE) == 0)
            {
              return -EIO;
            }
          break;
        }
      ret = usb_hub_delay(&wait, 10u);
      if (ret < 0) { return ret; }
    }
  speed = found.state.status & 0x600u;
  if (speed == 0x600u) { return -EPROTO; }
  found.speed = speed == 0x200u ? 2u : speed == 0x400u ? 3u : 1u;
  ret = usb_hub_port_feature(hub, port, 20u, false);
  if (ret < 0) { return ret; }
  ret = usb_hub_delay(&wait, 10u);
  if (ret < 0) { return ret; }
  ret = usb_hub_port_sample(hub, port, &wait, &found.state);
  if (ret < 0) { return ret; }
  if ((found.state.status & (USB_HUB_PORT_ENABLE | USB_HUB_PORT_RESET)) !=
         USB_HUB_PORT_ENABLE || (found.state.change & 17u) != 0 ||
      (found.state.status & 0x600u) != speed)
    {
      return -EIO;
    }
  *result = found;
  return 0;
}
