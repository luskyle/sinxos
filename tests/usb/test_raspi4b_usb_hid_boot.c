/****************************************************************************
 * tests/usb/test_raspi4b_usb_hid_boot.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual shell entry with modeled console and diagnostic APIs. Tests only
 * boot admission/reporting; the separate wire fixture tests actual drivers.
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#define CONFIG_DEVICE_TREE 1
#define CONFIG_RASPI4B_PCIE_SELFTEST 1
#define CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST 1
#define CONFIG_RASPI4B_XHCI_SELFTEST 1
#define CONFIG_RASPI4B_USB_HID_SESSION 1
#define CONFIG_RASPI4B_USB_HID_SELFTEST 1
#define CONFIG_RASPI4B_USB_HID_ROOT_PORT 1
#define CONFIG_RASPI4B_USB_HID_HUB_PORT 3
#define CONFIG_RASPI4B_USB_HID_VENDOR 0x1234
#define CONFIG_RASPI4B_USB_HID_PRODUCT 0x5678
#define CONFIG_RASPI4B_USB_HID_CONFIGURATION_INDEX 4
#define CONFIG_RASPI4B_USB_HID_INTERFACE 9
#ifndef TEST_HID_PROTOCOL
#define TEST_HID_PROTOCOL 1
#endif
#define CONFIG_RASPI4B_USB_HID_PROTOCOL TEST_HID_PROTOCOL
#define CONFIG_RASPI4B_USB_HID_POWER_MA 100
#define CONFIG_RASPI4B_USB_HID_EXPECT_EVENTS 2
#define CONFIG_RASPI4B_USB_HID_EXPECT_CRC (TEST_HID_PROTOCOL == 1 ? 0x6d457a5c : 0xdc7f823c)
#define CONFIG_RASPI4B_USB_HID_TIMEOUT_MS 5000
#include "bsp/arm64/raspi4b/src/raspi4b_shell.c"

static int bridge_error;
static int xhci_error;
static int hid_error;
static unsigned int xhci_calls;
static unsigned int hid_calls;
static unsigned int shell_calls;
static unsigned int close_calls;
static char output[16384];
static size_t used;

const char *fdt_get(void) { return "model"; }
uint32_t fdt_get_size(void) { return 6; }
int raspi4b_reset(void) { return -ENOSYS; }
void raspi4b_console_error(const char *message, int error)
{ (void)message; (void)error; assert(0); }
int file_open(struct file *f, const char *path, int flags, ...)
{
  assert(strcmp(path, "/dev/console") == 0 && flags == O_RDWR);
  f->opened = 1;
  return 0;
}
int file_close(struct file *f)
{ assert(f->opened && shell_calls == 1); f->opened = 0; close_calls++; return 0; }
ssize_t file_read(struct file *f, void *buffer, size_t length)
{ assert(f->opened && length == 1); *(char *)buffer = 'x'; return 1; }
ssize_t file_write(struct file *f, const void *buffer, size_t length)
{
  assert(f->opened && used + length < sizeof(output));
  memcpy(output + used, buffer, length);
  used += length; output[used] = 0;
  return length;
}
int raspi4b_pcie_resources(const void *fdt, unsigned int size,
                            struct raspi4b_pcie_resources_s *r)
{ assert(fdt && size == 6); memset(r, 0, sizeof(*r)); return 0; }
int raspi4b_pcie_bringup_selftest(struct raspi4b_pcie_bringup_result_s *r)
{ memset(r, 0, sizeof(*r)); return bridge_error; }
int raspi4b_pcie_xhci_selftest(struct raspi4b_pcie_bringup_result_s *r)
{ assert(!bridge_error); xhci_calls++; memset(r, 0, sizeof(*r)); return xhci_error; }
int raspi4b_xhci_selftest(struct raspi4b_xhci_result_s *r)
{ (void)r; assert(0); return -EIO; } /* No broad automatic port enumeration. */

int raspi4b_xhci_hid_selftest(const struct raspi4b_xhci_hid_plan_s *plan,
  struct raspi4b_xhci_hid_result_s *r)
{
  const struct raspi4b_usb_hid_selector_s *s = &plan->selector;
  assert(!bridge_error && !xhci_error && xhci_calls == 1u);
  assert(s->root_port == 1 && s->hub_port == 3 && s->vendor == 0x1234 &&
         s->product == 0x5678 && s->configuration_index == 4 &&
         s->interface_number == 9 && s->protocol == TEST_HID_PROTOCOL &&
         s->power_budget_ma == 100);
  assert(plan->expected_events == 2u &&
         plan->expected_crc == CONFIG_RASPI4B_USB_HID_EXPECT_CRC &&
         plan->timeout_ms == 5000u);
  hid_calls++;
  memset(r, 0, sizeof(*r));
  r->host.error = hid_error;
  r->host.operation_error = hid_error ? -EIO : 0;
  r->host.cleanup_error = hid_error == -EUCLEAN ? -ETIMEDOUT : 0;
  r->host.guard_released = hid_error == 0; /* A different client stays armed. */
  r->host.stage = 10; r->hid.stage = 7; r->reports = 2; r->events = 2;
  r->crc = plan->expected_crc;
  if (s->protocol == 1u)
    {
      r->input[0] = (struct usb_hid_boot_event_s){ .type = 1, .usage = 4, .value = 1 };
      r->input[1] = (struct usb_hid_boot_event_s){ .type = 1, .usage = 4 };
    }
  else
    {
      r->input[0] = (struct usb_hid_boot_event_s)
        { .type = 2, .buttons = 1, .dx = -1, .dy = 2 };
      r->input[1] = (struct usb_hid_boot_event_s){ .type = 2 };
    }
  return hid_error;
}

int sinxos_shell_run(const struct sinxos_shell_io_s *io)
{
  assert(strcmp(io->prompt, "sinxos-rpi4b> ") == 0 && io->read_char && io->write && io->reboot);
  assert(strstr(output, "USBHIDTEST INPUT ") && !strstr(output, "XHCITEST BEGIN") &&
         !strstr(output, "USBSTORAGETEST BEGIN"));
  char ch = 0;
  assert(io->read_char(io->arg, &ch) == 0 && ch == 'x');
  shell_calls++;
  return 0;
}

int main(void)
{
  static const int errors[] = { 0, -EIO, -ETIMEDOUT };
  static const int hid_errors[] = { 0, -EIO, -EUCLEAN };
  unsigned int cases = 0;
  for (unsigned int b = 0; b < 3u; b++)
    for (unsigned int x = 0; x < 3u; x++)
      for (unsigned int h = 0; h < 3u; h++)
        {
          bridge_error = errors[b]; xhci_error = errors[x]; hid_error = hid_errors[h];
          xhci_calls = hid_calls = shell_calls = close_calls = 0;
          used = 0; output[0] = 0;
          assert(sinxos_shell_main(0, NULL) == 0 && shell_calls == 1u && close_calls == 1u);
          assert(xhci_calls == (bridge_error ? 0u : 1u));
          assert(hid_calls == (bridge_error || xhci_error ? 0u : 1u));
          char selector[160];
          snprintf(selector, sizeof(selector),
            "root=1 hub=3 vid=0x1234 pid=0x5678 config_index=4 interface=9 protocol=%u grant_ma=100",
            TEST_HID_PROTOCOL);
          assert(strstr(output, selector) && strstr(output, "expect_events=2") &&
                 strstr(output, "timeout_ms=5000"));
          assert(strstr(output, TEST_HID_PROTOCOL == 1 ?
                          "expect_crc=0x6d457a5c" : "expect_crc=0xdc7f823c"));
          if (hid_calls)
            {
              assert(!strstr(output, "USBHIDTEST SKIP"));
              assert(strstr(output, hid_error ? "USBHIDTEST FAIL" : "USBHIDTEST PASS"));
              assert(strstr(output, "reports=2 events=2"));
              assert(strstr(output, hid_error == 0 ?
                "watchdog_stopped=0 guard_released=1" :
                "watchdog_stopped=0 guard_released=0"));
              assert(strstr(output, TEST_HID_PROTOCOL == 1 ?
                "EVENT n=0 type=1 usage=4 value=1 buttons=0 dx=0 dy=0" :
                "EVENT n=0 type=2 usage=0 value=0 buttons=1 dx=-1 dy=2"));
              if (hid_error == -EUCLEAN) { assert(strstr(output, "cleanup=-110")); }
            }
          else
            {
              char expected[96];
              snprintf(expected, sizeof(expected), "USBHIDTEST SKIP pcie_error=%d",
                         bridge_error ? bridge_error : xhci_error);
              assert(strstr(output, expected) && strstr(output, "USBHIDTEST FAIL") &&
                     !strstr(output, "USBHIDTEST PASS") && !strstr(output, "USBHIDTEST EVENT"));
            }
          cases++;
        }
  printf("Pi 4B actual HID boot entry passed: %u scenarios, protocol=%u; both PCIe gates, explicit selector/count/CRC/deadline, event trace and shell verified.\n",
           cases, TEST_HID_PROTOCOL);
  return 0;
}
