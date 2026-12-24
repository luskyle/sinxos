/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_usb_storage.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "drivers/usb/usb_msc.h"
#include "raspi4b_usb_storage.h"
#include "raspi4b_xhci_dma.h"
#include "raspi4b_xhci_owner.h"

/* One diagnostic session, not a disk service. All DMA and CPU staging is
 * resident, independent and outside the small task stack.
 */
static struct
{
  struct xhci_device_s *device;
  struct xhci_s *controller;
  unsigned int slot;
  bool retained;
  struct xhci_bulk_endpoint_s in;
  struct xhci_bulk_endpoint_s out;
  struct usb_bot_s bot;
  struct usb_msc_s msc;
  struct xhci_dma_buffer_s control;
} g_storage;

static struct xhci_trb_s g_storage_in_ring[XHCI_DEFAULT_EP0_TRBS]
  __attribute__((aligned(4096)));
static struct xhci_trb_s g_storage_out_ring[XHCI_DEFAULT_EP0_TRBS]
  __attribute__((aligned(4096)));
static uint8_t g_storage_control[USB_CONFIG_MAX_LENGTH]
  __attribute__((aligned(4096)));
static uint8_t g_storage_cbw[64] __attribute__((aligned(64)));
static uint8_t g_storage_csw[64] __attribute__((aligned(64)));
static uint8_t g_storage_scratch[64] __attribute__((aligned(64)));
static uint8_t g_storage_data[SCSI_READ_MAX]
  __attribute__((aligned(65536)));
static uint8_t g_storage_config[USB_CONFIG_MAX_LENGTH];
static uint8_t g_storage_staging[SCSI_READ_MAX];
static uint8_t g_storage_read[SCSI_READ_MAX];
static uint8_t g_storage_reference[SCSI_READ_MAX];

static uint32_t storage_crc(const uint8_t *bytes, size_t length)
{
  uint32_t crc = UINT32_MAX;
  for (size_t i = 0; i < length; i++)
    {
      crc ^= bytes[i];
      for (unsigned int bit = 0; bit < 8u; bit++)
        {
          crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0);
        }
    }
  return ~crc;
}

static int storage_control(void *context, uint8_t type, uint8_t request,
                             uint16_t value, uint16_t index, void *buffer,
                             size_t length, size_t *transferred)
{
  struct xhci_setup_s setup = { type, request, value, index, length };
  (void)context;
  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
  if (transferred == NULL || length > g_storage.control.size ||
      (length != 0 && (buffer == NULL || (type & 128u) == 0)))
    { return -EINVAL; }
  int ret = xhci_device_control(g_storage.device, &setup,
                                length ? &g_storage.control : NULL, transferred);
  if (ret != 0) { return ret < 0 ? ret : -EIO; }
  if (*transferred > length) { return -EPROTO; }
  if (length != 0) { memcpy(buffer, g_storage.control.cpu, *transferred); }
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
  if (buffer->bus - (uint64_t)(uintptr_t)cpu != g_storage.controller->dma_offset)
    { return -EINVAL; }
  return xhci_device_check_dma(g_storage.device, buffer, size);
}

int raspi4b_usb_storage_validate_selector(
  const struct raspi4b_usb_storage_selector_s *selector)
{
  if (selector == NULL || selector->root_port == 0 ||
      selector->root_port > 5u || selector->hub_port > 4u ||
      selector->vendor == 0 || selector->vendor > 65535u ||
      selector->product > 65535u || selector->configuration_index > 255u ||
      selector->interface_number > 255u || selector->lun > 15u ||
      selector->power_budget_ma > 500u)
    { return -EINVAL; }
  return 0;
}

static int check_target(struct xhci_device_s *device,
                          const struct raspi4b_usb_storage_selector_s *selector)
{
  int ret = raspi4b_usb_storage_validate_selector(selector);
  if (ret != 0) { return ret; }
  if (device == NULL || device->controller == NULL ||
      !device->controller->running || device->slot_id == 0 ||
      device->slot_id > device->controller->max_slots ||
      device->controller->devices[device->slot_id] != device)
    { return -ENODEV; }
  if (device->speed != 1u && device->speed != 3u) { return -ENOTSUP; }
  if (device->root_port != selector->root_port ||
      (selector->hub_port == 0 ? device->parent != NULL :
       (device->parent == NULL || device->parent->parent != NULL ||
        device->parent_port != selector->hub_port)))
    { return -ENODEV; }
  if (device->configuration != 0) { return -EBUSY; }
  for (unsigned int id = 2; id < 32u; id++)
    {
      if (device->bulk[id] != NULL) { return -EBUSY; }
    }
  return 0;
}

int raspi4b_usb_storage_test(
  struct xhci_device_s *device,
  const struct raspi4b_pcie_resources_s *resources,
  const struct raspi4b_usb_storage_selector_s *selector,
  struct raspi4b_usb_storage_result_s *result)
{
  struct raspi4b_usb_storage_result_s local = { 0 };
  struct usb_bot_workspace_s workspace;
  struct xhci_dma_buffer_s in_ring;
  struct xhci_dma_buffer_s out_ring;
  struct usb_bulk_interface_s selected;
  const struct usb_config_control_s control = { storage_control, NULL };
  struct usb_bulk_match_s match = { 0, 8, 6, 0x50 };
  uint8_t identity[18];
  size_t transferred;
  size_t completed;
  int ret;

  if (result == NULL) { return -EINVAL; }
  if (!raspi4b_xhci_owner_held()) { ret = -EPERM; goto out; }
  if (g_storage.retained) { ret = -EBUSY; goto out; }
  ret = check_target(device, selector);
  if (ret != 0) { goto out; }
  memset(&g_storage, 0, sizeof(g_storage));
  g_storage.device = device;
  g_storage.controller = device->controller;
  g_storage.slot = device->slot_id;

  /* Preflight every mapping, including the complete DMA aperture, before
   * the first USB request. No 64-KiB span may cross a bus 64-KiB boundary.
   */
  local.stage = 1;
  ret = map_buffer(resources, &g_storage.control, g_storage_control,
                    sizeof(g_storage_control));
  if (ret == 0) { ret = map_buffer(resources, &in_ring, g_storage_in_ring,
                                    sizeof(g_storage_in_ring)); }
  if (ret == 0) { ret = map_buffer(resources, &out_ring, g_storage_out_ring,
                                    sizeof(g_storage_out_ring)); }
  if (ret == 0) { ret = map_buffer(resources, &workspace.cbw, g_storage_cbw,
                                    sizeof(g_storage_cbw)); }
  if (ret == 0) { ret = map_buffer(resources, &workspace.csw, g_storage_csw,
                                    sizeof(g_storage_csw)); }
  if (ret == 0) { ret = map_buffer(resources, &workspace.scratch,
                                    g_storage_scratch, sizeof(g_storage_scratch)); }
  if (ret == 0) { ret = map_buffer(resources, &workspace.data, g_storage_data,
                                    sizeof(g_storage_data)); }
  if (ret != 0) { goto out; }
  g_storage.retained = true; /* Includes EP0-only failures before bulk bind. */
  local.stage = 2;
  ret = storage_control(NULL, 0x80u, 6u, 0x0100u, 0, identity,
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
  match.interface_number = selector->interface_number;
  local.stage = 3;
  ret = usb_config_read_bulk(&control, selector->configuration_index,
                              g_storage_config, sizeof(g_storage_config),
                              device->speed, &match, &selected);
  if (ret != 0) { goto out; }
  if (selected.max_power_ma > selector->power_budget_ma)
    { ret = -EACCES; goto out; }
  size_t config_length = (size_t)g_storage_config[2] |
                        (size_t)g_storage_config[3] << 8;
  local.configuration_value = selected.configuration_value;
  local.stage = 4;
  ret = xhci_bulk_open(device, &g_storage.in, &in_ring,
                        selected.in_address, selected.in_max_packet);
  if (ret == 0)
    {
      ret = xhci_bulk_open(device, &g_storage.out, &out_ring,
                            selected.out_address, selected.out_max_packet);
    }
  if (ret != 0) { goto out; }
  local.stage = 5;
  ret = storage_control(NULL, 0, 9u, selected.configuration_value, 0,
                          NULL, 0, &transferred);
  if (ret != 0) { goto out; }
  local.stage = 6;
  ret = usb_bot_bind(&g_storage.bot, device, &g_storage.in, &g_storage.out,
                      &workspace, g_storage_config, config_length,
                      selector->interface_number);
  if (ret != 0) { goto out; }
  local.max_lun = g_storage.bot.max_lun;
  ret = usb_msc_initialize(&g_storage.msc, &g_storage.bot, selector->lun,
                            g_storage_staging, sizeof(g_storage_staging));
  if (ret != 0) { goto out; }
  local.stage = 7;
  ret = scsi_probe(&g_storage.msc.scsi);
  if (ret != 0) { goto scsi_out; }
  local.info = g_storage.msc.scsi.info;
  local.stage = 8;
  for (unsigned int i = 0; i < 4u; i++)
    {
      uint64_t lba = i < 2u ? 0 : local.info.blocks - 1u;
      completed = 0;
      ret = scsi_read(&g_storage.msc.scsi, lba, 1u, g_storage_read,
                        sizeof(g_storage_read), &completed);
      if (ret != 0) { goto scsi_out; }
      if (completed != 1u) { ret = -EPROTO; goto scsi_out; }
      local.reads_completed++;
      if ((i & 1u) == 0)
        {
          memcpy(g_storage_reference, g_storage_read, local.info.block_size);
        }
      else if (memcmp(g_storage_reference, g_storage_read, local.info.block_size) != 0)
        { ret = -EILSEQ; goto scsi_out; }
      if (i == 1u) { local.first_crc = storage_crc(g_storage_read, local.info.block_size); }
      if (i == 3u) { local.last_crc = storage_crc(g_storage_read, local.info.block_size); }
    }
  local.repeat_equal = true;
  if (selector->verify_crc)
    {
      if (local.first_crc != selector->first_crc || local.last_crc != selector->last_crc)
        { ret = -EILSEQ; goto scsi_out; }
      local.expected_crc_match = true;
    }
  local.stage = 9;
  ret = 0;
scsi_out:
  local.scsi_error = g_storage.msc.scsi.last_error;
out:
  local.error = ret;
  *result = local;
  return ret;
}

int raspi4b_usb_storage_retire(void)
{
  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
  if (!g_storage.retained) { return 0; }
  if (g_storage.device->controller != NULL || g_storage.device->slot_id != 0 ||
      g_storage.controller->devices[g_storage.slot] == g_storage.device ||
      g_storage.in.device != NULL || g_storage.out.device != NULL)
    { return -EBUSY; }
  memset(&g_storage, 0, sizeof(g_storage));
  return 0;
}

int raspi4b_usb_storage_reset(void)
{
  if (!raspi4b_xhci_owner_held()) { return -EPERM; }
  if (!g_storage.retained || g_storage.bot.self != &g_storage.bot ||
      (g_storage.bot.state != USB_BOT_NEEDS_RESET &&
       g_storage.bot.state != USB_BOT_READY))
    { return -ENODEV; }
  int ret = usb_bot_reset(&g_storage.bot);
  if (ret == 0)
    {
      g_storage.msc.scsi.ready = false;
      g_storage.msc.scsi.busy = false;
    }
  return ret;
}

struct scsi_device_s *raspi4b_usb_storage_scsi(void)
{
  if (!raspi4b_xhci_owner_held() || !g_storage.retained ||
      g_storage.msc.self != &g_storage.msc ||
      g_storage.msc.scsi.self != &g_storage.msc.scsi)
    { return NULL; }
  return &g_storage.msc.scsi;
}

bool raspi4b_usb_storage_retained(void)
{
  return g_storage.retained;
}
