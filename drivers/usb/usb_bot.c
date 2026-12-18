/****************************************************************************
 * drivers/usb/usb_bot.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independently implemented from USB-IF Bulk-Only Transport Revision 1.0.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "usb_bot.h"

static void put32(uint8_t *p, uint32_t value)
{
  for (unsigned int i = 0; i < 4u; i++) { p[i] = value >> (i * 8u); }
}

static uint32_t get32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool overlap(const struct xhci_dma_buffer_s *a,
                       const struct xhci_dma_buffer_s *b)
{
  /* Spans have already passed overflow checks. */
  uintptr_t ac = (uintptr_t)a->cpu;
  uintptr_t bc = (uintptr_t)b->cpu;
  return (ac <= bc ? bc - ac < a->size : ac - bc < b->size) ||
         (a->bus <= b->bus ? b->bus - a->bus < a->size :
                             a->bus - b->bus < b->size);
}

static int check_workspace(struct xhci_device_s *device,
                             const struct usb_bot_workspace_s *w)
{
  struct xhci_dma_buffer_s spans[4] = { w->cbw, w->csw, w->data, w->scratch };
  const size_t lengths[4] = { 31u, 13u, w->data.size, 2u };
  for (unsigned int i = 0; i < 4u; i++)
    {
      int ret = xhci_device_check_dma(device, &spans[i], lengths[i]);
      if (ret < 0) { return ret; }
      spans[i].size = lengths[i];
      for (unsigned int j = 0; j < i; j++)
        {
          if (overlap(&spans[i], &spans[j])) { return -EINVAL; }
        }
    }
  return 0;
}

static bool pair_ready(const struct usb_bot_s *bot, bool running)
{
  struct xhci_device_s *device = bot->device;
  return device != NULL && device->controller != NULL &&
         bot->in != NULL && bot->out != NULL && bot->in != bot->out &&
         bot->in->device == device && bot->out->device == device &&
         bot->in->id >= 2u && bot->in->id < 32u &&
         bot->out->id >= 2u && bot->out->id < 32u &&
         device->bulk[bot->in->id] == bot->in &&
         device->bulk[bot->out->id] == bot->out &&
         (bot->in->address & 128u) != 0 && (bot->out->address & 128u) == 0 &&
         device->configuration == bot->configuration &&
         (!running || (bot->in->running && bot->out->running));
}

static bool cpu_overlap(const void *a, size_t alen, const void *b, size_t blen)
{
  uintptr_t ac = (uintptr_t)a, bc = (uintptr_t)b;
  return alen != 0 && blen != 0 &&
         (ac <= bc ? bc - ac < alen : ac - bc < blen);
}

static bool cpu_conflict(const struct usb_bot_s *bot, const void *buffer,
                           size_t length)
{
  const struct usb_bot_workspace_s *w = &bot->workspace;
  return length != 0 &&
         (buffer == NULL || length - 1u > UINTPTR_MAX - (uintptr_t)buffer ||
          cpu_overlap(buffer, length, bot->self, sizeof(*bot)) ||
          cpu_overlap(buffer, length, w->cbw.cpu, 31u) ||
          cpu_overlap(buffer, length, w->csw.cpu, 13u) ||
          cpu_overlap(buffer, length, w->data.cpu, w->data.size) ||
          cpu_overlap(buffer, length, w->scratch.cpu, 2u));
}

int usb_bot_bind(struct usb_bot_s *bot, struct xhci_device_s *device,
                   struct xhci_bulk_endpoint_s *in,
                   struct xhci_bulk_endpoint_s *out,
                   const struct usb_bot_workspace_s *workspace,
                   const void *configuration, size_t configuration_length,
                   unsigned int interface_number)
{
  struct usb_bulk_match_s match = { interface_number, 8u, 6u, 0x50u };
  struct usb_bulk_interface_s selected;
  struct usb_bot_s candidate = { 0 };
  struct xhci_setup_s setup =
    { .request_type = 0xa1u, .request = 0xfeu, .length = 1u };
  size_t transferred;
  int ret;

  if (bot == NULL || workspace == NULL || device == NULL) { return -EINVAL; }
  if (bot->self != NULL || bot->state != USB_BOT_UNBOUND) { return -EBUSY; }
  ret = usb_config_select_bulk(configuration, configuration_length, device->speed,
                                &match, &selected);
  if (ret < 0) { return ret; }
  candidate.device = device;
  candidate.in = in;
  candidate.out = out;
  candidate.configuration = selected.configuration_value;
  if (!pair_ready(&candidate, true)) { return -ENODEV; }
  if (in->address != selected.in_address || out->address != selected.out_address ||
      in->max_packet != selected.in_max_packet ||
      out->max_packet != selected.out_max_packet)
    {
      return -EINVAL;
    }
  ret = check_workspace(device, workspace);
  if (ret < 0) { return ret; }
  /* The protocol object itself must never be exposed to its workspace DMA. */
  const struct xhci_dma_buffer_s spans[4] =
    { workspace->cbw, workspace->csw, workspace->data, workspace->scratch };
  for (unsigned int i = 0; i < 4u; i++)
    {
      if (cpu_overlap(bot, sizeof(*bot), spans[i].cpu, spans[i].size))
        { return -EINVAL; }
    }
  candidate.self = bot;
  candidate.workspace = *workspace;
  candidate.interface_number = selected.interface_number;
  candidate.next_tag = 1u;
  candidate.state = USB_BOT_BUSY;
  *bot = candidate;
  setup.index = bot->interface_number;
  ret = xhci_device_control(device, &setup, &bot->workspace.scratch, &transferred);
  if (ret == -EPIPE)
    {
      ret = xhci_device_clear_ep0_stall(device);
      if (ret == 0) { bot->max_lun = 0; }
    }
  else if (ret == 0)
    {
      if (transferred != 1u || ((uint8_t *)workspace->scratch.cpu)[0] > 15u)
        { ret = -EPROTO; }
      else { bot->max_lun = ((uint8_t *)workspace->scratch.cpu)[0]; }
    }
  bot->state = ret == 0 ? USB_BOT_READY : USB_BOT_FAILED;
  return ret;
}

int usb_bot_command(struct usb_bot_s *bot, unsigned int lun,
                      const void *cdb, size_t cdb_length, bool in,
                      void *data, size_t length,
                      struct usb_bot_result_s *result)
{
  uint8_t cbw[31] = { 0 };
  struct usb_bot_result_s decoded = { 0 };
  size_t transferred;
  size_t wire_data = 0;
  bool data_stalled = false;
  int ret;

  if (bot == NULL || result == NULL || cdb == NULL ||
      cdb_length == 0 || cdb_length > 16u || (length != 0 && data == NULL))
    { return -EINVAL; }
  if (bot->self != bot) { return -ENODEV; }
  if (bot->state != USB_BOT_READY)
    { return bot->state == USB_BOT_BUSY ? -EBUSY : -EUCLEAN; }
  if (!pair_ready(bot, true)) { return -ENODEV; }
  if (lun > bot->max_lun) { return -EINVAL; }
  if (length > bot->workspace.data.size) { return -ENOTSUP; }
  ret = check_workspace(bot->device, &bot->workspace);
  if (ret < 0) { return ret; }
  if (cpu_conflict(bot, data, length) ||
      cpu_conflict(bot, result, sizeof(*result)) ||
      cpu_overlap(data, length, result, sizeof(*result)))
    { return -EINVAL; }

  put32(cbw, 0x43425355u);
  uint32_t tag = bot->next_tag;
  put32(cbw + 4, tag);
  put32(cbw + 8, (uint32_t)length);
  cbw[12] = length != 0 && in ? 128u : 0;
  cbw[13] = lun;
  cbw[14] = cdb_length;
  memcpy(cbw + 15, cdb, cdb_length);
  /* Publish busy and consume the tag before the first CBW can reach DMA. */
  bot->state = USB_BOT_BUSY;
  bot->next_tag++;
  if (bot->next_tag == 0) { bot->next_tag = 1u; }
  memcpy(bot->workspace.cbw.cpu, cbw, sizeof(cbw));
  ret = xhci_bulk_transfer(bot->out, &bot->workspace.cbw, 31u, &transferred);
  if (ret < 0 || transferred != 31u)
    {
      if (ret == 0) { ret = -EPROTO; }
      goto needs_reset;
    }
  if (length != 0)
    {
      struct xhci_bulk_endpoint_s *ep = in ? bot->in : bot->out;
      if (!in) { memcpy(bot->workspace.data.cpu, data, length); }
      ret = xhci_bulk_transfer(ep, &bot->workspace.data, length, &wire_data);
      if (ret == -EPIPE)
        {
          data_stalled = true;
          ret = xhci_bulk_reset(ep, &bot->workspace.scratch);
          if (ret < 0) { goto failed; }
        }
      else if (ret < 0) { goto needs_reset; }
    }
  ret = xhci_bulk_transfer(bot->in, &bot->workspace.csw, 13u, &transferred);
  if (ret == -EPIPE)
    {
      ret = xhci_bulk_reset(bot->in, &bot->workspace.scratch);
      if (ret < 0) { goto failed; }
      /* BOT retries only the CSW, once; never the command or its data. */
      ret = xhci_bulk_transfer(bot->in, &bot->workspace.csw, 13u, &transferred);
    }
  if (ret < 0) { goto needs_reset; }
  const uint8_t *csw = bot->workspace.csw.cpu;
  if (transferred != 13u || get32(csw) != 0x53425355u ||
      get32(csw + 4) != tag || csw[12] > 2u)
    {
      ret = -EPROTO;
      goto needs_reset;
    }
  /* Phase Error is meaningful regardless of residue, and always resets. */
  if (csw[12] == 2u || get32(csw + 8) > length)
    {
      ret = -EPROTO;
      goto needs_reset;
    }
  decoded.status = csw[12];
  decoded.residue = get32(csw + 8);
  decoded.transferred = wire_data;
  decoded.relevant = length - decoded.residue;
  if (in && !data_stalled && decoded.relevant > wire_data)
    {
      ret = -EPROTO;
      goto needs_reset;
    }
  if (in && data_stalled && decoded.relevant != 0)
    {
      *result = decoded;
      bot->state = USB_BOT_READY;
      return -ENODATA;
    }
  if (in && decoded.relevant != 0)
    { memcpy(data, bot->workspace.data.cpu, decoded.relevant); }
  *result = decoded;
  bot->state = USB_BOT_READY;
  return 0;

needs_reset:
  bot->state = USB_BOT_NEEDS_RESET;
  return ret;
failed:
  bot->state = USB_BOT_FAILED;
  return ret;
}

int usb_bot_reset(struct usb_bot_s *bot)
{
  struct xhci_setup_s setup = { .request_type = 0x21u, .request = 0xffu };
  size_t transferred;
  int ret;
  if (bot == NULL) { return -EINVAL; }
  if (bot->self != bot) { return -ENODEV; }
  if (bot->state != USB_BOT_READY && bot->state != USB_BOT_NEEDS_RESET)
    { return bot->state == USB_BOT_BUSY ? -EBUSY : -EUCLEAN; }
  if (!pair_ready(bot, false)) { return -ENODEV; }
  ret = xhci_device_check_dma(bot->device, &bot->workspace.scratch, 2u);
  if (ret < 0) { return ret; }
  bot->state = USB_BOT_BUSY;
  ret = xhci_bulk_quiesce(bot->in);
  if (ret < 0) { goto out; }
  ret = xhci_bulk_quiesce(bot->out);
  if (ret < 0) { goto out; }
  setup.index = bot->interface_number;
  ret = xhci_device_control(bot->device, &setup, NULL, &transferred);
  if (ret < 0) { goto out; }
  ret = xhci_bulk_reset(bot->in, &bot->workspace.scratch);
  if (ret < 0) { goto out; }
  ret = xhci_bulk_reset(bot->out, &bot->workspace.scratch);
out:
  bot->state = ret == 0 ? USB_BOT_READY : USB_BOT_FAILED;
  return ret;
}
