/****************************************************************************
 * drivers/usb/usb_hid_boot.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "xhci.h"
#include "usb_config.h"

#define USB_HID_BOOT_QUEUE_SIZE 32u

enum usb_hid_boot_state_e
{
  USB_HID_BOOT_UNBOUND = 0,
  USB_HID_BOOT_READY,
  USB_HID_BOOT_WAITING,
  USB_HID_BOOT_REPORT,
  USB_HID_BOOT_STALLED,
  USB_HID_BOOT_BUSY,
  USB_HID_BOOT_FAILED
};

enum usb_hid_boot_event_type_e
{
  USB_HID_BOOT_KEY = 1,
  USB_HID_BOOT_POINTER,
  USB_HID_BOOT_ERROR
};

struct usb_hid_boot_event_s
{
  uint8_t type;
  uint8_t usage;  /* Keyboard page07 usage, including modifiers E0..E7. */
  uint8_t value;  /* KEY: 1 press, 0 release; ERROR: HID error usage1..3. */
  uint8_t buttons; /* POINTER: absolute buttons0..2. */
  int16_t dx;      /* POINTER: relative motion; no wheel in boot protocol. */
  int16_t dy;
};

struct usb_hid_boot_workspace_s
{
  struct xhci_dma_buffer_s report;  /* At least8 bytes, dedicated interrupt IN. */
  struct xhci_dma_buffer_s scratch; /* Independent EP0 span, at least2 bytes. */
};

/* Zero-initialize before first bind. Original objects/mappings remain
 * resident through errors until
 * successful slot close/Halt and explicit retire. All methods require the
 * same external controller owner as xHCI. No internal scheduler/IRQ/lock.
 */
struct usb_hid_boot_s
{
  struct usb_hid_boot_s *self;
  struct xhci_device_s *device;
  struct xhci_interrupt_endpoint_s *in;
  struct usb_hid_boot_workspace_s workspace;
  struct usb_hid_boot_interface_s interface;
  enum usb_hid_boot_state_e state;
  struct usb_hid_boot_event_s queue[USB_HID_BOOT_QUEUE_SIZE];
  unsigned int head;
  unsigned int count;
  uint8_t keys[32];
  uint8_t buttons;
  uint8_t leds;
  uint8_t report[8];  /* CPU copy held across queue backpressure. */
  size_t report_length;
};

/* Validate the full selected configuration, an already opened idle IN
 * endpoint and already selected configuration. Then SET_PROTOCOL(boot) and
 * GET_PROTOCOL; keyboard also SET_IDLE(0) and GET_IDLE. No Report descriptor
 * interpretation or automatic binding/configuration/power decision.
 * Preflight leaves hid/endpoint untouched. Once published, claims this
 * endpoint against another class binding through slot/Halt. Any failure
 * keeps FAILED and requires slot/Halt, retaining all objects/workspace.
 */
int usb_hid_boot_bind(struct usb_hid_boot_s *hid, struct xhci_device_s *device,
                       struct xhci_interrupt_endpoint_s *in,
                       const struct usb_hid_boot_workspace_s *workspace,
                       const void *configuration, size_t configuration_length,
                       const struct usb_hid_boot_match_s *match);

/* Explicitly request one new report. No automatic repeat/retry/rearm. */
int usb_hid_boot_submit(struct usb_hid_boot_s *hid);
/* Nonblocking. EAGAIN keeps DMA leased. ENOSPC holds the entire received
 * report in CPU staging; read events then poll again, without a new TD.
 * Report-to-events publication is atomic, releases before presses and
 * modifier presses before ordinary keys; no
 * layout/ASCII conversion or host key-repeat policy. Rollover/error keeps
 * previous nonmodifier state, still updates modifiers and emits ERROR.
 * Mouse accepts3..8 bytes and ignores extensions; keyboard requires8.
 */
int usb_hid_boot_poll(struct usb_hid_boot_s *hid);
/* Read one already published event; output only on success. */
int usb_hid_boot_read(struct usb_hid_boot_s *hid,
                       struct usb_hid_boot_event_s *event);
/* Explicit healthy cancellation or verified STALL recovery, respectively.
 * Reserve room for release events before touching hardware. On success
 * discard any unconsumed report and release held keys/buttons into queue.
 * No new report is submitted. Failure requires slot/Halt.
 */
int usb_hid_boot_cancel(struct usb_hid_boot_s *hid);
int usb_hid_boot_clear_stall(struct usb_hid_boot_s *hid);
/* Keyboard only; absolute LED bits0..4 via SET_REPORT(Output), report ID0.
 * A failure is not retried. Uses the independent EP0 scratch.
 */
int usb_hid_boot_set_leds(struct usb_hid_boot_s *hid, unsigned int leds);
/* CPU-only release of held input after close/Halt (or on a stopped healthy
 * endpoint). Does not touch DMA, change transport error state or restart it.
 * Read queued events, release held input, then retire only after slot/Halt.
 * Retire refuses queued/held input so removal cannot silently lose releases.
 */
int usb_hid_boot_release(struct usb_hid_boot_s *hid);
int usb_hid_boot_retire(struct usb_hid_boot_s *hid);
