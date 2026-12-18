/****************************************************************************
 * drivers/usb/usb_hid_boot.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independently implemented from USB-IF HID1.11, sections7.2, B, C, F and G.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "usb_hid_boot.h"

static bool cpu_overlap(const void *a, size_t asize,
                           const void *b, size_t bsize)
{
  uintptr_t ac = (uintptr_t)a, bc = (uintptr_t)b;
  return asize != 0 && bsize != 0 &&
         (ac <= bc ? bc - ac < asize : ac - bc < bsize);
}

static bool dma_overlap(const struct xhci_dma_buffer_s *a,
                           const struct xhci_dma_buffer_s *b)
{
  return cpu_overlap(a->cpu, a->size, b->cpu, b->size) ||
         (a->bus <= b->bus ? b->bus - a->bus < a->size :
                             a->bus - b->bus < b->size);
}

static int owned(const struct usb_hid_boot_s *hid)
{
  if (hid == NULL) { return -EINVAL; }
  if (hid->self != hid) { return -ENODEV; }
  return hid->state == USB_HID_BOOT_BUSY ? -EBUSY : 0;
}

static bool endpoint_ready(const struct usb_hid_boot_s *hid)
{
  struct xhci_device_s *d = hid->device;
  struct xhci_interrupt_endpoint_s *e = hid->in;
  if (d == NULL || d->controller == NULL || e == NULL) { return false; }
  struct xhci_bulk_endpoint_s *b = &e->ring_state;
  return b->device == d && b->interrupt == e && b->id >= 2u && b->id < 32u &&
         d->bulk[b->id] == b &&
         (hid->self == NULL || e->class_owner == hid->self) &&
         d->configuration == hid->interface.configuration_value;
}

static bool cpu_conflict(const struct usb_hid_boot_s *hid,
                            const void *p, size_t length)
{
  return p == NULL || length - 1u > UINTPTR_MAX - (uintptr_t)p ||
         cpu_overlap(p, length, hid, sizeof(*hid)) ||
         cpu_overlap(p, length, hid->device, sizeof(*hid->device)) ||
         cpu_overlap(p, length, hid->in, sizeof(*hid->in)) ||
         cpu_overlap(p, length, hid->workspace.report.cpu, 8u) ||
         cpu_overlap(p, length, hid->workspace.scratch.cpu, 2u);
}

static int control(struct usb_hid_boot_s *hid, uint8_t request_type,
                      uint8_t request, uint16_t value, uint16_t length,
                      int expected_byte)
{
  struct xhci_setup_s setup =
    { request_type, request, value, hid->interface.interface_number, length };
  size_t transferred;
  int ret = xhci_device_control(hid->device, &setup,
                   length ? &hid->workspace.scratch : NULL, &transferred);
  if (ret == 0 && transferred != length) { ret = -EPROTO; }
  if (ret == 0 && expected_byte >= 0 &&
      ((uint8_t *)hid->workspace.scratch.cpu)[0] != (unsigned int)expected_byte)
    { ret = -EPROTO; }
  return ret;
}

int usb_hid_boot_bind(struct usb_hid_boot_s *hid, struct xhci_device_s *device,
                       struct xhci_interrupt_endpoint_s *in,
                       const struct usb_hid_boot_workspace_s *workspace,
                       const void *configuration, size_t configuration_length,
                       const struct usb_hid_boot_match_s *match)
{
  if (hid == NULL || device == NULL || in == NULL || workspace == NULL)
    { return -EINVAL; }
  if (hid->self != NULL || hid->state != USB_HID_BOOT_UNBOUND) { return -EBUSY; }
  struct usb_hid_boot_s candidate = { 0 };
  int ret = usb_config_select_hid_boot(configuration, configuration_length,
                                 device->speed, match, &candidate.interface);
  if (ret < 0) { return ret; }
  candidate.device = device;
  candidate.in = in;
  if (!endpoint_ready(&candidate) || !in->ring_state.running ||
      in->ring_state.recovery_failed || in->ring_state.recovering ||
      in->pending || in->completed || in->ring_state.retained_data.size ||
      in->class_owner != NULL)
    { return -ENODEV; }
  unsigned int interval = device->speed == 3u ?
                           candidate.interface.in_interval - 1u : 3u;
  if (device->speed != 3u)
    for (unsigned int n = candidate.interface.in_interval; n >= 2u; n >>= 1)
      { interval++; }
  if (in->ring_state.address != candidate.interface.in_address ||
      in->ring_state.max_packet != (candidate.interface.in_max_packet & 0x7ffu) ||
      in->burst != ((candidate.interface.in_max_packet >> 11) & 3u) ||
      in->interval != interval)
    { return -EINVAL; }
  struct xhci_dma_buffer_s spans[2] = { workspace->report, workspace->scratch };
  spans[0].size = 8u; spans[1].size = 2u;
  for (unsigned int i = 0; i < 2u; i++)
    {
      ret = xhci_device_check_dma(device, i ? &workspace->scratch :
                                               &workspace->report,
                                  spans[i].size);
      if (ret < 0) { return ret; }
      if (cpu_overlap(hid, sizeof(*hid), spans[i].cpu, spans[i].size) ||
          cpu_overlap(device, sizeof(*device), spans[i].cpu, spans[i].size) ||
          cpu_overlap(in, sizeof(*in), spans[i].cpu, spans[i].size) ||
          cpu_overlap(device->controller, sizeof(*device->controller),
                         spans[i].cpu, spans[i].size))
        { return -EINVAL; }
    }
  if (dma_overlap(&spans[0], &spans[1]) ||
      cpu_overlap(hid, sizeof(*hid), device, sizeof(*device)) ||
      cpu_overlap(hid, sizeof(*hid), in, sizeof(*in)) ||
      cpu_overlap(hid, sizeof(*hid), device->controller, sizeof(*device->controller)))
    { return -EINVAL; }
  candidate.self = hid;
  candidate.workspace = *workspace;
  candidate.state = USB_HID_BOOT_BUSY;
  *hid = candidate;
  in->class_owner = hid;
  ret = control(hid, 0x21u, 0x0bu, 0, 0, -1); /* SET_PROTOCOL(boot). */
  if (ret == 0) { ret = control(hid, 0xa1u, 3u, 0, 1u, 0); }
  if (ret == 0 && hid->interface.protocol == USB_HID_BOOT_KEYBOARD)
    {
      ret = control(hid, 0x21u, 0x0au, 0, 0, -1); /* SET_IDLE(0/all). */
      if (ret == 0) { ret = control(hid, 0xa1u, 2u, 0, 1u, 0); }
    }
  hid->state = ret == 0 ? USB_HID_BOOT_READY : USB_HID_BOOT_FAILED;
  return ret;
}

static bool bit(const uint8_t *keys, unsigned int usage)
{
  return (keys[usage / 8u] & (1u << (usage & 7u))) != 0;
}

static void push(struct usb_hid_boot_s *hid,
                    const struct usb_hid_boot_event_s *event)
{
  hid->queue[(hid->head + hid->count) % USB_HID_BOOT_QUEUE_SIZE] = *event;
  hid->count++;
}

static unsigned int releases(const struct usb_hid_boot_s *hid)
{
  unsigned int n = hid->buttons != 0 ? 1u : 0;
  for (unsigned int usage = 0; usage < 256u; usage++)
    if (bit(hid->keys, usage)) { n++; }
  return n;
}

static void release_input(struct usb_hid_boot_s *hid)
{
  for (unsigned int usage = 0; usage < 256u; usage++)
    if (bit(hid->keys, usage))
      {
        struct usb_hid_boot_event_s event =
          { .type = USB_HID_BOOT_KEY, .usage = usage };
        push(hid, &event);
      }
  if (hid->buttons)
    {
      struct usb_hid_boot_event_s event = { .type = USB_HID_BOOT_POINTER };
      push(hid, &event);
    }
  memset(hid->keys, 0, sizeof(hid->keys));
  hid->buttons = 0;
}

static int decode(struct usb_hid_boot_s *hid)
{
  struct usb_hid_boot_event_s events[29] = { 0 }; /* 14 up +14 down +error. */
  uint8_t keys[32] = { 0 };
  unsigned int count = 0;
  unsigned int buttons = hid->buttons;
  const uint8_t *p = hid->report;
  if (hid->interface.protocol == USB_HID_BOOT_MOUSE)
    {
      if (hid->report_length < 3u || hid->report_length > 8u) { return -EPROTO; }
      buttons = p[0] & 7u;
      /* HID5.10: -128 is outside boot's -127..127; ignore that field. */
      int dx = p[1] == 128u ? 0 : p[1] > 128u ? (int)p[1] - 256 : p[1];
      int dy = p[2] == 128u ? 0 : p[2] > 128u ? (int)p[2] - 256 : p[2];
      if (buttons != hid->buttons || dx != 0 || dy != 0)
        {
          events[count++] = (struct usb_hid_boot_event_s)
            { .type = USB_HID_BOOT_POINTER, .buttons = buttons, .dx = dx, .dy = dy };
        }
    }
  else
    {
      if (hid->report_length != 8u) { return -EPROTO; }
      unsigned int error = 0;
      for (unsigned int i = 2; i < 8u; i++)
        {
          unsigned int usage = p[i];
          if (usage >= 1u && usage <= 3u) { error = usage; }
          else if (usage >= 0xe0u && usage <= 0xe7u) { return -EPROTO; }
          else if (usage != 0) { keys[usage / 8u] |= 1u << (usage & 7u); }
        }
      if (error)
        {
          memcpy(keys, hid->keys, sizeof(keys));
          events[count++] = (struct usb_hid_boot_event_s)
            { .type = USB_HID_BOOT_ERROR, .value = error };
        }
      keys[28] = p[0]; /* Modifiers E0..E7; ignore reserved/OEM byte1. */
      /* Release old keys before new presses. Publish modifier presses
       * first so a downstream layout consumer sees Shift before a key
       * that arrives in the same report. Array position is immaterial.
       */
      for (unsigned int phase = 0; phase < 3u; phase++)
        for (unsigned int usage = 0; usage < 256u; usage++)
          {
            bool pressed = bit(keys, usage);
            bool modifier = usage >= 0xe0u && usage <= 0xe7u;
            if (pressed != bit(hid->keys, usage) &&
                ((phase == 0 && !pressed) ||
                 (phase == 1 && pressed && modifier) ||
                 (phase == 2 && pressed && !modifier)))
              {
                events[count++] = (struct usb_hid_boot_event_s)
                  { .type = USB_HID_BOOT_KEY, .usage = usage, .value = pressed };
              }
          }
    }
  if (count > USB_HID_BOOT_QUEUE_SIZE - hid->count) { return -ENOSPC; }
  for (unsigned int n = 0; n < count; n++) { push(hid, &events[n]); }
  memcpy(hid->keys, keys, sizeof(keys));
  hid->buttons = buttons;
  return 0;
}

int usb_hid_boot_submit(struct usb_hid_boot_s *hid)
{
  int ret = owned(hid);
  if (ret < 0) { return ret; }
  if (hid->state != USB_HID_BOOT_READY)
    { return hid->state == USB_HID_BOOT_WAITING ||
             hid->state == USB_HID_BOOT_REPORT ? -EBUSY : -EUCLEAN; }
  if (!endpoint_ready(hid)) { return -ENODEV; }
  hid->state = USB_HID_BOOT_BUSY;
  ret = xhci_interrupt_submit(hid->in, &hid->workspace.report, 8u);
  hid->state = ret == 0 ? USB_HID_BOOT_WAITING : USB_HID_BOOT_FAILED;
  return ret;
}

int usb_hid_boot_poll(struct usb_hid_boot_s *hid)
{
  int ret = owned(hid);
  if (ret < 0) { return ret; }
  if (hid->state != USB_HID_BOOT_WAITING && hid->state != USB_HID_BOOT_REPORT)
    { return hid->state == USB_HID_BOOT_READY ? -EINVAL : -EUCLEAN; }
  if (!endpoint_ready(hid)) { return -ENODEV; }
  if (hid->state == USB_HID_BOOT_WAITING)
    {
      size_t length = 0;
      hid->state = USB_HID_BOOT_BUSY;
      ret = xhci_interrupt_poll(hid->in, &length);
      if (ret == -EAGAIN) { hid->state = USB_HID_BOOT_WAITING; return ret; }
      if (ret < 0)
        {
          hid->state = ret == -EPIPE ? USB_HID_BOOT_STALLED : USB_HID_BOOT_FAILED;
          return ret;
        }
      if (length > sizeof(hid->report))
        { hid->state = USB_HID_BOOT_FAILED; return -EPROTO; }
      memcpy(hid->report, hid->workspace.report.cpu, length);
      hid->report_length = length;
    }
  hid->state = USB_HID_BOOT_BUSY;
  ret = decode(hid);
  hid->state = ret == 0 ? USB_HID_BOOT_READY :
               ret == -ENOSPC ? USB_HID_BOOT_REPORT : USB_HID_BOOT_FAILED;
  return ret;
}

int usb_hid_boot_read(struct usb_hid_boot_s *hid,
                       struct usb_hid_boot_event_s *event)
{
  int ret = owned(hid);
  if (ret < 0) { return ret; }
  if (cpu_conflict(hid, event, sizeof(*event))) { return -EINVAL; }
  if (hid->count == 0) { return -EAGAIN; }
  *event = hid->queue[hid->head];
  hid->head = (hid->head + 1u) % USB_HID_BOOT_QUEUE_SIZE;
  hid->count--;
  return 0;
}

static int stop(struct usb_hid_boot_s *hid, bool stalled)
{
  int ret = owned(hid);
  if (ret < 0) { return ret; }
  if (stalled ? hid->state != USB_HID_BOOT_STALLED :
      (hid->state != USB_HID_BOOT_READY && hid->state != USB_HID_BOOT_WAITING &&
       hid->state != USB_HID_BOOT_REPORT))
    { return -EUCLEAN; }
  if (!endpoint_ready(hid)) { return -ENODEV; }
  if (releases(hid) > USB_HID_BOOT_QUEUE_SIZE - hid->count) { return -ENOSPC; }
  hid->state = USB_HID_BOOT_BUSY;
  ret = stalled ? xhci_interrupt_clear_stall(hid->in, &hid->workspace.scratch) :
                 xhci_interrupt_cancel(hid->in);
  if (ret == 0)
    {
      release_input(hid);
      memset(hid->report, 0, sizeof(hid->report));
      hid->report_length = 0;
    }
  hid->state = ret == 0 ? USB_HID_BOOT_READY : USB_HID_BOOT_FAILED;
  return ret;
}

int usb_hid_boot_cancel(struct usb_hid_boot_s *hid)
{
  return stop(hid, false);
}

int usb_hid_boot_clear_stall(struct usb_hid_boot_s *hid)
{
  return stop(hid, true);
}

int usb_hid_boot_set_leds(struct usb_hid_boot_s *hid, unsigned int leds)
{
  int ret = owned(hid);
  if (ret < 0) { return ret; }
  if (leds > 31u) { return -EINVAL; }
  if (hid->interface.protocol != USB_HID_BOOT_KEYBOARD) { return -ENOTSUP; }
  if (hid->state != USB_HID_BOOT_READY && hid->state != USB_HID_BOOT_WAITING &&
      hid->state != USB_HID_BOOT_REPORT)
    { return -EUCLEAN; }
  if (!endpoint_ready(hid)) { return -ENODEV; }
  ret = xhci_device_check_dma(hid->device, &hid->workspace.scratch, 2u);
  if (ret < 0) { return ret; }
  enum usb_hid_boot_state_e previous = hid->state;
  hid->state = USB_HID_BOOT_BUSY;
  ((uint8_t *)hid->workspace.scratch.cpu)[0] = leds;
  ret = control(hid, 0x21u, 9u, 0x0200u, 1u, -1);
  if (ret == 0) { hid->leds = leds; }
  hid->state = ret == 0 ? previous : USB_HID_BOOT_FAILED;
  return ret;
}

int usb_hid_boot_release(struct usb_hid_boot_s *hid)
{
  int ret = owned(hid);
  if (ret < 0) { return ret; }
  if (hid->in->ring_state.device != NULL &&
      (!hid->in->stopped || hid->in->pending))
    { return -EBUSY; }
  if (releases(hid) > USB_HID_BOOT_QUEUE_SIZE - hid->count) { return -ENOSPC; }
  release_input(hid);
  return 0;
}

int usb_hid_boot_retire(struct usb_hid_boot_s *hid)
{
  int ret = owned(hid);
  if (ret < 0) { return ret; }
  if (hid->in->ring_state.device != NULL || hid->device->controller != NULL ||
      hid->count != 0 || releases(hid) != 0)
    { return -EBUSY; }
  memset(hid, 0, sizeof(*hid));
  return 0;
}
