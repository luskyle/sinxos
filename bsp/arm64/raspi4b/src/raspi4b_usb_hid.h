/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_usb_hid.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/usb/usb_hid_boot.h"
#include "raspi4b_pcie.h"

struct raspi4b_usb_hid_selector_s
{
  unsigned int root_port;   /* Explicit1..5. */
  unsigned int hub_port;    /* 0=root; 1..4=direct child of root Hub. */
  unsigned int vendor;      /* Explicit nonzero VID. */
  unsigned int product;     /* Explicit PID0..65535. */
  unsigned int configuration_index; /* Descriptor index0..255. */
  unsigned int interface_number;    /* Explicit0..255; never ANY. */
  unsigned int protocol;           /* Boot keyboard1 or mouse2. */
  unsigned int power_budget_ma;    /* Caller-granted upstream budget0..500. */
};

struct raspi4b_usb_hid_result_s
{
  int error;
  unsigned int stage;
  unsigned int configuration_value;
};

/* Pure validation; does not discover or authorize a target or power grant. */
int raspi4b_usb_hid_validate_selector(
  const struct raspi4b_usb_hid_selector_s *selector);

/* Shared BSP controller owner must already be held for EVERY operation except
 * validate_selector/retained. One resident addressed, unconfigured USB2 target.
 * Re-read identity, select the explicit interface, check granted power, open
 * interrupt IN, SET_CONFIGURATION, then bind boot protocol with readback.
 * Does not open optional interrupt OUT (LEDs use EP0).
 * No controller/port/watchdog ownership, worker, IRQ or input registration.
 * Start does not submit input; callers explicitly submit each new report.
 * After the first USB request, retain all objects and DMA on success/failure
 * until original slot close/Halt and input drain/release/retire. Retire before
 * reusing that device object. No failed request is retried or replayed.
 */
int raspi4b_usb_hid_start(
  struct xhci_device_s *device,
  const struct raspi4b_pcie_resources_s *resources,
  const struct raspi4b_usb_hid_selector_s *selector,
  struct raspi4b_usb_hid_result_s *result);
int raspi4b_usb_hid_submit(void);
int raspi4b_usb_hid_poll(void);
int raspi4b_usb_hid_read(struct usb_hid_boot_event_s *event);
int raspi4b_usb_hid_cancel(void);
int raspi4b_usb_hid_clear_stall(void);
int raspi4b_usb_hid_set_leds(unsigned int leds);
/* After confirmed stop/close/Halt, queue releases. Drain old events first
 * if ENOSPC. After close/Halt, drain releases before retire; no silent drop.
 */
int raspi4b_usb_hid_release(void);
int raspi4b_usb_hid_retire(void);
bool raspi4b_usb_hid_retained(void);
