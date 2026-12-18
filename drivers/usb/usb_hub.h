/****************************************************************************
 * drivers/usb/usb_hub.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define USB_HUB_MAX_PORTS 31u

struct usb_hub_control_s
{
  int (*transfer)(void *context, uint8_t request_type, uint8_t request,
                  uint16_t value, uint16_t index, void *buffer, size_t length,
                  size_t *transferred);
  void *context;
};

struct usb_hub_s
{
  struct usb_hub_control_s control;
  unsigned int ports;
  uint16_t characteristics;
  unsigned int power_good_ms;
  unsigned int current_ma;
  uint32_t non_removable;
};

struct usb_hub_status_s
{
  uint16_t status;
  uint16_t change;
};

int usb_hub_probe(struct usb_hub_s *hub,
                   const struct usb_hub_control_s *control);
int usb_hub_read_status(const struct usb_hub_s *hub,
                         struct usb_hub_status_s *status);
int usb_hub_read_port_status(const struct usb_hub_s *hub, unsigned int port,
                              struct usb_hub_status_s *status);
