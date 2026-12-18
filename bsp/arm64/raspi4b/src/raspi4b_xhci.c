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

#include "raspi4b_pcie.h"
#include "raspi4b_xhci.h"
#include "raspi4b_xhci_owner.h"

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

#ifdef CONFIG_RASPI4B_XHCI_HUB_SELFTEST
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

static int raspi4b_xhci_bus_address(
  const struct raspi4b_pcie_resources_s *resources,
  const void *cpu, size_t size, uint64_t *bus)
{
  uint64_t address = (uint64_t)(uintptr_t)cpu;
  uint64_t offset;
  uint64_t end;

  if (resources->dma_address < resources->dma_cpu_address ||
      resources->dma_size == 0 ||
      size - 1 > ~0ULL - address ||
      size - 1 > ~0ULL - resources->dma_cpu_address ||
      size - 1 > ~0ULL - resources->dma_address)
    {
      return -EINVAL;
    }

  end = address + size - 1;
  if (address < resources->dma_cpu_address ||
      end > resources->dma_cpu_address + resources->dma_size - 1)
    {
      return -ERANGE;
    }

  offset = resources->dma_address - resources->dma_cpu_address;
  if (offset > ~0ULL - address)
    {
      return -EINVAL;
    }

  *bus = address + offset;
  return 0;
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

  ret = raspi4b_xhci_bus_address(resources, workspace->dcbaa.cpu,
                                 workspace->dcbaa.size,
                                 &workspace->dcbaa.bus);
  if (ret == 0)
    {
      ret = raspi4b_xhci_bus_address(resources,
                                     workspace->scratchpad_array.cpu,
                                     workspace->scratchpad_array.size,
                                     &workspace->scratchpad_array.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_bus_address(resources,
                                     workspace->scratchpad_pages.cpu,
                                     workspace->scratchpad_pages.size,
                                     &workspace->scratchpad_pages.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_bus_address(resources,
                                     workspace->command_ring.cpu,
                                     workspace->command_ring.size,
                                     &workspace->command_ring.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_bus_address(resources, workspace->event_ring.cpu,
                                     workspace->event_ring.size,
                                     &workspace->event_ring.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_bus_address(resources, workspace->erst.cpu,
                                     workspace->erst.size,
                                     &workspace->erst.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_bus_address(resources,
                                     workspace->input_context.cpu,
                                     workspace->input_context.size,
                                     &workspace->input_context.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_bus_address(resources,
                                     workspace->device_context.cpu,
                                     workspace->device_context.size,
                                     &workspace->device_context.bus);
    }

  if (ret == 0)
    {
      ret = raspi4b_xhci_bus_address(resources, workspace->ep0_ring.cpu,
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

#ifdef CONFIG_RASPI4B_XHCI_HUB_SELFTEST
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
      ret = raspi4b_xhci_bus_address(resources, workspace.device_context.cpu,
               workspace.device_context.size, &workspace.device_context.bus);
      if (ret == 0)
        {
          ret = raspi4b_xhci_bus_address(resources, workspace.ep0_ring.cpu,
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

  ret = raspi4b_xhci_bus_address(&resources, g_xhci_transfer_buffer,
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
      ret = raspi4b_xhci_bus_address(&resources,
               root_workspace.device_context.cpu,
               root_workspace.device_context.size,
               &root_workspace.device_context.bus);
      if (ret == 0)
        {
          ret = raspi4b_xhci_bus_address(&resources, root_workspace.ep0_ring.cpu,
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
