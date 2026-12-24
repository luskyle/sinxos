/****************************************************************************
 * tests/usb/test_raspi4b_usb_storage_boot.c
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
#define CONFIG_RASPI4B_USB_STORAGE_SESSION 1
#define CONFIG_RASPI4B_USB_STORAGE_SELFTEST 1
#define CONFIG_RASPI4B_USB_STORAGE_ROOT_PORT 1
#define CONFIG_RASPI4B_USB_STORAGE_HUB_PORT 3
#define CONFIG_RASPI4B_USB_STORAGE_VENDOR 0x1234
#define CONFIG_RASPI4B_USB_STORAGE_PRODUCT 0x5678
#define CONFIG_RASPI4B_USB_STORAGE_CONFIGURATION_INDEX 4
#define CONFIG_RASPI4B_USB_STORAGE_INTERFACE 9
#define CONFIG_RASPI4B_USB_STORAGE_LUN 7
#define CONFIG_RASPI4B_USB_STORAGE_POWER_MA 100
#define CONFIG_RASPI4B_USB_STORAGE_FIRST_CRC 0x0552f411
#define CONFIG_RASPI4B_USB_STORAGE_LAST_CRC 0x3808af46
#include "bsp/arm64/raspi4b/src/raspi4b_shell.c"

static int bridge_error;
static int xhci_error;
static int storage_error;
static unsigned int xhci_calls;
static unsigned int storage_calls;
static unsigned int shell_calls;
static unsigned int close_calls;
static char output[16384];
static size_t used;
static bool supplied_crc;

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
{
  memset(r, 0, sizeof(*r));
  r->capability_count = 3;
  r->capability_msi = 1;
  r->capability_msix = 1;
  r->capability_pcie = 1;
  r->capability_interrupt_line = 7;
  r->capability_interrupt_pin = 1;
  r->intx_ready = 1;
  return bridge_error;
}
int raspi4b_pcie_xhci_selftest(struct raspi4b_pcie_bringup_result_s *r)
{ assert(!bridge_error); xhci_calls++; memset(r, 0, sizeof(*r)); return xhci_error; }
int raspi4b_xhci_selftest(struct raspi4b_xhci_result_s *r)
{ (void)r; assert(0); return -EIO; } /* No broad automatic port enumeration. */
int raspi4b_xhci_storage_selftest(
  const struct raspi4b_usb_storage_selector_s *s,
  struct raspi4b_xhci_storage_result_s *r)
{
  assert(!bridge_error && !xhci_error && xhci_calls == 1);
  assert(s->root_port == 1 && s->hub_port == 3 && s->vendor == 0x1234 &&
         s->product == 0x5678 && s->configuration_index == 4 &&
         s->interface_number == 9 && s->lun == 7 && s->power_budget_ma == 100);
  assert(s->verify_crc == supplied_crc);
  if (supplied_crc) { assert(s->first_crc == 0x0552f411 && s->last_crc == 0x3808af46); }
  storage_calls++;
  memset(r, 0, sizeof(*r));
  r->error = storage_error;
  r->operation_error = storage_error ? -EIO : 0;
  r->cleanup_error = storage_error == -EUCLEAN ? -ETIMEDOUT : 0;
  r->guard_released = storage_error == 0; /* A different client stays armed. */
  r->stage = 10;
  r->storage.stage = 9;
  r->storage.info.blocks = 1000000;
  r->storage.info.block_size = 512;
  r->storage.first_crc = 0x0552f411;
  r->storage.last_crc = 0x3808af46;
  r->storage.reads_completed = 4;
  r->storage.repeat_equal = true;
  r->storage.expected_crc_match = supplied_crc;
  return storage_error;
}
int sinxos_shell_run(const struct sinxos_shell_io_s *io)
{
  assert(strcmp(io->prompt, "sinxos-rpi4b> ") == 0 && io->read_char && io->write && io->reboot);
  assert(strstr(output, "USBSTORAGETEST MEDIA ") && !strstr(output, "XHCITEST BEGIN"));
  char ch = 0;
  assert(io->read_char(io->arg, &ch) == 0 && ch == 'x');
  shell_calls++;
  return 0;
}

int main(void)
{
#ifdef CONFIG_RASPI4B_USB_STORAGE_VERIFY_CRC
  supplied_crc = true;
#endif
  static const int errors[] = { 0, -EIO, -ETIMEDOUT };
  static const int storage_errors[] = { 0, -EIO, -EUCLEAN };
  unsigned int cases = 0;
  for (unsigned int b = 0; b < 3; b++)
    for (unsigned int x = 0; x < 3; x++)
      for (unsigned int s = 0; s < 3; s++)
        {
          bridge_error = errors[b]; xhci_error = errors[x]; storage_error = storage_errors[s];
          xhci_calls = storage_calls = shell_calls = close_calls = 0;
          used = 0; output[0] = 0;
          assert(sinxos_shell_main(0, NULL) == 0 && shell_calls == 1 && close_calls == 1);
          assert(xhci_calls == (bridge_error ? 0u : 1u));
          assert(storage_calls == (bridge_error || xhci_error ? 0u : 1u));
          assert(strstr(output, "root=1 hub=3 vid=0x1234 pid=0x5678 config_index=4 interface=9 lun=7 grant_ma=100"));
          if (storage_calls)
            {
              assert(strstr(output, "PCIEBRINGUP CAP error=0 count=3 msi=1 msix=1 pcie=1 line=7 pin=1"));
              assert(strstr(output, "PCIEBRINGUP INTX error=0 ready=1"));
              assert(!strstr(output, "USBSTORAGETEST SKIP"));
              assert(strstr(output, storage_error ? "USBSTORAGETEST FAIL" : "USBSTORAGETEST PASS"));
              assert(strstr(output, storage_error == 0 ?
                "watchdog_stopped=0 guard_released=1" :
                "watchdog_stopped=0 guard_released=0"));
              assert(strstr(output, "blocks=1000000 block_size=512 reads=4 first_crc=0x0552f411 last_crc=0x3808af46 repeat_equal=1"));
              assert(strstr(output, supplied_crc ? "expected_requested=1 expected_match=1" :
                                                   "expected_requested=0 expected_match=0"));
              if (storage_error == -EUCLEAN) { assert(strstr(output, "cleanup=-110")); }
            }
          else
            {
              char expected[96];
              snprintf(expected, sizeof(expected), "USBSTORAGETEST SKIP pcie_error=%d",
                       bridge_error ? bridge_error : xhci_error);
              assert(strstr(output, expected));
              assert(strstr(output, "USBSTORAGETEST FAIL") && !strstr(output, "USBSTORAGETEST PASS"));
            }
          cases++;
        }
  printf("Pi 4B actual storage boot entry passed: %u scenarios, CRC requested=%u; "
         "both PCIe gates, explicit selector, no broad probe, report and shell verified.\n",
         cases, supplied_crc);
  return 0;
}
