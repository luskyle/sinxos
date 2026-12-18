/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_usb_hid_runtime.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/
#pragma once
#include "raspi4b_usb_hid.h"
#include "raspi4b_xhci.h"

/* Internal single-worker transport binding. Every function acquires/releases
 * the controller owner; none calls an OS input API. One paired open attempt,
 * even on error, must close -> read old -> release -> read releases -> retire.
 * Registering the input node is a separate CPU-only operation.
 */
int raspi4b_usb_hid_runtime_open(
  const struct raspi4b_usb_hid_selector_s *selector);
int raspi4b_usb_hid_runtime_submit(void);
int raspi4b_usb_hid_runtime_poll(void);
int raspi4b_usb_hid_runtime_read(struct usb_hid_boot_event_s *event);
int raspi4b_usb_hid_runtime_close(void);
int raspi4b_usb_hid_runtime_release(void);
int raspi4b_usb_hid_runtime_retire(void);
int raspi4b_usb_hid_runtime_keepalive(void);

struct raspi4b_usb_hid_runtime_status_s
{
  struct raspi4b_xhci_target_result_s host;
  struct raspi4b_usb_hid_result_s hid;
  bool claimed;
  bool class_attempted;
  bool close_attempted;
  bool released;
  bool retired;
  bool guard_failed;
};
int raspi4b_usb_hid_runtime_status(
  struct raspi4b_usb_hid_runtime_status_s *status);
