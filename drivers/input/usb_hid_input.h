/****************************************************************************
 * drivers/input/usb_hid_input.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/input/keyboard.h"
#include "sinxos/libs/input/mouse.h"
#include "drivers/usb/usb_hid_boot.h"

/* Explicit US level-one keysym mapping; modifier/lock events remain separate.
 * No Shift/Caps/Num composition, text/terminal encoding or national layout.
 * ENOTSUP leaves the output untouched for unmapped usages.
 */
int usb_hid_input_keysym(uint8_t usage, uint32_t *keysym);

/* A worker retains the event on EAGAIN and retries only this enqueue after
 * dropping the controller owner. No USB, DMA, class consumption or retries.
 * Unsupported usages return ENOTSUP; HID error events return EPROTO.
 */
int usb_hid_input_event(struct keyboard_lowerhalf_s *keyboard,
                       struct mouse_lowerhalf_s *mouse,
                       const struct usb_hid_boot_event_s *event);
