/****************************************************************************
 * drivers/input/usb_hid_input.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "usb_hid_input.h"

int usb_hid_input_keysym(uint8_t usage, uint32_t *keysym)
{
  if (keysym == NULL) { return -EINVAL; }
  uint32_t key = 0;
  if (usage >= 4u && usage <= 29u) { key = XK_a + usage - 4u; }
  else if (usage >= 30u && usage <= 38u) { key = XK_1 + usage - 30u; }
  else if (usage >= 0x3au && usage <= 0x45u) { key = XK_F1 + usage - 0x3au; }
  else if (usage >= 0x68u && usage <= 0x73u) { key = XK_F13 + usage - 0x68u; }
  else
    {
      switch (usage)
        {
          case 0x27: key = XK_0; break;
          case 0x28: key = XK_Return; break;
          case 0x29: key = XK_Escape; break;
          case 0x2a: key = XK_BackSpace; break;
          case 0x2b: key = XK_Tab; break;
          case 0x2c: key = XK_space; break;
          case 0x2d: key = XK_minus; break;
          case 0x2e: key = XK_equal; break;
          case 0x2f: key = XK_bracketleft; break;
          case 0x30: key = XK_bracketright; break;
          case 0x31: key = XK_backslash; break;
          /* 0x32/0x64 and international/language usages need a layout policy. */
          case 0x33: key = XK_semicolon; break;
          case 0x34: key = XK_apostrophe; break;
          case 0x35: key = XK_grave; break;
          case 0x36: key = XK_comma; break;
          case 0x37: key = XK_period; break;
          case 0x38: key = XK_slash; break;
          case 0x39: key = XK_Caps_Lock; break;
          case 0x46: key = XK_Print; break;
          case 0x47: key = XK_Scroll_Lock; break;
          case 0x48: key = XK_Pause; break;
          case 0x49: key = XK_Insert; break;
          case 0x4a: key = XK_Home; break;
          case 0x4b: key = XK_Prior; break;
          case 0x4c: key = XK_Delete; break;
          case 0x4d: key = XK_End; break;
          case 0x4e: key = XK_Next; break;
          case 0x4f: key = XK_Right; break;
          case 0x50: key = XK_Left; break;
          case 0x51: key = XK_Down; break;
          case 0x52: key = XK_Up; break;
          case 0x53: key = XK_Num_Lock; break;
          case 0x54: key = XK_KP_Divide; break;
          case 0x55: key = XK_KP_Multiply; break;
          case 0x56: key = XK_KP_Subtract; break;
          case 0x57: key = XK_KP_Add; break;
          case 0x58: key = XK_KP_Enter; break;
          case 0x59: key = XK_KP_1; break;
          case 0x5a: key = XK_KP_2; break;
          case 0x5b: key = XK_KP_3; break;
          case 0x5c: key = XK_KP_4; break;
          case 0x5d: key = XK_KP_5; break;
          case 0x5e: key = XK_KP_6; break;
          case 0x5f: key = XK_KP_7; break;
          case 0x60: key = XK_KP_8; break;
          case 0x61: key = XK_KP_9; break;
          case 0x62: key = XK_KP_0; break;
          case 0x63: key = XK_KP_Decimal; break;
          case 0x65: key = XK_Menu; break;
          case 0x66: key = XF86XK_PowerOff; break;
          case 0x67: key = XK_KP_Equal; break;
          case 0xe0: key = XK_Control_L; break;
          case 0xe1: key = XK_Shift_L; break;
          case 0xe2: key = XK_Alt_L; break;
          case 0xe3: key = XK_Super_L; break;
          case 0xe4: key = XK_Control_R; break;
          case 0xe5: key = XK_Shift_R; break;
          case 0xe6: key = XK_Alt_R; break;
          case 0xe7: key = XK_Super_R; break;
          default: return -ENOTSUP;
        }
    }
  *keysym = key;
  return 0;
}

int usb_hid_input_event(struct keyboard_lowerhalf_s *keyboard,
                       struct mouse_lowerhalf_s *mouse,
                       const struct usb_hid_boot_event_s *event)
{
  if (event == NULL) { return -EINVAL; }
  if (event->type == USB_HID_BOOT_ERROR) { return -EPROTO; }
  if (event->type == USB_HID_BOOT_KEY)
    {
      if (keyboard == NULL || event->value > 1u || event->buttons ||
          event->dx || event->dy) { return -EINVAL; }
      uint32_t keysym;
      int ret = usb_hid_input_keysym(event->usage, &keysym);
      if (ret != 0) { return ret; }
      return keyboard_event_try(keyboard, keysym,
                   event->value ? KEYBOARD_PRESS : KEYBOARD_RELEASE);
    }
  if (event->type == USB_HID_BOOT_MOUSE)
    {
      if (mouse == NULL || event->usage || event->value ||
          (event->buttons & ~7u)) { return -EINVAL; }
      struct mouse_report_s report;
      memset(&report, 0, sizeof(report));
      report.buttons = event->buttons; report.x = event->dx; report.y = event->dy;
      return mouse_event_try(mouse, &report);
    }
  return -EINVAL;
}
