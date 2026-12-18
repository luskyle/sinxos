/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "raspi4b_usb_hid.h"
#include "drivers/input/usb_hid_inputdev.h"

/* CPU node/queue registration only; no default target, power or path.
 * start is asynchronous. Its worker verifies both PCIe gates, opens only the
 * selected root/Hub child and retains port/power/DMA/guard through retirement.
 * Use this binding's controls until unregister succeeds. Old open input files
 * may still drain after unregister and prevent another registration.
 */
int raspi4b_hid_inputdev_register(
  const struct raspi4b_usb_hid_selector_s *selector, const char *path,
  unsigned int queue_events, unsigned int interval_ms);
int raspi4b_hid_inputdev_start(void);
int raspi4b_hid_inputdev_stop(void);
int raspi4b_hid_inputdev_statistics(struct usb_hid_inputdev_stats_s *stats);
int raspi4b_hid_inputdev_unregister(void);

/* Internal task-side consumer failure: preserve binding/input objects. The
 * queued worker must close once, then refuse renewal and retirement. There
 * is no software recovery/retry for an uncertain reader close.
 */
void raspi4b_hid_inputdev_quarantine(void);
