/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_usb_hid.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "raspi4b_usb_hid.h"
#include "raspi4b_xhci_dma.h"
#include "raspi4b_xhci_owner.h"

static struct
{
  struct xhci_device_s *device;
  struct xhci_s *controller;
  unsigned int slot;
  bool retained;
  struct xhci_interrupt_endpoint_s in;
  struct usb_hid_boot_s hid;
  struct xhci_dma_buffer_s control;
} g_hid;

/* Kept outside task stacks, resident even after failed close/Halt. Distinct
 * cache lines prevent report invalidation from damaging EP0 OUT/LED data.
 */
static struct xhci_trb_s g_hid_ring[XHCI_DEFAULT_EP0_TRBS]
  __attribute__((aligned(4096)));
static uint8_t g_hid_control[USB_CONFIG_MAX_LENGTH]
  __attribute__((aligned(4096)));
static uint8_t g_hid_report[64] __attribute__((aligned(64)));
static uint8_t g_hid_scratch[64] __attribute__((aligned(64)));
static uint8_t g_hid_config[USB_CONFIG_MAX_LENGTH];

static int hid_control(void *context, uint8_t type, uint8_t request,
                         uint16_t value, uint16_t index, void *buffer,
                         size_t length, size_t *transferred)
{
  struct xhci_setup_s setup = { type, request, value, index, length };
  (void)context;
  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
  if (transferred == NULL || length > g_hid.control.size ||
      (length != 0 && (buffer == NULL || !(type & 128u))))
    { return -EINVAL; }
  int ret = xhci_device_control(g_hid.device, &setup,
                                length ? &g_hid.control : NULL, transferred);
  if (ret != 0) { return ret < 0 ? ret : -EIO; }
  if (*transferred > length) { return -EPROTO; }
  if (length) { memcpy(buffer, g_hid.control.cpu, *transferred); }
  return 0;
}

static int map_buffer(const struct raspi4b_pcie_resources_s *resources,
                        struct xhci_dma_buffer_s *buffer,
                        void *cpu, size_t size)
{
  buffer->cpu = cpu;
  buffer->size = size;
  int ret = raspi4b_xhci_dma_address(resources, cpu, size, &buffer->bus);
  if (ret != 0) { return ret; }
  if (buffer->bus - (uint64_t)(uintptr_t)cpu != g_hid.controller->dma_offset)
    { return -EINVAL; }
  return xhci_device_check_dma(g_hid.device, buffer, size);
}

int raspi4b_usb_hid_validate_selector(
  const struct raspi4b_usb_hid_selector_s *selector)
{
  if (selector == NULL || selector->root_port == 0 ||
      selector->root_port > 5u || selector->hub_port > 4u ||
      selector->vendor == 0 || selector->vendor > 65535u ||
      selector->product > 65535u || selector->configuration_index > 255u ||
      selector->interface_number > 255u ||
      (selector->protocol != USB_HID_BOOT_KEYBOARD &&
       selector->protocol != USB_HID_BOOT_MOUSE) ||
      selector->power_budget_ma > 500u)
    { return -EINVAL; }
  return 0;
}

static int check_target(struct xhci_device_s *device,
                          const struct raspi4b_usb_hid_selector_s *selector)
{
  int ret = raspi4b_usb_hid_validate_selector(selector);
  if (ret != 0) { return ret; }
  if (device == NULL || device->controller == NULL ||
      !device->controller->running || device->slot_id == 0 ||
      device->slot_id > device->controller->max_slots ||
      device->controller->devices[device->slot_id] != device)
    { return -ENODEV; }
  if (device->speed != 1u && device->speed != 2u && device->speed != 3u)
    { return -ENOTSUP; }
  if (device->root_port != selector->root_port ||
      (selector->hub_port == 0 ? device->parent != NULL :
       (device->parent == NULL || device->parent->parent != NULL ||
        device->parent_port != selector->hub_port)))
    { return -ENODEV; }
  if (device->configuration != 0) { return -EBUSY; }
  for (unsigned int id = 2; id < 32u; id++)
    if (device->bulk[id] != NULL) { return -EBUSY; }
  return 0;
}

int raspi4b_usb_hid_start(
  struct xhci_device_s *device,
  const struct raspi4b_pcie_resources_s *resources,
  const struct raspi4b_usb_hid_selector_s *selector,
  struct raspi4b_usb_hid_result_s *result)
{
  struct raspi4b_usb_hid_result_s local = { 0 };
  struct usb_hid_boot_workspace_s workspace;
  struct xhci_dma_buffer_s ring;
  struct usb_hid_boot_interface_s selected;
  const struct usb_config_control_s control = { hid_control, NULL };
  struct usb_hid_boot_match_s match;
  uint8_t identity[18];
  size_t transferred;
  int ret;

  if (result == NULL) { return -EINVAL; }
  if (!raspi4b_xhci_owner_held()) { ret = -EPERM; goto out; }
  if (g_hid.retained) { ret = -EBUSY; goto out; }
  ret = check_target(device, selector);
  if (ret != 0) { goto out; }
  memset(&g_hid, 0, sizeof(g_hid));
  g_hid.device = device;
  g_hid.controller = device->controller;
  g_hid.slot = device->slot_id;
  local.stage = 1;
  ret = map_buffer(resources, &g_hid.control, g_hid_control,
                    sizeof(g_hid_control));
  if (ret == 0) { ret = map_buffer(resources, &ring, g_hid_ring,
                                    sizeof(g_hid_ring)); }
  if (ret == 0) { ret = map_buffer(resources, &workspace.report, g_hid_report,
                                    sizeof(g_hid_report)); }
  if (ret == 0) { ret = map_buffer(resources, &workspace.scratch, g_hid_scratch,
                                    sizeof(g_hid_scratch)); }
  if (ret != 0) { goto out; }
  g_hid.retained = true;
  local.stage = 2;
  ret = hid_control(NULL, 0x80u, 6u, 0x0100u, 0, identity,
                      sizeof(identity), &transferred);
  if (ret != 0) { goto out; }
  if (transferred != sizeof(identity) || identity[0] != sizeof(identity) ||
      identity[1] != 1u || identity[17] == 0 ||
      identity[7] != device->max_packet)
    { ret = -EPROTO; goto out; }
  if (((unsigned int)identity[8] | (unsigned int)identity[9] << 8) != selector->vendor ||
      ((unsigned int)identity[10] | (unsigned int)identity[11] << 8) != selector->product)
    { ret = -ENODEV; goto out; }
  if (selector->configuration_index >= identity[17])
    { ret = -EINVAL; goto out; }
  match = (struct usb_hid_boot_match_s)
    { selector->interface_number, selector->protocol };
  local.stage = 3;
  ret = usb_config_read_hid_boot(&control, selector->configuration_index,
                                  g_hid_config, sizeof(g_hid_config),
                                  device->speed, &match, &selected);
  if (ret != 0) { goto out; }
  if (selected.max_power_ma > selector->power_budget_ma)
    { ret = -EACCES; goto out; }
  size_t config_length = (size_t)g_hid_config[2] |
                        (size_t)g_hid_config[3] << 8;
  local.configuration_value = selected.configuration_value;
  local.stage = 4;
  ret = xhci_interrupt_open(device, &g_hid.in, &ring, selected.in_address,
                              selected.in_max_packet, selected.in_interval);
  if (ret != 0) { goto out; }
  local.stage = 5;
  ret = hid_control(NULL, 0, 9u, selected.configuration_value, 0,
                      NULL, 0, &transferred);
  if (ret != 0) { goto out; }
  local.stage = 6;
  ret = usb_hid_boot_bind(&g_hid.hid, device, &g_hid.in, &workspace,
                           g_hid_config, config_length, &match);
  if (ret == 0) { local.stage = 7; }
out:
  local.error = ret;
  *result = local;
  return ret;
}

static int admission(void)
{
  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
  return g_hid.retained && g_hid.hid.self != NULL ? 0 : -ENODEV;
}

int raspi4b_usb_hid_submit(void)
{
  int ret = admission();
  return ret == 0 ? usb_hid_boot_submit(&g_hid.hid) : ret;
}

int raspi4b_usb_hid_poll(void)
{
  int ret = admission();
  return ret == 0 ? usb_hid_boot_poll(&g_hid.hid) : ret;
}

int raspi4b_usb_hid_read(struct usb_hid_boot_event_s *event)
{
  int ret = admission();
  return ret == 0 ? usb_hid_boot_read(&g_hid.hid, event) : ret;
}

int raspi4b_usb_hid_cancel(void)
{
  int ret = admission();
  return ret == 0 ? usb_hid_boot_cancel(&g_hid.hid) : ret;
}

int raspi4b_usb_hid_clear_stall(void)
{
  int ret = admission();
  return ret == 0 ? usb_hid_boot_clear_stall(&g_hid.hid) : ret;
}

int raspi4b_usb_hid_set_leds(unsigned int leds)
{
  int ret = admission();
  return ret == 0 ? usb_hid_boot_set_leds(&g_hid.hid, leds) : ret;
}

int raspi4b_usb_hid_release(void)
{
  int ret = admission();
  return ret == 0 ? usb_hid_boot_release(&g_hid.hid) : ret;
}

int raspi4b_usb_hid_retire(void)
{
  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
  if (!g_hid.retained) { return 0; }
  if (g_hid.device->controller != NULL || g_hid.device->slot_id != 0 ||
      g_hid.controller->devices[g_hid.slot] == g_hid.device ||
      g_hid.in.ring_state.device != NULL)
    { return -EBUSY; }
  if (g_hid.hid.self != NULL)
    {
      int ret = usb_hid_boot_retire(&g_hid.hid);
      if (ret != 0) { return ret; }
    }
  memset(&g_hid, 0, sizeof(g_hid));
  return 0;
}

bool raspi4b_usb_hid_retained(void)
{
  return g_hid.retained;
}
