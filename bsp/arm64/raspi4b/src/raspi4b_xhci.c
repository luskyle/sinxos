/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_xhci.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/cache.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include <arch/chip/chip.h>
#include "sinxos/arch/arm64/arm64_arch.h"
#include "drivers/usb/xhci.h"
#include "drivers/usb/usb_hub.h"
#include "drivers/watchdog/bcm2835_pm_wdt.h"
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
#include "drivers/watchdog/bcm2835_pm_guard.h"
#endif

#include "raspi4b_pcie.h"
#include "raspi4b_xhci.h"
#include "raspi4b_xhci_owner.h"
#include "raspi4b_xhci_dma.h"
#ifdef CONFIG_RASPI4B_USB_STORAGE_SESSION
#include "raspi4b_usb_storage.h"
#endif
#ifdef CONFIG_RASPI4B_USB_HID_SESSION
#include "raspi4b_usb_hid.h"
#endif
#ifdef CONFIG_RASPI4B_USB_HID_RUNTIME
#include "raspi4b_pcie_internal.h"
#include "raspi4b_usb_hid_runtime.h"
static bool g_xhci_runtime_claimed;
#endif

#define XHCI_PM_BASE             (CONFIG_DEVICEIO_BASEADDR + 0x100000u)
#define XHCI_PM_SIZE             0x114u
#define XHCI_WDT_TIMEOUT_SECONDS 15u
#define XHCI_MAX_RESULT_PORTS    5u
#define XHCI_SCRATCHPAD_MAX      32u
#define XHCI_TRANSFER_BUFFER_SIZE 256u

static uint64_t g_xhci_dcbaa[XHCI_DCBA_ENTRIES]
  __attribute__((aligned(64)));
static uint64_t g_xhci_scratchpad_array[XHCI_SCRATCHPAD_MAX]
  __attribute__((aligned(64)));
static uint8_t g_xhci_scratchpad_pages[XHCI_SCRATCHPAD_MAX *
                                       XHCI_DEFAULT_PAGE_SIZE]
  __attribute__((aligned(XHCI_DEFAULT_PAGE_SIZE)));
static struct xhci_trb_s g_xhci_command_ring[XHCI_DEFAULT_COMMAND_TRBS]
  __attribute__((aligned(4096)));
static struct xhci_trb_s g_xhci_event_ring[XHCI_DEFAULT_EVENT_TRBS]
  __attribute__((aligned(4096)));
static struct xhci_erst_entry_s g_xhci_erst[1]
  __attribute__((aligned(64)));
static uint32_t g_xhci_input_context[XHCI_INPUT_CONTEXT_SIZE / 4u]
  __attribute__((aligned(64)));
static uint32_t g_xhci_device_context[XHCI_DEVICE_CONTEXT_SIZE / 4u]
  __attribute__((aligned(64)));
static struct xhci_trb_s g_xhci_ep0_ring[XHCI_DEFAULT_EP0_TRBS]
  __attribute__((aligned(4096)));
static uint8_t g_xhci_transfer_buffer[XHCI_TRANSFER_BUFFER_SIZE]
  __attribute__((aligned(64)));

/* Each additional root device retains its own DMA context and EP0 ring.
 * The controller input context and data buffer are used synchronously.
 */
static struct xhci_device_s g_xhci_root_devices[XHCI_MAX_RESULT_PORTS - 1u];
static uint32_t g_xhci_root_contexts[XHCI_MAX_RESULT_PORTS - 1u]
                                    [XHCI_DEVICE_CONTEXT_SIZE / 4u]
  __attribute__((aligned(64)));
static struct raspi4b_xhci_ring_s
{
  struct xhci_trb_s trbs[XHCI_DEFAULT_EP0_TRBS];
} __attribute__((aligned(4096)))
  g_xhci_root_rings[XHCI_MAX_RESULT_PORTS - 1u];

static struct xhci_s g_xhci;

#if defined(CONFIG_RASPI4B_XHCI_HUB_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_RUNTIME)
static struct xhci_device_s g_xhci_children[4];
static uint32_t g_xhci_child_contexts[4][XHCI_DEVICE_CONTEXT_SIZE / 4u]
  __attribute__((aligned(64)));
static struct raspi4b_xhci_ring_s g_xhci_child_rings[4];

struct raspi4b_xhci_hub_session_s
{
  uint32_t original_power;
  uint32_t power_attempted;
  uint32_t reset_attempted;
  bool snapshot;
};
#endif

#if defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_RUNTIME)
static bool g_xhci_target_fault;
static struct bcm2835_pm_wdt_s g_xhci_target_wdt;
#endif

static bool raspi4b_xhci_class_retained(void)
{
#ifdef CONFIG_RASPI4B_USB_STORAGE_SESSION
  if (raspi4b_usb_storage_retained()) { return true; }
#endif
#ifdef CONFIG_RASPI4B_USB_HID_SESSION
  if (raspi4b_usb_hid_retained()) { return true; }
#endif
  return false;
}

int raspi4b_xhci_admit_pcie(void)
{
  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
#if defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_RUNTIME)
  if (g_xhci_target_fault) { return -EUCLEAN; }
#endif
#ifdef CONFIG_RASPI4B_USB_HID_RUNTIME
  if (g_xhci_runtime_claimed) { return -EBUSY; }
#endif
  return g_xhci.running || raspi4b_xhci_class_retained() ? -EBUSY : 0;
}

struct raspi4b_xhci_control_s
{
  struct xhci_device_s *device;
  struct xhci_dma_buffer_s buffer;
};

static int raspi4b_xhci_control(void *context, uint8_t request_type,
                                uint8_t request, uint16_t value,
                                uint16_t index, void *buffer, size_t length,
                                size_t *transferred)
{
  struct raspi4b_xhci_control_s *control = context;
  struct xhci_setup_s setup;
  struct xhci_dma_buffer_s *data = NULL;
  int ret;

  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
  if (length > control->buffer.size || (length != 0 && buffer == NULL) ||
      transferred == NULL)
    {
      return -EINVAL;
    }

  memset(&setup, 0, sizeof(setup));
  setup.request_type = request_type;
  setup.request = request;
  setup.value = value;
  setup.index = index;
  setup.length = (uint16_t)length;
  if (length != 0)
    {
      data = &control->buffer;
      if ((request_type & 0x80u) == 0)
        {
          memcpy(data->cpu, buffer, length);
        }
    }

  ret = xhci_device_control(control->device, &setup, data, transferred);
  if (ret == 0 && length != 0 && (request_type & 0x80u) != 0)
    {
      if (*transferred > length)
        {
          return -EIO;
        }

      memcpy(buffer, data->cpu, *transferred);
    }

  return ret;
}

static uint32_t raspi4b_xhci_io_read32(void *arg, uintptr_t address)
{
  (void)arg;
  return getreg32((unsigned long)address);
}

static void raspi4b_xhci_io_write32(void *arg, uintptr_t address,
                                    uint32_t value)
{
  (void)arg;
  putreg32(value, (unsigned long)address);
}

static void raspi4b_xhci_io_delay_us(void *arg, unsigned int microseconds)
{
  (void)arg;
  up_udelay(microseconds);
}

static void raspi4b_xhci_io_flush(void *arg, const void *address, size_t size)
{
  (void)arg;
  up_flush_dcache((uintptr_t)address, (uintptr_t)address + size);
}

static void raspi4b_xhci_io_invalidate(void *arg, const void *address,
                                       size_t size)
{
  (void)arg;
  up_invalidate_dcache((uintptr_t)address, (uintptr_t)address + size);
}

static int raspi4b_xhci_setup_workspace(
  const struct raspi4b_pcie_resources_s *resources,
  struct xhci_workspace_s *workspace)
{
  int ret;

  memset(workspace, 0, sizeof(*workspace));

  workspace->dcbaa.cpu = g_xhci_dcbaa;
  workspace->dcbaa.size = sizeof(g_xhci_dcbaa);
  workspace->scratchpad_array.cpu = g_xhci_scratchpad_array;
  workspace->scratchpad_array.size = sizeof(g_xhci_scratchpad_array);
  workspace->scratchpad_pages.cpu = g_xhci_scratchpad_pages;
  workspace->scratchpad_pages.size = sizeof(g_xhci_scratchpad_pages);
  workspace->command_ring.cpu = g_xhci_command_ring;
  workspace->command_ring.size = sizeof(g_xhci_command_ring);
  workspace->event_ring.cpu = g_xhci_event_ring;
  workspace->event_ring.size = sizeof(g_xhci_event_ring);
  workspace->erst.cpu = g_xhci_erst;
  workspace->erst.size = sizeof(g_xhci_erst);
  workspace->input_context.cpu = g_xhci_input_context;
  workspace->input_context.size = sizeof(g_xhci_input_context);
  workspace->device_context.cpu = g_xhci_device_context;
  workspace->device_context.size = sizeof(g_xhci_device_context);
  workspace->ep0_ring.cpu = g_xhci_ep0_ring;
  workspace->ep0_ring.size = sizeof(g_xhci_ep0_ring);

  ret = raspi4b_xhci_dma_address(resources, workspace->dcbaa.cpu,
                                 workspace->dcbaa.size,
                                 &workspace->dcbaa.bus);
  if (ret == 0)
    {
      ret = raspi4b_xhci_dma_address(resources,
                                     workspace->scratchpad_array.cpu,
                                     workspace->scratchpad_array.size,
                                     &workspace->scratchpad_array.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_dma_address(resources,
                                     workspace->scratchpad_pages.cpu,
                                     workspace->scratchpad_pages.size,
                                     &workspace->scratchpad_pages.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_dma_address(resources,
                                     workspace->command_ring.cpu,
                                     workspace->command_ring.size,
                                     &workspace->command_ring.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_dma_address(resources, workspace->event_ring.cpu,
                                     workspace->event_ring.size,
                                     &workspace->event_ring.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_dma_address(resources, workspace->erst.cpu,
                                     workspace->erst.size,
                                     &workspace->erst.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_dma_address(resources,
                                     workspace->input_context.cpu,
                                     workspace->input_context.size,
                                     &workspace->input_context.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_dma_address(resources,
                                     workspace->device_context.cpu,
                                     workspace->device_context.size,
                                     &workspace->device_context.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_dma_address(resources, workspace->ep0_ring.cpu,
                                     workspace->ep0_ring.size,
                                     &workspace->ep0_ring.bus);
    }

  return ret;
}

static unsigned int raspi4b_xhci_ep0_packet(unsigned int speed)
{
  switch (speed)
    {
      case 2u:
      case 1u:
        return 8u;
      case 3u:
        return 64u;
      case 4u:
      case 5u:
        return 512u;
      default:
        return 0u;
    }
}

static int raspi4b_xhci_read_identity(
  struct xhci_device_s *device, const struct xhci_dma_buffer_s *buffer,
  uint8_t *descriptor, struct raspi4b_xhci_identity_s *identity)
{
  struct raspi4b_xhci_control_s transport;
  struct raspi4b_xhci_identity_s found;
  uint8_t header[8];
  uint8_t full[18];
  size_t transferred;
  unsigned int packet;
  int ret;

  transport.device = device;
  transport.buffer = *buffer;
  ret = raspi4b_xhci_control(&transport, 0x80u, 6u, 0x0100u, 0,
                               header, sizeof(header), &transferred);
  if (ret < 0)
    {
      return ret;
    }
  if (transferred != sizeof(header) || header[0] != sizeof(full) ||
      header[1] != 1u)
    {
      return -EPROTO;
    }
  packet = header[7];
  if (device->speed >= 4u)
    {
      if (packet != 9u)
        {
          return -EPROTO;
        }
      packet = 512u;
    }
  ret = xhci_device_update_ep0_packet(device, packet);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_xhci_control(&transport, 0x80u, 6u, 0x0100u, 0,
                               full, sizeof(full), &transferred);
  if (ret < 0)
    {
      return ret;
    }
  if (transferred != sizeof(full) || memcmp(full, header, sizeof(header)) != 0)
    {
      return -EPROTO;
    }
  found.slot = device->slot_id;
  found.speed = device->speed;
  found.max_packet = device->max_packet;
  found.vendor = (unsigned int)full[8] | ((unsigned int)full[9] << 8);
  found.product = (unsigned int)full[10] | ((unsigned int)full[11] << 8);
  found.parent_slot = device->parent != NULL ? device->parent->slot_id : 0;
  found.parent_port = device->parent_port;
  found.route = device->route;
  found.tt_slot = device->tt_slot;
  found.tt_port = device->tt_port;
  if (descriptor != NULL)
    {
      memcpy(descriptor, full, sizeof(full));
    }
  *identity = found;
  return 0;
}

#if defined(CONFIG_RASPI4B_XHCI_HUB_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_RUNTIME)
static int raspi4b_xhci_time_ms(void *context, uint64_t *milliseconds)
{
  uint64_t frequency = read_sysreg(cntfrq_el0);
  uint64_t count = read_sysreg(cntvct_el0);
  (void)context;
  if (frequency < 1000u || frequency > UINT32_MAX)
    {
      return -EIO;
    }
  *milliseconds = (count / frequency) * 1000u +
                  (count % frequency) * 1000u / frequency;
  return 0;
}

static void raspi4b_xhci_delay_ms(void *context, unsigned int milliseconds)
{
  (void)context;
  while (milliseconds-- != 0) { up_udelay(1000u); }
}
#endif

#ifdef CONFIG_RASPI4B_XHCI_HUB_SELFTEST
static int raspi4b_xhci_enumerate_children(
  const struct usb_hub_s *hub, const struct xhci_dma_buffer_s *data,
  const struct raspi4b_pcie_resources_s *resources,
  struct raspi4b_xhci_hub_session_s *session,
  struct raspi4b_xhci_result_s *result)
{
  const struct usb_hub_timing_s timing =
    { raspi4b_xhci_time_ms, raspi4b_xhci_delay_ms, NULL, 2000u };
  struct usb_hub_status_s state;
  struct xhci_device_s *parent = &g_xhci.default_device;
  unsigned int port;
  int ret;

  if (hub->ports > 4u ||
      (parent->speed == 3u && result->device_protocol != 1u &&
       result->device_protocol != 2u) ||
      (parent->speed == 1u && result->device_protocol != 0))
    {
      return -ENOTSUP;
    }
  /* Configuration selects alternate zero: a multi-TT-capable USB 2.0 hub
   * still uses one TT until SET_INTERFACE selects its multi-TT alternate.
   */
  ret = xhci_device_configure_hub(parent, hub->ports, false,
                    parent->speed == 3u ? (hub->characteristics >> 5) & 3u : 0);
  if (ret < 0) { return ret; }
  for (port = 1; port <= hub->ports; port++)
    {
      ret = usb_hub_read_port_status(hub, port, &state);
      if (ret < 0) { return ret; }
      if ((state.status & USB_HUB_PORT_OVERCURRENT) || (state.change & 8u))
        {
          return -EIO;
        }
      if (state.status & USB_HUB_PORT_POWER)
        {
          session->original_power |= 1u << (port - 1u);
        }
    }
  session->snapshot = true;
  result->hub_power_before = session->original_power;
  for (port = 1; port <= hub->ports; port++)
    {
      if ((session->original_power & (1u << (port - 1u))) == 0)
        {
          session->power_attempted |= 1u << (port - 1u);
          result->hub_power_added = session->power_attempted;
          ret = usb_hub_port_power(hub, port, true);
          if (ret < 0) { return ret; }
        }
    }
  raspi4b_xhci_delay_ms(NULL, hub->power_good_ms + 100u);
  for (port = 1; port <= hub->ports; port++)
    {
      struct usb_hub_port_result_s reset;
      struct xhci_device_workspace_s workspace;
      unsigned int i = port - 1u;
      ret = usb_hub_read_port_status(hub, port, &state);
      if (ret < 0) { return ret; }
      if ((state.status & USB_HUB_PORT_POWER) == 0 ||
          (state.status & USB_HUB_PORT_OVERCURRENT) || (state.change & 8u))
        {
          return -EIO;
        }
      if ((state.status & USB_HUB_PORT_CONNECTION) == 0) { continue; }
      session->reset_attempted |= 1u << i;
      result->hub_reset_attempted = session->reset_attempted;
      ret = usb_hub_port_reset(hub, port, &timing, &reset);
      if (ret < 0) { return ret; }
      workspace.device_context.cpu = g_xhci_child_contexts[i];
      workspace.device_context.size = sizeof(g_xhci_child_contexts[i]);
      workspace.ep0_ring.cpu = g_xhci_child_rings[i].trbs;
      workspace.ep0_ring.size = sizeof(g_xhci_child_rings[i].trbs);
      ret = raspi4b_xhci_dma_address(resources, workspace.device_context.cpu,
               workspace.device_context.size, &workspace.device_context.bus);
      if (ret == 0)
        {
          ret = raspi4b_xhci_dma_address(resources, workspace.ep0_ring.cpu,
                   workspace.ep0_ring.size, &workspace.ep0_ring.bus);
        }
      if (ret == 0)
        {
          ret = xhci_device_open_child(parent, &g_xhci_children[i], &workspace,
                   port, reset.speed, raspi4b_xhci_ep0_packet(reset.speed));
        }
      if (ret == 0)
        {
          ret = raspi4b_xhci_read_identity(&g_xhci_children[i], data, NULL,
                                         &result->child_identity[i]);
        }
      if (ret < 0) { return ret; }
      result->child_devices++;
    }
  return 0;
}

static int raspi4b_xhci_close_children(
  const struct usb_hub_s *hub, struct raspi4b_xhci_hub_session_s *session,
  struct raspi4b_xhci_result_s *result)
{
  struct usb_hub_status_s state;
  int ret;

  for (int i = 3; i >= 0; i--)
    {
      if (g_xhci_children[i].controller != NULL)
        {
          ret = xhci_device_close(&g_xhci_children[i]);
          if (ret < 0) { return ret; }
          result->slots_closed++;
        }
    }
  if (!session->snapshot) { return 0; }
  for (unsigned int port = 1; port <= hub->ports; port++)
    {
      if (session->reset_attempted & (1u << (port - 1u)))
        {
          ret = usb_hub_port_disable(hub, port);
          if (ret < 0) { return ret; }
          result->hub_ports_disabled |= 1u << (port - 1u);
        }
    }
  for (unsigned int port = 1; port <= hub->ports; port++)
    {
      if (session->power_attempted & (1u << (port - 1u)))
        {
          ret = usb_hub_port_power(hub, port, false);
          if (ret < 0) { return ret; }
        }
    }
  for (unsigned int port = 1; port <= hub->ports; port++)
    {
      ret = usb_hub_read_port_status(hub, port, &state);
      if (ret < 0) { return ret; }
      if ((state.status & USB_HUB_PORT_OVERCURRENT) || (state.change & 8u))
        {
          return -EIO;
        }
      if (((state.status & USB_HUB_PORT_POWER) != 0) !=
            ((session->original_power & (1u << (port - 1u))) != 0))
        {
          return -EIO;
        }
      if ((session->reset_attempted & (1u << (port - 1u))) &&
          (state.status & (USB_HUB_PORT_ENABLE | USB_HUB_PORT_RESET)))
        {
          return -EIO;
        }
    }
  result->hub_cleanup_ok = 1u;
  return 0;
}
#endif

static void raspi4b_xhci_parse_interfaces(
  const uint8_t *data, size_t length, struct raspi4b_xhci_result_s *result)
{
  size_t offset = 0;

  while (offset + 2u <= length)
    {
      uint8_t descriptor_length = data[offset];
      uint8_t descriptor_type = data[offset + 1u];

      if (descriptor_length < 2u || offset + descriptor_length > length)
        {
          break;
        }

      if (descriptor_type == 4u && descriptor_length >= 9u &&
          result->interface_class == 0)
        {
          result->interface_class = data[offset + 5u];
          result->interface_subclass = data[offset + 6u];
          result->interface_protocol = data[offset + 7u];
        }

      offset += descriptor_length;
    }
}

static int raspi4b_xhci_selftest_locked(struct raspi4b_xhci_result_s *result)
{
  static const struct xhci_io_s io =
  {
    .read32 = raspi4b_xhci_io_read32,
    .write32 = raspi4b_xhci_io_write32,
    .delay_us = raspi4b_xhci_io_delay_us,
    .flush_dcache = raspi4b_xhci_io_flush,
    .invalidate_dcache = raspi4b_xhci_io_invalidate,
    .arg = NULL,
  };
  struct raspi4b_pcie_resources_s resources;
  struct raspi4b_xhci_result_s local;
  struct xhci_workspace_s workspace;
  struct xhci_dma_buffer_s data;
  struct xhci_setup_s setup;
  struct raspi4b_xhci_control_s transport;
  struct usb_hub_control_s control;
  struct usb_hub_s hub;
#ifdef CONFIG_RASPI4B_XHCI_HUB_SELFTEST
  struct raspi4b_xhci_hub_session_s hub_session = { 0 };
  bool hub_ready = false;
  bool hub_cleanup_attempted = false;
#endif
  struct bcm2835_pm_wdt_s wdt;
  uint64_t dma_offset;
  uint64_t transfer_bus;
  size_t transferred;
  uint32_t portsc;
  uint32_t connected_mask = 0;
  unsigned int connected_port = 0;
  unsigned int connected_speed = 0;
  unsigned int port;
  unsigned int attempt;
  unsigned int stage = 1;
  bool wdt_started = false;
  bool controller_attempted = false;
  int stop_ret;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }

  memset(&local, 0, sizeof(local));
#ifdef CONFIG_RASPI4B_USB_HID_RUNTIME
  if (g_xhci_runtime_claimed)
    { local.error = -EBUSY; *result = local; return -EBUSY; }
#endif
#if defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_RUNTIME)
  if (g_xhci_target_fault)
    {
      local.error = -EUCLEAN;
      *result = local;
      return -EUCLEAN;
    }
#endif
  if (raspi4b_xhci_class_retained())
    {
      local.error = -EBUSY;
      *result = local;
      return -EBUSY;
    }
  if (g_xhci.running)
    {
      /* Preserve all DMA objects and the existing watchdog after a failed
       * stop. Do not silently erase the recovery state on another test.
       */
      local.error = -EBUSY;
      *result = local;
      return -EBUSY;
    }

  ret = raspi4b_pcie_resources(fdt_get(), fdt_get_size(), &resources);
  if (ret < 0)
    {
      goto out;
    }

  if (resources.cpu_address != RASPI4B_PCIE_CPU_WINDOW_BASE ||
      resources.window_size < RASPI4B_PCIE_CPU_WINDOW_SIZE ||
      resources.dma_address < resources.dma_cpu_address ||
      resources.dma_size == 0)
    {
      ret = -EINVAL;
      goto out;
    }

  ret = raspi4b_xhci_setup_workspace(&resources, &workspace);
  if (ret < 0)
    {
      goto out;
    }

  ret = raspi4b_xhci_dma_address(&resources, g_xhci_transfer_buffer,
                                 sizeof(g_xhci_transfer_buffer),
                                 &transfer_bus);
  if (ret < 0)
    {
      goto out;
    }

  ret = bcm2835_pm_wdt_initialize(&wdt, XHCI_PM_BASE, XHCI_PM_SIZE);
  if (ret < 0)
    {
      goto out;
    }

  stage = 2;
  ret = bcm2835_pm_wdt_start(&wdt, XHCI_WDT_TIMEOUT_SECONDS);
  if (ret < 0)
    {
      goto out;
    }

  wdt_started = true;
  stage = 3;
  dma_offset = resources.dma_address - resources.dma_cpu_address;
  controller_attempted = true;
  ret = xhci_initialize(&g_xhci, (uintptr_t)resources.cpu_address, &io,
                        &workspace, dma_offset);
  local.caplength = g_xhci.caplength;
  local.version = g_xhci.version;
  local.max_slots = g_xhci.max_slots;
  local.max_interrupters = g_xhci.max_interrupters;
  local.max_ports = g_xhci.max_ports;
  local.scratchpads = g_xhci.scratchpad_count;
  local.usbcmd = g_xhci.usbcmd;
  local.usbsts = g_xhci.usbsts;
  if (ret < 0)
    {
      goto out;
    }

  if (local.max_ports > XHCI_MAX_RESULT_PORTS)
    {
      ret = -ENOTSUP;
      goto out;
    }

  stage = 4;
  ret = xhci_power_ports(&g_xhci);
  if (ret < 0)
    {
      goto out;
    }

  for (port = 1; port <= g_xhci.max_ports; port++)
    {
      portsc = 0;
      ret = xhci_port_read(&g_xhci, port, &portsc);
      if (ret < 0)
        {
          goto out;
        }

      if ((portsc & 1u) != 0)
        {
          connected_mask |= 1u << (port - 1u);
          ret = xhci_port_reset(&g_xhci, port, &portsc);
          if (ret < 0)
            {
              local.portsc[port - 1u] = portsc;
              goto out;
            }

          if (connected_port == 0)
            {
              connected_port = port;
              connected_speed = (portsc >> 10) & 0xfu;
            }
        }

      local.portsc[port - 1u] = portsc;
    }

  local.connected_mask = connected_mask;
  local.connected_port = connected_port;
  local.connected_speed = connected_speed;
  if (connected_port == 0)
    {
      ret = -ENODEV;
      goto out;
    }

  local.ep0_max_packet = raspi4b_xhci_ep0_packet(connected_speed);
  if (local.ep0_max_packet == 0)
    {
      ret = -ENOTSUP;
      goto out;
    }

  stage = 5;
  ret = xhci_enable_slot(&g_xhci, &local.slot_id);
  if (ret < 0)
    {
      goto out;
    }

  for (attempt = 0; attempt < 128u; attempt++)
    {
      ret = xhci_noop(&g_xhci);
      if (ret < 0)
        {
          goto out;
        }

      local.noop_commands++;
    }

  stage = 6;
  ret = xhci_address_device(&g_xhci, local.slot_id, connected_port,
                            connected_speed, local.ep0_max_packet);
  if (ret < 0)
    {
      goto out;
    }

  stage = 7;
  memset(g_xhci_transfer_buffer, 0, sizeof(g_xhci_transfer_buffer));
  memset(&setup, 0, sizeof(setup));
  memset(&data, 0, sizeof(data));
  setup.request_type = 0x80u;
  setup.request = 6u;
  setup.value = 0x0100u;
  setup.index = 0;
  setup.length = 18u;
  data.cpu = g_xhci_transfer_buffer;
  data.bus = transfer_bus;
  data.size = sizeof(g_xhci_transfer_buffer);
  ret = raspi4b_xhci_read_identity(&g_xhci.default_device, &data,
               g_xhci_transfer_buffer,
               &local.root_identity[connected_port - 1u]);
  if (ret < 0)
    {
      goto out;
    }

  local.root_devices = 1u;
  local.ep0_max_packet = g_xhci.default_device.max_packet;
  local.device_descriptor_length = g_xhci_transfer_buffer[0];
  local.device_descriptor_type = g_xhci_transfer_buffer[1];
  local.usb_version = (uint32_t)g_xhci_transfer_buffer[2] |
                      ((uint32_t)g_xhci_transfer_buffer[3] << 8);
  local.device_class = g_xhci_transfer_buffer[4];
  local.device_subclass = g_xhci_transfer_buffer[5];
  local.device_protocol = g_xhci_transfer_buffer[6];
  local.max_packet_size0 = g_xhci_transfer_buffer[7];
  local.vendor_id = (uint32_t)g_xhci_transfer_buffer[8] |
                    ((uint32_t)g_xhci_transfer_buffer[9] << 8);
  local.product_id = (uint32_t)g_xhci_transfer_buffer[10] |
                     ((uint32_t)g_xhci_transfer_buffer[11] << 8);
  local.num_configurations = g_xhci_transfer_buffer[17];

  stage = 8;
  memset(g_xhci_transfer_buffer, 0, sizeof(g_xhci_transfer_buffer));
  setup.value = 0x0200u;
  setup.length = 9u;
  transferred = 0;
  ret = xhci_control_transfer(&g_xhci, local.slot_id, &setup, &data,
                              &transferred);
  if (ret < 0)
    {
      goto out;
    }

  if (transferred < 9u || g_xhci_transfer_buffer[1] != 2u ||
      g_xhci_transfer_buffer[0] < 9u)
    {
      ret = -EIO;
      goto out;
    }

  local.config_total_length = (uint32_t)g_xhci_transfer_buffer[2] |
                              ((uint32_t)g_xhci_transfer_buffer[3] << 8);
  local.config_num_interfaces = g_xhci_transfer_buffer[4];
  local.config_value = g_xhci_transfer_buffer[5];
  local.config_attributes = g_xhci_transfer_buffer[7];
  local.config_max_power = g_xhci_transfer_buffer[8];

  if (local.config_total_length < 9u ||
      local.config_total_length > sizeof(g_xhci_transfer_buffer))
    {
      ret = -EIO;
      goto out;
    }

  stage = 9;
  memset(g_xhci_transfer_buffer, 0, sizeof(g_xhci_transfer_buffer));
  setup.length = (uint16_t)local.config_total_length;
  transferred = 0;
  ret = xhci_control_transfer(&g_xhci, local.slot_id, &setup, &data,
                              &transferred);
  if (ret < 0)
    {
      goto out;
    }

  if (transferred < 9u || g_xhci_transfer_buffer[1] != 2u)
    {
      ret = -EIO;
      goto out;
    }

  raspi4b_xhci_parse_interfaces(g_xhci_transfer_buffer, transferred,
                                &local);

  /* Enumerate other directly attached root devices while retaining the
   * primary device. No SET_CONFIGURATION, class request or Hub child
   * reset is issued to these additional devices.
   */
  stage = 13;
  for (port = 1; port <= g_xhci.max_ports; port++)
    {
      struct xhci_device_workspace_s root_workspace;
      struct xhci_device_s *device;
      unsigned int index;
      unsigned int speed;

      if (port == connected_port ||
          (connected_mask & (1u << (port - 1u))) == 0)
        {
          continue;
        }
      index = local.root_devices - 1u;
      device = &g_xhci_root_devices[index];
      root_workspace.device_context.cpu = g_xhci_root_contexts[index];
      root_workspace.device_context.size =
        sizeof(g_xhci_root_contexts[index]);
      root_workspace.ep0_ring.cpu = g_xhci_root_rings[index].trbs;
      root_workspace.ep0_ring.size = sizeof(g_xhci_root_rings[index].trbs);
      ret = raspi4b_xhci_dma_address(&resources,
               root_workspace.device_context.cpu,
               root_workspace.device_context.size,
               &root_workspace.device_context.bus);
      if (ret == 0)
        {
          ret = raspi4b_xhci_dma_address(&resources, root_workspace.ep0_ring.cpu,
                   root_workspace.ep0_ring.size, &root_workspace.ep0_ring.bus);
        }
      if (ret < 0)
        {
          goto out;
        }
      speed = (local.portsc[port - 1u] >> 10) & 0xfu;
      ret = xhci_device_open(&g_xhci, device, &root_workspace, port, speed,
                               raspi4b_xhci_ep0_packet(speed));
      if (ret == 0)
        {
          ret = raspi4b_xhci_read_identity(device, &data, NULL,
                                         &local.root_identity[port - 1u]);
        }
      if (ret < 0)
        {
          goto out;
        }
      local.root_devices++;
    }

  stage = 10;
  if (local.device_class == 9u || local.interface_class == 9u)
    {
      struct usb_hub_status_s hub_status;

      transport.device = &g_xhci.default_device;
      transport.buffer = data;
      control.transfer = raspi4b_xhci_control;
      control.context = &transport;
      ret = raspi4b_xhci_control(&transport, 0, 9u,
                                  (uint16_t)local.config_value, 0,
                                  NULL, 0, &transferred);
      if (ret == 0)
        {
          ret = usb_hub_probe(&hub, &control);
        }

      if (ret < 0)
        {
          goto out;
        }

      local.hub_ports = hub.ports;
      local.hub_characteristics = hub.characteristics;
#ifdef CONFIG_RASPI4B_XHCI_HUB_SELFTEST
      hub_ready = true;
#endif
      ret = usb_hub_read_status(&hub, &hub_status);
      if (ret < 0)
        {
          goto out;
        }

      local.hub_status = hub_status.status;
      local.hub_change = hub_status.change;
      if ((hub_status.status & 2u) != 0)
        {
          ret = -EIO;
          goto out;
        }

#ifdef CONFIG_RASPI4B_XHCI_HUB_SELFTEST
      stage = 15;
      ret = raspi4b_xhci_enumerate_children(&hub, &data, &resources,
                                           &hub_session, &local);
      if (ret < 0) { goto out; }
#endif
      stage = 11;
      for (attempt = 0; attempt < 32u; attempt++)
        {
          for (port = 1; port <= hub.ports; port++)
            {
              ret = usb_hub_read_port_status(&hub, port, &hub_status);
              if (ret < 0)
                {
                  goto out;
                }

              local.hub_status_reads++;
              local.hub_port_status[port - 1u] = hub_status.status;
              local.hub_port_change[port - 1u] = hub_status.change;
              if ((hub_status.status & 1u) != 0)
                {
                  local.hub_connected |= 1u << (port - 1u);
                }

              if ((hub_status.status & 8u) != 0)
                {
                  ret = -EIO;
                  goto out;
                }
            }
        }
    }

  stage = 14;
#ifdef CONFIG_RASPI4B_XHCI_HUB_SELFTEST
  if (!hub_ready)
    {
      ret = -ENODEV;
      goto out;
    }
  hub_cleanup_attempted = true;
  ret = raspi4b_xhci_close_children(&hub, &hub_session, &local);
  local.hub_cleanup_error = ret;
  if (ret < 0) { goto out; }
#endif
  for (attempt = 0; attempt < XHCI_MAX_RESULT_PORTS - 1u; attempt++)
    {
      if (g_xhci_root_devices[attempt].controller != NULL)
        {
          ret = xhci_device_close(&g_xhci_root_devices[attempt]);
          if (ret < 0)
            {
              goto out;
            }
          local.slots_closed++;
        }
    }
  ret = xhci_device_close(&g_xhci.default_device);
  if (ret < 0)
    {
      goto out;
    }
  local.slots_closed++;
  stage = 12;
  ret = 0;

out:
#ifdef CONFIG_RASPI4B_XHCI_HUB_SELFTEST
  if (hub_ready && !hub_cleanup_attempted)
    {
      hub_cleanup_attempted = true;
      stop_ret = raspi4b_xhci_close_children(&hub, &hub_session, &local);
      local.hub_cleanup_error = stop_ret;
      if (ret == 0 && stop_ret < 0) { ret = stop_ret; }
    }
#endif
  if (ret < 0 && controller_attempted && g_xhci.op_base != 0)
    {
      uint32_t *raw = (uint32_t *)g_xhci.workspace.input_context.cpu;
      uint32_t index = local.slot_id <= g_xhci.max_slots ? local.slot_id : 0;

      local.debug_usbcmd = getreg32((unsigned long)g_xhci.op_base + 0x00u);
      local.debug_usbsts = getreg32((unsigned long)g_xhci.op_base + 0x04u);
      local.debug_crcr_lo = getreg32((unsigned long)g_xhci.op_base + 0x18u);
      local.debug_crcr_hi = getreg32((unsigned long)g_xhci.op_base + 0x1cu);
      local.debug_erdp_lo = getreg32((unsigned long)g_xhci.rt_base + 0x38u);
      local.debug_dcbaap_lo = getreg32((unsigned long)g_xhci.op_base + 0x30u);
      local.debug_cmd_control = g_xhci_command_ring[1].control;
      local.debug_cmd_status = g_xhci_command_ring[1].status;
      local.debug_event_control = g_xhci_event_ring[1].control;
      local.debug_event_status = g_xhci_event_ring[1].status;
      local.debug_dcbaa_slot_lo = (uint32_t)g_xhci_dcbaa[index];
      local.debug_dcbaa_slot_hi = (uint32_t)(g_xhci_dcbaa[index] >> 32);
      local.debug_input0 = raw[0];
      local.debug_input1 = raw[1];
      local.debug_slot0 = raw[8];
      local.debug_slot1 = raw[9];
      local.debug_ep0_info2 = raw[17];
      local.debug_ep0_deq_lo = raw[18];
      local.debug_ep0_deq_hi = raw[19];
      local.debug_event_index = g_xhci.event_index;
      local.debug_event_cycle = g_xhci.event_cycle;
      if (g_xhci.event_index < XHCI_DEFAULT_EVENT_TRBS)
        {
          local.debug_event_next_control =
            g_xhci_event_ring[g_xhci.event_index].control;
          local.debug_event_next_status =
            g_xhci_event_ring[g_xhci.event_index].status;
        }

      local.debug_cmd_param_lo = (uint32_t)g_xhci_command_ring[1].parameter;
      local.debug_cmd_param_hi =
        (uint32_t)(g_xhci_command_ring[1].parameter >> 32);
      local.debug_input_bus_lo = (uint32_t)g_xhci.workspace.input_context.bus;
      local.debug_input_bus_hi =
        (uint32_t)(g_xhci.workspace.input_context.bus >> 32);
      local.debug_event_bus_lo = (uint32_t)g_xhci.workspace.event_ring.bus;
      local.debug_event_bus_hi =
        (uint32_t)(g_xhci.workspace.event_ring.bus >> 32);
      local.debug_command_bus_lo =
        (uint32_t)g_xhci.workspace.command_ring.bus;
      local.debug_command_bus_hi =
        (uint32_t)(g_xhci.workspace.command_ring.bus >> 32);
      local.debug_last_event_type = g_xhci.last_event_type;
      local.debug_last_event_slot = g_xhci.last_event_slot_id;
      local.debug_last_event_ep = g_xhci.last_event_endpoint_id;
      local.debug_last_event_comp = g_xhci.last_event_completion_code;
      local.debug_last_event_status = g_xhci.last_event_status;
      local.debug_last_event_control = g_xhci.last_event_control;
    }

  if (controller_attempted && g_xhci.running)
    {
      stop_ret = xhci_stop(&g_xhci);
      if (stop_ret < 0)
        {
          ret = -EUCLEAN;
        }
      else
        {
          local.stopped = 1u;
        }
    }

  if (wdt_started && !g_xhci.running)
    {
      stop_ret = bcm2835_pm_wdt_stop(&wdt);
      if (ret == 0 && stop_ret < 0)
        {
          ret = stop_ret;
        }
    }

  local.error = ret;
  local.stage = stage;
  *result = local;
  return ret;
}

int raspi4b_xhci_selftest(struct raspi4b_xhci_result_s *result)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  if (result == NULL) { return -EINVAL; }
  int ret = owner->lock(owner->context);
  if (ret != 0)
    {
      memset(result, 0, sizeof(*result));
      result->error = ret;
      result->owner_error = raspi4b_xhci_owner_error();
      return ret;
    }
  ret = raspi4b_xhci_selftest_locked(result);
  int sync = owner->unlock(owner->context);
  result->owner_error = raspi4b_xhci_owner_error();
  if (sync != 0) { ret = -EUCLEAN; result->error = ret; }
  return ret;
}

#if defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_RUNTIME)
/* The onboard single-TT Hub has one configuration/interface/alternate0.
 * Reject other layouts instead of guessing an alternate or external Hub.
 */
static int raspi4b_target_configure_hub(
  struct raspi4b_xhci_control_s *transport, const uint8_t *identity,
  struct usb_hub_s *hub)
{
  uint8_t header[9];
  uint8_t config[25];
  size_t transferred;
  int ret;
  if (identity[4] != 9u || identity[5] != 0 || identity[6] != 1u ||
      identity[17] != 1u || transport->device->speed != 3u)
    { return -ENOTSUP; }
  ret = raspi4b_xhci_control(transport, 0x80u, 6u, 0x0200u, 0,
                               header, sizeof(header), &transferred);
  if (ret != 0) { return ret < 0 ? ret : -EIO; }
  if (transferred != sizeof(header) || header[0] != 9u || header[1] != 2u ||
      header[2] != sizeof(config) || header[3] != 0 || header[4] != 1u ||
      header[5] == 0 || (header[7] & 0x9fu) != 0x80u)
    { return -ENOTSUP; }
  ret = raspi4b_xhci_control(transport, 0x80u, 6u, 0x0200u, 0,
                               config, sizeof(config), &transferred);
  if (ret != 0) { return ret < 0 ? ret : -EIO; }
  if (transferred != sizeof(config) || memcmp(config, header, sizeof(header)) ||
      config[9] != 9u || config[10] != 4u || config[11] != 0 || config[12] != 0 ||
      config[13] != 1u || config[14] != 9u || config[15] != 0 || config[16] != 0 ||
      config[18] != 7u || config[19] != 5u ||
      (config[20] & 0xf0u) != 0x80u || (config[20] & 15u) == 0 ||
      config[21] != 3u || config[22] == 0 || config[22] > 64u ||
      config[23] != 0 || config[24] == 0 || config[24] > 16u)
    { return -EPROTO; }
  ret = raspi4b_xhci_control(transport, 0, 9u, header[5], 0, NULL, 0, &transferred);
  if (ret != 0) { return ret < 0 ? ret : -EIO; }
  const struct usb_hub_control_s control = { raspi4b_xhci_control, transport };
  ret = usb_hub_probe(hub, &control);
  if (ret != 0) { return ret; }
  if (hub->ports != 4u) { return -ENOTSUP; }
  if ((hub->characteristics & 3u) == 3u) { return -EPROTO; }
  struct usb_hub_status_s status;
  ret = usb_hub_read_status(hub, &status);
  if (ret != 0) { return ret; }
  if ((status.status & 2u) || status.change) { return -EIO; }
  return xhci_device_configure_hub(transport->device, hub->ports, false,
                                    (hub->characteristics >> 5) & 3u);
}

static void raspi4b_target_cleanup_error(
  struct raspi4b_xhci_target_result_s *result, int error)
{
  if (error != 0 && result->cleanup_error == 0)
    { result->cleanup_error = error < 0 ? error : -EIO; }
}

struct raspi4b_xhci_target_ops_s
{
  int (*run)(struct xhci_device_s *device,
             const struct raspi4b_pcie_resources_s *resources, void *context);
  int (*finish)(void *context);
};

struct raspi4b_xhci_target_session_s
{
  struct raspi4b_pcie_resources_s resources;
  struct raspi4b_xhci_control_s transport;
  struct usb_hub_s hub;
  struct usb_hub_status_s hub_before;
  struct xhci_device_s *root;
  struct xhci_device_s *child;
  struct xhci_device_s *target;
  uint32_t root_before;
  unsigned int root_port;
  unsigned int hub_port;
  unsigned int slot;
  bool admitted;
  bool hardware_closed;
  bool watchdog_started;
  bool controller_attempted;
  bool root_snapshot;
  bool root_power_attempted;
  bool hub_snapshot;
  bool hub_power_attempted;
  bool hub_reset_attempted;
};

static int raspi4b_target_open_locked(
  struct raspi4b_xhci_target_session_s *session,
  unsigned int root_port, unsigned int hub_port, bool allow_low_speed,
  struct raspi4b_xhci_target_result_s *result)
{
  const struct xhci_io_s io =
    { raspi4b_xhci_io_read32, raspi4b_xhci_io_write32,
      raspi4b_xhci_io_delay_us, raspi4b_xhci_io_flush,
      raspi4b_xhci_io_invalidate, NULL };
  struct xhci_workspace_s workspace;
  uint8_t identity[18];
  uint32_t portsc;
  int ret;
  ret = raspi4b_xhci_admit_pcie();
  if (ret != 0) { goto out; }
  session->admitted = true;
  session->root_port = root_port;
  session->hub_port = hub_port;
  session->root = &g_xhci.default_device;
  result->stage = 1;
  ret = raspi4b_pcie_resources(fdt_get(), fdt_get_size(), &session->resources);
  if (ret != 0) { goto out; }
  if (session->resources.cpu_address != RASPI4B_PCIE_CPU_WINDOW_BASE ||
      session->resources.window_size < RASPI4B_PCIE_CPU_WINDOW_SIZE)
    { ret = -EINVAL; goto out; }
  ret = raspi4b_xhci_setup_workspace(&session->resources, &workspace);
  if (ret != 0) { goto out; }
  session->transport.device = session->root;
  session->transport.buffer.cpu = g_xhci_transfer_buffer;
  session->transport.buffer.size = sizeof(g_xhci_transfer_buffer);
  ret = raspi4b_xhci_dma_address(&session->resources, session->transport.buffer.cpu,
                                 session->transport.buffer.size, &session->transport.buffer.bus);
  if (ret != 0) { goto out; }
  result->stage = 2;
  ret = bcm2835_pm_wdt_initialize(&g_xhci_target_wdt, XHCI_PM_BASE, XHCI_PM_SIZE);
  if (ret != 0) { goto out; }
  ret = bcm2835_pm_wdt_start(&g_xhci_target_wdt, XHCI_WDT_TIMEOUT_SECONDS);
  if (ret != 0) { goto out; }
  session->watchdog_started = true;
  result->stage = 3;
  session->controller_attempted = true;
  ret = xhci_initialize(&g_xhci, (uintptr_t)session->resources.cpu_address, &io, &workspace,
                          session->resources.dma_address - session->resources.dma_cpu_address);
  if (ret != 0) { goto out; }
  if (root_port > g_xhci.max_ports) { ret = -ENODEV; goto out; }
  result->stage = 4;
  ret = xhci_port_read(&g_xhci, root_port, &session->root_before);
  if (ret != 0) { goto out; }
  if (session->root_before == UINT32_MAX || (session->root_before & ((1u << 3) | (1u << 20))))
    { ret = -EIO; goto out; }
  session->root_snapshot = true;
  session->root_power_attempted = (session->root_before & (1u << 9)) == 0;
  ret = xhci_port_power(&g_xhci, root_port, true);
  if (ret != 0) { goto out; }
  ret = xhci_port_read(&g_xhci, root_port, &portsc);
  if (ret != 0) { goto out; }
  if ((portsc & 1u) == 0) { ret = -ENODEV; goto out; }
  unsigned int speed = (portsc >> 10) & 15u;
  if (speed != 1u && speed != 3u && !(allow_low_speed && speed == 2u)) { ret = -ENOTSUP; goto out; }
  result->stage = 5;
  ret = xhci_port_reset(&g_xhci, root_port, &portsc);
  if (ret != 0) { goto out; }
  if (((portsc >> 10) & 15u) != speed) { ret = -ESTALE; goto out; }
  result->stage = 6;
  ret = xhci_enable_slot(&g_xhci, &session->slot);
  if (ret != 0) { goto out; }
  ret = xhci_address_device(&g_xhci, session->slot, root_port, speed,
                              raspi4b_xhci_ep0_packet(speed));
  if (ret != 0) { goto out; }
  result->stage = 7;
  ret = raspi4b_xhci_read_identity(session->root, &session->transport.buffer, identity, &result->root);
  if (ret != 0) { goto out; }
  session->target = session->root;
  result->target = result->root;
  if (hub_port != 0)
    {
      result->stage = 8;
      if (result->root.vendor != 0x2109u || result->root.product != 0x3431u)
        { ret = -ENODEV; goto out; }
      ret = raspi4b_target_configure_hub(&session->transport, identity, &session->hub);
      if (ret != 0) { goto out; }
      ret = usb_hub_read_port_status(&session->hub, hub_port, &session->hub_before);
      if (ret != 0) { goto out; }
      if ((session->hub_before.status & USB_HUB_PORT_OVERCURRENT) || (session->hub_before.change & 8u))
        { ret = -EIO; goto out; }
      session->hub_snapshot = true;
      /* A selected-port request may switch every downstream VBUS on a ganged
       * hub. Do not change power without independently switched ports. Hubs
       * already reporting power may still be tested without a power request.
       */
      if (!(session->hub_before.status & USB_HUB_PORT_POWER) &&
          (session->hub.characteristics & 3u) != 1u)
        { ret = -ENOTSUP; goto out; }
      session->hub_power_attempted = (session->hub_before.status & USB_HUB_PORT_POWER) == 0;
      if (session->hub_power_attempted)
        {
          ret = usb_hub_port_power(&session->hub, hub_port, true);
          if (ret != 0) { goto out; }
          raspi4b_xhci_delay_ms(NULL, session->hub.power_good_ms + 100u);
        }
      struct usb_hub_port_result_s reset;
      const struct usb_hub_timing_s timing =
        { raspi4b_xhci_time_ms, raspi4b_xhci_delay_ms, NULL, 2000u };
      session->hub_reset_attempted = true;
      ret = usb_hub_port_reset(&session->hub, hub_port, &timing, &reset);
      if (ret != 0) { goto out; }
      if (reset.speed != 1u && reset.speed != 3u &&
          !(allow_low_speed && reset.speed == 2u)) { ret = -ENOTSUP; goto out; }
      result->stage = 9;
      unsigned int i = hub_port - 1u;
      struct xhci_device_workspace_s child_workspace =
        { { g_xhci_child_contexts[i], 0, sizeof(g_xhci_child_contexts[i]) },
          { g_xhci_child_rings[i].trbs, 0, sizeof(g_xhci_child_rings[i].trbs) } };
      ret = raspi4b_xhci_dma_address(&session->resources, child_workspace.device_context.cpu,
              child_workspace.device_context.size, &child_workspace.device_context.bus);
      if (ret == 0)
        {
          ret = raspi4b_xhci_dma_address(&session->resources, child_workspace.ep0_ring.cpu,
                   child_workspace.ep0_ring.size, &child_workspace.ep0_ring.bus);
        }
      if (ret != 0) { goto out; }
      session->child = &g_xhci_children[i];
      ret = xhci_device_open_child(session->root, session->child, &child_workspace, hub_port,
                                      reset.speed, raspi4b_xhci_ep0_packet(reset.speed));
      if (ret != 0) { goto out; }
      ret = raspi4b_xhci_read_identity(session->child, &session->transport.buffer, NULL, &result->target);
      if (ret != 0) { goto out; }
      session->target = session->child;
    }
  result->stage = 10;
  ret = 0;
out:
  result->operation_error = ret > 0 ? -EIO : ret;
  return result->operation_error;
}

static void raspi4b_target_close_hardware_locked(
  struct raspi4b_xhci_target_session_s *session,
  struct raspi4b_xhci_target_result_s *result)
{
  if (!session->admitted || session->hardware_closed) { return; }
  session->hardware_closed = true; /* Never replay an uncertain close. */
  unsigned int root_port = session->root_port;
  unsigned int hub_port = session->hub_port;
  uint32_t portsc;
  int sync;
  /* Close at most once. A failed close leaves hardware references live;
   * don't reset/disable/power down that target beneath retained DMA.
   */
  if (session->child != NULL && session->child->controller != NULL)
    {
      sync = xhci_device_close(session->child);
      raspi4b_target_cleanup_error(result, sync);
      if (sync == 0) { result->slots_closed++; }
    }
  if (session->hub_snapshot && (session->child == NULL || session->child->controller == NULL))
    {
      if (session->hub_reset_attempted)
        {
          sync = usb_hub_port_disable(&session->hub, hub_port);
          raspi4b_target_cleanup_error(result, sync);
        }
      if (result->cleanup_error == 0 && session->hub_power_attempted)
        {
          sync = usb_hub_port_power(&session->hub, hub_port, false);
          raspi4b_target_cleanup_error(result, sync);
        }
      struct usb_hub_status_s after;
      sync = usb_hub_read_port_status(&session->hub, hub_port, &after);
      raspi4b_target_cleanup_error(result, sync);
      if (sync == 0)
        {
          if ((after.status & USB_HUB_PORT_OVERCURRENT) || (after.change & 8u) ||
              ((after.status ^ session->hub_before.status) & USB_HUB_PORT_POWER) ||
              (session->hub_reset_attempted && (after.status & (USB_HUB_PORT_ENABLE | USB_HUB_PORT_RESET))))
            { raspi4b_target_cleanup_error(result, -EIO); }
          else if (result->cleanup_error == 0) { result->hub_port_restored = true; }
        }
    }
  if (session->slot != 0 && g_xhci.slot_enabled[session->slot] &&
      (session->child == NULL || session->child->controller == NULL))
    {
      sync = xhci_disable_slot(&g_xhci, session->slot);
      raspi4b_target_cleanup_error(result, sync);
      if (sync == 0) { result->slots_closed++; }
    }
  if (session->root_snapshot && (session->slot == 0 || !g_xhci.slot_enabled[session->slot]))
    {
      if (session->root_power_attempted)
        {
          sync = xhci_port_power(&g_xhci, root_port, false);
          raspi4b_target_cleanup_error(result, sync);
        }
      sync = xhci_port_read(&g_xhci, root_port, &portsc);
      raspi4b_target_cleanup_error(result, sync);
      if (sync == 0 && portsc != UINT32_MAX &&
          !(portsc & ((1u << 3) | (1u << 20))) &&
          ((portsc ^ session->root_before) & (1u << 9)) == 0)
        { result->root_power_restored = true; }
      else { raspi4b_target_cleanup_error(result, -EIO); }
    }
  if (session->controller_attempted && g_xhci.op_base != 0)
    {
      sync = xhci_stop(&g_xhci);
      raspi4b_target_cleanup_error(result, sync);
      if (sync == 0)
        {
          result->stopped = true;
        }
    }
}

static int raspi4b_target_finish_locked(
  struct raspi4b_xhci_target_session_s *session,
  struct raspi4b_xhci_target_result_s *result)
{
  int sync;
  result->session_retained = raspi4b_xhci_class_retained();
  if (result->cleanup_error == 0 && session->watchdog_started && !g_xhci.running)
    {
      sync = bcm2835_pm_wdt_stop(&g_xhci_target_wdt);
      raspi4b_target_cleanup_error(result, sync);
      result->watchdog_stopped = sync == 0;
      result->guard_released = sync == 0;
#ifdef CONFIG_BCM2835_PM_WDT_GUARD
      if (sync == 0)
        {
          struct bcm2835_pm_guard_status_s guard;
          sync = bcm2835_pm_guard_status(&g_xhci_target_wdt, &guard);
          if (sync == 0 && (guard.retained || guard.fault || guard.terminal))
            { sync = -EUCLEAN; }
          raspi4b_target_cleanup_error(result, sync);
          result->watchdog_stopped = sync == 0 && guard.clients == 0;
          result->guard_released = sync == 0;
        }
#endif
    }
  if (result->cleanup_error != 0)
    {
      g_xhci_target_fault = true;
      result->error = -EUCLEAN;
    }
  else { result->error = result->operation_error; }
  return result->error;
}

#if defined(CONFIG_RASPI4B_USB_STORAGE_SELFTEST) || \
    defined(CONFIG_RASPI4B_USB_HID_SELFTEST)
static int raspi4b_target_test_locked(
  unsigned int root_port, unsigned int hub_port, bool allow_low_speed,
  const struct raspi4b_xhci_target_ops_s *ops, void *context,
  struct raspi4b_xhci_target_result_s *result)
{
  struct raspi4b_xhci_target_session_s session = { 0 };
  int ret = raspi4b_target_open_locked(&session, root_port, hub_port,
                                      allow_low_speed, result);
  if (ret == 0) { ret = ops->run(session.target, &session.resources, context); }
  result->operation_error = ret > 0 ? -EIO : ret;
  raspi4b_target_close_hardware_locked(&session, result);
  if (result->stopped)
    { raspi4b_target_cleanup_error(result, ops->finish(context)); }
  return raspi4b_target_finish_locked(&session, result);
}
#endif

#endif

#ifdef CONFIG_RASPI4B_USB_HID_RUNTIME
static struct
{
  struct raspi4b_xhci_target_session_s session;
  struct raspi4b_usb_hid_runtime_status_s status;
} g_hid_runtime;

static int raspi4b_runtime_unlock(int ret)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  if (owner->unlock(owner->context) != 0) { ret = -EUCLEAN; }
  g_hid_runtime.status.host.owner_error = raspi4b_xhci_owner_error();
  return ret > 0 ? -EIO : ret;
}

static int raspi4b_runtime_cleanup(int ret)
{
  if (ret != 0)
    {
      raspi4b_target_cleanup_error(&g_hid_runtime.status.host, ret);
      g_hid_runtime.status.host.error = -EUCLEAN;
      g_xhci_target_fault = true;
    }
  return ret > 0 ? -EIO : ret;
}

int raspi4b_usb_hid_runtime_open(
  const struct raspi4b_usb_hid_selector_s *selector)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  int ret = owner->lock(owner->context);
  if (ret != 0) { return ret; }
  if (g_xhci_runtime_claimed) { return raspi4b_runtime_unlock(-EBUSY); }
  memset(&g_hid_runtime, 0, sizeof(g_hid_runtime));
  struct raspi4b_usb_hid_runtime_status_s *s = &g_hid_runtime.status;
  ret = raspi4b_usb_hid_validate_selector(selector);
  if (ret == 0) { ret = raspi4b_xhci_admit_pcie(); }
  if (ret == 0)
    {
      struct raspi4b_pcie_bringup_result_s bridge, capability;
      ret = raspi4b_pcie_prepare_xhci(&bridge, &capability);
      if (ret != 0)
        {
          /* A failed upstream reset/window probe has no proven recovery.
           * Do not turn a fresh registration into an automatic reset retry.
           */
          g_xhci_runtime_claimed = true;
          (void)raspi4b_runtime_cleanup(ret);
        }
      else
        {
          ret = raspi4b_target_open_locked(&g_hid_runtime.session,
                  selector->root_port, selector->hub_port, true, &s->host);
          g_xhci_runtime_claimed = g_hid_runtime.session.admitted;
          if (ret == 0)
            {
              s->class_attempted = true;
              ret = raspi4b_usb_hid_start(g_hid_runtime.session.target,
                      &g_hid_runtime.session.resources, selector, &s->hid);
            }
        }
    }
  s->claimed = g_xhci_runtime_claimed;
  s->host.operation_error = ret > 0 ? -EIO : ret;
  s->host.error = s->host.cleanup_error ? -EUCLEAN : s->host.operation_error;
  return raspi4b_runtime_unlock(s->host.error);
}

enum raspi4b_runtime_action_e
{
  RUNTIME_SUBMIT, RUNTIME_POLL, RUNTIME_READ, RUNTIME_CLOSE,
  RUNTIME_RELEASE, RUNTIME_RETIRE, RUNTIME_KEEPALIVE
};

static int raspi4b_runtime_action(enum raspi4b_runtime_action_e action,
                                  struct usb_hid_boot_event_s *event)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  int ret = owner->lock(owner->context);
  if (ret != 0) { return ret; }
  struct raspi4b_usb_hid_runtime_status_s *s = &g_hid_runtime.status;
  struct raspi4b_xhci_target_session_s *session = &g_hid_runtime.session;
  bool retained = s->claimed && s->class_attempted &&
                  raspi4b_usb_hid_retained();
  switch (action)
    {
      case RUNTIME_SUBMIT:
      case RUNTIME_POLL:
        if (!s->claimed || !s->class_attempted || s->close_attempted ||
            s->host.operation_error || s->host.cleanup_error || s->guard_failed)
          { ret = -EUCLEAN; break; }
        ret = action == RUNTIME_SUBMIT ? raspi4b_usb_hid_submit() :
                                         raspi4b_usb_hid_poll();
        if (ret != 0 && !(action == RUNTIME_POLL &&
                         (ret == -EAGAIN || ret == -ENOSPC)))
          { s->host.operation_error = ret > 0 ? -EIO : ret; }
        break;

      case RUNTIME_READ:
        if (event == NULL) { ret = -EINVAL; break; }
        ret = retained ? raspi4b_usb_hid_read(event) : -EAGAIN;
        /* Pre-bind failures can retain DMA without a class input queue. */
        if (ret == -ENODEV) { ret = -EAGAIN; }
        break;

      case RUNTIME_CLOSE:
        if (!s->claimed) { ret = 0; break; } /* Failed busy/preflight open. */
        if (!s->close_attempted)
          {
            s->close_attempted = true;
            raspi4b_target_close_hardware_locked(session, &s->host);
            if (session->controller_attempted && !s->host.stopped)
              { (void)raspi4b_runtime_cleanup(-EUCLEAN); }
          }
        ret = s->host.cleanup_error;
        if (ret != 0) { (void)raspi4b_runtime_cleanup(ret); }
        break;

      case RUNTIME_RELEASE:
        if (!s->claimed) { ret = 0; break; }
        if (!s->close_attempted || s->host.cleanup_error ||
            !session->hardware_closed)
          { ret = -EUCLEAN; break; }
        if (s->released) { ret = 0; break; }
        ret = retained ? raspi4b_usb_hid_release() : 0;
        if (ret == -ENODEV) { ret = 0; }
        if (ret == 0) { s->released = true; }
        else { (void)raspi4b_runtime_cleanup(ret); }
        break;

      case RUNTIME_RETIRE:
        if (!s->claimed) { ret = 0; break; }
        if (!s->close_attempted || !s->released || s->host.cleanup_error ||
            !session->hardware_closed || s->guard_failed)
          { ret = -EUCLEAN; break; }
        ret = retained ? raspi4b_usb_hid_retire() : 0;
        if (ret == 0)
          {
            struct bcm2835_pm_guard_status_s guard;
            ret = bcm2835_pm_guard_status(&g_xhci_target_wdt, &guard);
            if (ret == 0 && (guard.fault || guard.terminal ||
                (guard.retained && !session->watchdog_started)))
              { ret = -EUCLEAN; }
          }
        if (ret == 0)
          {
            (void)raspi4b_target_finish_locked(session, &s->host);
            ret = s->host.cleanup_error;
          }
        if (ret == 0)
          {
            s->retired = true;
            s->claimed = g_xhci_runtime_claimed = false;
          }
        else { (void)raspi4b_runtime_cleanup(ret); }
        break;

      default: /* RUNTIME_KEEPALIVE */
        if (!s->claimed) { ret = 0; break; }
        if (s->host.cleanup_error || s->guard_failed)
          { ret = -EUCLEAN; break; }
        ret = session->watchdog_started ?
          bcm2835_pm_wdt_keepalive(&g_xhci_target_wdt) : 0;
        if (ret != 0)
          {
            s->guard_failed = true;
            if (!s->host.operation_error)
              { s->host.operation_error = ret > 0 ? -EIO : ret; }
          }
        break;
    }
  s->host.session_retained = s->claimed && s->class_attempted &&
                            raspi4b_usb_hid_retained();
  return raspi4b_runtime_unlock(ret);
}

int raspi4b_usb_hid_runtime_submit(void)
{ return raspi4b_runtime_action(RUNTIME_SUBMIT, NULL); }
int raspi4b_usb_hid_runtime_poll(void)
{ return raspi4b_runtime_action(RUNTIME_POLL, NULL); }
int raspi4b_usb_hid_runtime_read(struct usb_hid_boot_event_s *event)
{ return raspi4b_runtime_action(RUNTIME_READ, event); }
int raspi4b_usb_hid_runtime_close(void)
{ return raspi4b_runtime_action(RUNTIME_CLOSE, NULL); }
int raspi4b_usb_hid_runtime_release(void)
{ return raspi4b_runtime_action(RUNTIME_RELEASE, NULL); }
int raspi4b_usb_hid_runtime_retire(void)
{ return raspi4b_runtime_action(RUNTIME_RETIRE, NULL); }
int raspi4b_usb_hid_runtime_keepalive(void)
{ return raspi4b_runtime_action(RUNTIME_KEEPALIVE, NULL); }

int raspi4b_usb_hid_runtime_status(
  struct raspi4b_usb_hid_runtime_status_s *status)
{
  if (status == NULL) { return -EINVAL; }
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  int ret = owner->lock(owner->context);
  if (ret != 0) { return ret; }
  *status = g_hid_runtime.status;
  return raspi4b_runtime_unlock(0);
}
#endif

#ifdef CONFIG_RASPI4B_USB_STORAGE_SELFTEST
struct raspi4b_storage_request_s
{
  const struct raspi4b_usb_storage_selector_s *selector;
  struct raspi4b_usb_storage_result_s *result;
};

static int raspi4b_storage_run(struct xhci_device_s *device,
  const struct raspi4b_pcie_resources_s *resources, void *context)
{
  struct raspi4b_storage_request_s *request = context;
  return raspi4b_usb_storage_test(device, resources, request->selector,
                                  request->result);
}

static int raspi4b_storage_finish(void *context)
{
  (void)context;
  return raspi4b_usb_storage_retire();
}

int raspi4b_xhci_storage_selftest(
  const struct raspi4b_usb_storage_selector_s *selector,
  struct raspi4b_xhci_storage_result_s *result)
{
  if (result == NULL) { return -EINVAL; }
  memset(result, 0, sizeof(*result));
  struct raspi4b_xhci_target_result_s host = { 0 };
  struct raspi4b_storage_request_s request = { selector, &result->storage };
  const struct raspi4b_xhci_target_ops_s ops =
    { raspi4b_storage_run, raspi4b_storage_finish };
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  int ret = owner->lock(owner->context);
  if (ret == 0)
    {
      ret = raspi4b_usb_storage_validate_selector(selector);
      if (ret == 0)
        {
          ret = raspi4b_target_test_locked(selector->root_port, selector->hub_port,
                                            false, &ops, &request, &host);
        }
      else { host.operation_error = ret; }
      if (owner->unlock(owner->context) != 0) { ret = -EUCLEAN; }
    }
  /* Keep the established storage result layout and diagnostics unchanged. */
  result->operation_error = host.operation_error;
  result->cleanup_error = host.cleanup_error;
  result->stage = host.stage;
  result->slots_closed = host.slots_closed;
  result->stopped = host.stopped;
  result->watchdog_stopped = host.watchdog_stopped;
  result->guard_released = host.guard_released;
  result->root_power_restored = host.root_power_restored;
  result->hub_port_restored = host.hub_port_restored;
  result->session_retained = host.session_retained;
  result->root = host.root;
  result->target = host.target;
  result->owner_error = raspi4b_xhci_owner_error();
  result->error = ret;
  return ret;
}
#endif

#ifdef CONFIG_RASPI4B_USB_HID_SELFTEST
struct raspi4b_hid_request_s
{
  const struct raspi4b_xhci_hid_plan_s *plan;
  struct raspi4b_xhci_hid_result_s *result;
};

static uint32_t raspi4b_hid_event_crc(uint32_t crc,
  const struct usb_hid_boot_event_s *event)
{
  uint16_t dx = (uint16_t)event->dx;
  uint16_t dy = (uint16_t)event->dy;
  uint8_t bytes[] = { event->type, event->usage, event->value, event->buttons,
                     dx, dx >> 8, dy, dy >> 8 };
  for (unsigned int i = 0; i < sizeof(bytes); i++)
    {
      crc ^= bytes[i];
      for (unsigned int bit = 0; bit < 8u; bit++)
        { crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0); }
    }
  return crc;
}

static int raspi4b_hid_deadline(uint64_t start, uint64_t *last,
  unsigned int timeout_ms)
{
  uint64_t now;
  int ret = raspi4b_xhci_time_ms(NULL, &now);
  if (ret != 0) { return ret; }
  if (now < *last) { return -EIO; }
  *last = now;
  return now - start >= timeout_ms ? -ETIMEDOUT : 0;
}

static int raspi4b_hid_run(struct xhci_device_s *device,
  const struct raspi4b_pcie_resources_s *resources, void *context)
{
  struct raspi4b_hid_request_s *request = context;
  const struct raspi4b_xhci_hid_plan_s *plan = request->plan;
  struct raspi4b_xhci_hid_result_s *result = request->result;
  uint64_t start, last;
  uint32_t crc = UINT32_MAX;
  int ret = raspi4b_usb_hid_start(device, resources, &plan->selector, &result->hid);
  if (ret != 0) { return ret; }
  ret = raspi4b_xhci_time_ms(NULL, &start);
  if (ret != 0) { return ret; }
  last = start;
  ret = raspi4b_usb_hid_submit();
  if (ret != 0) { return ret; }
  for (;;)
    {
      ret = raspi4b_hid_deadline(start, &last, plan->timeout_ms);
      if (ret != 0) { return ret; }
      ret = raspi4b_usb_hid_poll();
      if (ret == -EAGAIN)
        { raspi4b_xhci_delay_ms(NULL, 1u); continue; }
      if (ret != 0) { return ret; }
      ret = raspi4b_hid_deadline(start, &last, plan->timeout_ms);
      if (ret != 0) { return ret; }
      result->reports++;
      struct usb_hid_boot_event_s event;
      while ((ret = raspi4b_usb_hid_read(&event)) == 0)
        {
          if (event.type == USB_HID_BOOT_ERROR) { return -EPROTO; }
          if (result->events >= plan->expected_events) { return -EOVERFLOW; }
          result->input[result->events++] = event;
          crc = raspi4b_hid_event_crc(crc, &event);
          result->crc = ~crc;
        }
      if (ret != -EAGAIN) { return ret; }
      if (result->events == plan->expected_events)
        { return result->crc == plan->expected_crc ? 0 : -EILSEQ; }
      ret = raspi4b_usb_hid_submit();
      if (ret != 0) { return ret; }
      /* Even repeated empty reports advance a bounded wait; no busy loop
       * and no automatic retry of any failed TD or class request.
       */
      raspi4b_xhci_delay_ms(NULL, 1u);
    }
}

static int raspi4b_hid_drain(unsigned int *events)
{
  struct usb_hid_boot_event_s event;
  for (unsigned int n = 0; n <= USB_HID_BOOT_QUEUE_SIZE; n++)
    {
      int ret = raspi4b_usb_hid_read(&event);
      if (ret == -EAGAIN) { return 0; }
      if (ret != 0) { return ret; }
      if (n == USB_HID_BOOT_QUEUE_SIZE) { return -EIO; }
      if (events != NULL) { (*events)++; }
    }
  return -EIO;
}

static int raspi4b_hid_finish(void *context)
{
  struct raspi4b_hid_request_s *request = context;
  if (!raspi4b_usb_hid_retained()) { return 0; }
  int ret = raspi4b_hid_drain(NULL);
  /* Descriptor/open/configuration may fail before the class was bound. */
  if (ret == -ENODEV) { return raspi4b_usb_hid_retire(); }
  if (ret == 0) { ret = raspi4b_usb_hid_release(); }
  if (ret == 0) { ret = raspi4b_hid_drain(&request->result->released); }
  return ret == 0 ? raspi4b_usb_hid_retire() : ret;
}

int raspi4b_xhci_hid_selftest(
  const struct raspi4b_xhci_hid_plan_s *plan,
  struct raspi4b_xhci_hid_result_s *result)
{
  if (result == NULL) { return -EINVAL; }
  memset(result, 0, sizeof(*result));
  struct raspi4b_hid_request_s request = { plan, result };
  const struct raspi4b_xhci_target_ops_s ops =
    { raspi4b_hid_run, raspi4b_hid_finish };
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  int ret = owner->lock(owner->context);
  if (ret == 0)
    {
      ret = plan == NULL ? -EINVAL :
              raspi4b_usb_hid_validate_selector(&plan->selector);
      if (ret == 0 && (plan->expected_events == 0 ||
          plan->expected_events > RASPI4B_HID_TEST_MAX_EVENTS ||
          plan->timeout_ms == 0 || plan->timeout_ms > 5000u))
        { ret = -EINVAL; }
      if (ret == 0)
        {
          ret = raspi4b_target_test_locked(plan->selector.root_port,
                  plan->selector.hub_port, true, &ops, &request, &result->host);
        }
      else { result->host.operation_error = ret; }
      if (owner->unlock(owner->context) != 0) { ret = -EUCLEAN; }
    }
  result->host.owner_error = raspi4b_xhci_owner_error();
  result->host.error = ret;
  return ret;
}
#endif
