/****************************************************************************
 * drivers/input/usb_hid_inputdev.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/
#pragma once

#include "usb_hid_input.h"

enum usb_hid_inputdev_state_e
{
  USB_HID_INPUTDEV_DOWN,
  USB_HID_INPUTDEV_STARTING,
  USB_HID_INPUTDEV_UP,
  USB_HID_INPUTDEV_STOPPING,
  USB_HID_INPUTDEV_FAULT,
  USB_HID_INPUTDEV_RETIRED
};

/* All transport callbacks run on one private task/queue, never in IRQ or with
 * the input upper-half mutex held. Each callback must release the controller
 * owner before returning. Context and lower resources remain resident.
 *
 * open: explicitly authorized/selected target, fresh class, no submitted TD.
 * submit: only zero accepts a new report request. Any error, including EAGAIN
 *   or ECANCELED, stops the session without retrying that request.
 * poll: EAGAIN keeps the outstanding request; ENOSPC keeps the class's CPU
 *   report for later decoding. Other nonzero results stop without replay.
 * close: mandatory even after open error; called at most once per open.
 *   Zero proves slot/DMA stopped and logical power restored. It must leave
 *   old class events readable and retain its reset guard until retire.
 * read: one old event or EAGAIN, including an unbound/empty failed open.
 * release: after close and old-event drain, queue synthetic held releases.
 * retire: after release drain, retire class/DMA and release the reset guard.
 * keepalive: maintain the caller's exclusively owned/coordinated guard while
 *   UP or waiting for CPU input backpressure during a confirmed clean stop.
 * No failed USB request, close or retire is automatically retried.
 */
struct usb_hid_inputdev_config_s
{
  unsigned int protocol;
  const char *path;
  unsigned int queue_events; /*1..255 per OS reader. */
  unsigned int interval_ms; /*1..100, clamped to at least one scheduler tick. */
  int (*open)(void *context);
  int (*submit)(void *context);
  int (*poll)(void *context);
  int (*read)(void *context, struct usb_hid_boot_event_s *event);
  int (*close)(void *context);
  int (*release)(void *context);
  int (*retire)(void *context);
  int (*keepalive)(void *context);
  void *context;
};

struct usb_hid_inputdev_stats_s
{
  enum usb_hid_inputdev_state_e state;
  unsigned int worker_runs;
  unsigned int active_workers;
  unsigned int starts;
  unsigned int stops;
  unsigned int reports;
  unsigned int events;
  unsigned int releases;
  unsigned int backpressure;
  unsigned int unsupported;
  unsigned int discarded_offline;
  unsigned int error_events;
  unsigned int queue_errors;
  int operation_error;
  int cleanup_error;
  bool requested_up;
  bool hardware_closed;
  bool closed;
  bool pending_event;
  bool node_registered;
};

/* One explicitly configured keyboard OR mouse. Registers the CPU input node
 * and a private work queue, but does not open or probe USB until start(). */
int usb_hid_inputdev_register(const struct usb_hid_inputdev_config_s *config);
int usb_hid_inputdev_start(void);
int usb_hid_inputdev_stop(void);
int usb_hid_inputdev_statistics(struct usb_hid_inputdev_stats_s *stats);
/* Only after closed=true and DOWN/FAULT. Cancels worker synchronously; late
 * files retain the static lower. Re-register only after every old file closes.
 * Never call from a transport callback; faults retain uncertain resources.
 */
int usb_hid_inputdev_unregister(void);
