/****************************************************************************
 * drivers/usb/usb_hub.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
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

#define USB_HUB_PORT_CONNECTION  0x0001u
#define USB_HUB_PORT_ENABLE      0x0002u
#define USB_HUB_PORT_SUSPEND     0x0004u
#define USB_HUB_PORT_OVERCURRENT 0x0008u
#define USB_HUB_PORT_RESET       0x0010u
#define USB_HUB_PORT_POWER       0x0100u

struct usb_hub_timing_s
{
  int (*time_ms)(void *context, uint64_t *milliseconds);
  void (*delay_ms)(void *context, unsigned int milliseconds);
  void *context;
  unsigned int timeout_ms; /* 200..5000, includes transfer callback time. */
};

struct usb_hub_port_result_s
{
  struct usb_hub_status_s state;
  unsigned int speed; /* xHCI default speed IDs: FS=1, LS=2, HS=3. */
};

int usb_hub_probe(struct usb_hub_s *hub,
                   const struct usb_hub_control_s *control);
int usb_hub_read_status(const struct usb_hub_s *hub,
                         struct usb_hub_status_s *status);
int usb_hub_read_port_status(const struct usb_hub_s *hub, unsigned int port,
                              struct usb_hub_status_s *status);
/* USB 2.0 configured hubs only, under exclusive port ownership. Feature
 * writes can have taken effect even when the transport reports an error.
 * A power ACK is not VBUS measurement: wait power_good_ms and read status.
 * Ganged hubs still have per-port logical PORT_POWER state.
 */
int usb_hub_port_power(const struct usb_hub_s *hub, unsigned int port, bool on);
int usb_hub_port_disable(const struct usb_hub_s *hub, unsigned int port);
/* Requires powered port and quiescent/unbound clients. Debounce 100 ms,
 * acknowledge stale changes, reset, require new reset-complete + enable,
 * acknowledge reset, then allow at least 10 ms recovery. No address request
 * or automatic retry; output changes only on success. A failed reset leaves
 * port state uncertain and the caller must explicitly disable/recover it.
 */
int usb_hub_port_reset(const struct usb_hub_s *hub, unsigned int port,
                        const struct usb_hub_timing_s *timing,
                        struct usb_hub_port_result_s *result);
