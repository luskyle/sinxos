/****************************************************************************
 * tests/usb/test_usb_hid_boot.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define XHCI_INTERRUPT_NO_MAIN
#include "test_xhci_interrupt.c"
#include "drivers/usb/usb_hid_boot.h"

static struct usb_hid_boot_s hid;
static uint8_t config[41];
static unsigned int class_sessions;
static unsigned int input_reports;
static unsigned int input_events;
static unsigned int control_faults;
static unsigned int transport_faults;
static unsigned int preflights;
static unsigned int lifecycle_cases;
static struct
{
  unsigned int calls;
  unsigned int request;
  unsigned int length;
  unsigned int fail_at;
  unsigned int fail_mode;
  unsigned int protocol;
  unsigned int idle;
  unsigned int leds;
  unsigned int set_leds;
  unsigned int configuration_reads;
  unsigned int operation; /* 1 healthy cancel, 2 clear STALL. */
  unsigned int commands;
  unsigned int recovery_controls;
  unsigned int command_fail;
  bool led_race;
  bool dequeued;
  uint8_t old_ring[XHCI_DEFAULT_EP0_TRBS * 16u];
  struct xhci_dma_buffer_s old_data;
} hm;
static void send_report(const uint8_t *bytes, size_t length, unsigned int code);
static void start_operation(unsigned int operation);

static struct usb_hid_boot_workspace_s hid_workspace(void)
{
  return (struct usb_hid_boot_workspace_s)
    { payload(0), { scratch, fake_bus(scratch), sizeof(scratch) } };
}

static void class_reentry(void)
{
  if (hid.self != &hid || hid.state != USB_HID_BOOT_BUSY) { return; }
  struct usb_hid_boot_event_s event;
  unsigned int writes = fake.mmio_writes;
  assert(usb_hid_boot_submit(&hid) == -EBUSY);
  assert(usb_hid_boot_poll(&hid) == -EBUSY);
  assert(usb_hid_boot_read(&hid, &event) == -EBUSY);
  assert(usb_hid_boot_cancel(&hid) == -EBUSY);
  assert(usb_hid_boot_clear_stall(&hid) == -EBUSY);
  assert(usb_hid_boot_set_leds(&hid, 0) == -EBUSY);
  assert(usb_hid_boot_release(&hid) == -EBUSY);
  assert(usb_hid_boot_retire(&hid) == -EBUSY);
  assert(fake.mmio_writes == writes);
}

static bool class_normal(unsigned int slot, unsigned int id, struct xhci_trb_s *trb)
{
  class_reentry();
  return hold_normal(slot, id, trb);
}

static void class_flush(void *arg, const void *address, size_t length)
{
  class_reentry();
  fake_flush(arg, address, length);
}

static void class_invalidate(void *arg, const void *address, size_t length)
{
  class_reentry();
  fake_invalidate(arg, address, length);
}

static void retain_old(void)
{
  if (!hm.operation) { return; }
  struct xhci_bulk_endpoint_s *b = &interrupts[0].ring_state;
  assert(b->retained_data.size == hm.old_data.size && b->recovering && !b->running);
  if (!hm.dequeued) { assert(!memcmp(b->ring.cpu, hm.old_ring, b->ring.size)); }
}

static bool class_command(unsigned int type, unsigned int slot, unsigned int id,
                            const struct xhci_trb_s *trb, bool failed)
{
  assert(hm.operation && slot == periodic[0].slot && id == periodic[0].id);
  struct xhci_interrupt_endpoint_s *e = &interrupts[0];
  struct xhci_bulk_endpoint_s *b = &e->ring_state;
  struct fake_bulk_s *hw = &fake.devices[slot].bulk[id];
  uint32_t *ep = fake.devices[slot].output + id * 8u;
  retain_old(); class_reentry();
  assert(!trb->status && !(trb->control & ((1u << 9) | (1u << 23))));
  hm.commands++;
  if (type == 16u)
    {
      assert((ep[0] & 7u) == 3u && trb->parameter == (b->ring.bus | 1u));
      assert(hm.operation == 1u || (hm.recovery_controls == 2u && !hw->halted));
      assert(hw->host_toggle == hw->device_toggle);
      if (!failed)
        {
          hm.dequeued = true; periodic[0].held = NULL;
          hw->consumer = 0; hw->cycle = 1u;
          ep[2] = trb->parameter; ep[3] = trb->parameter >> 32;
        }
    }
  else
    {
      assert(type == (hm.operation == 1u ? 15u : 14u) && trb->parameter == 0);
      if (!failed)
        {
          if (hm.operation == 1u)
            {
              uint64_t pointer = e->pending ? e->pending_trb :
                                              b->ring.bus + b->index * 16u;
              unsigned int index = fake.event_producer;
              emit_event(pointer, 32u, slot, id);
              event_ring[index].status = (e->pending ? 26u << 24 | 8u : 27u << 24);
              ep[2] = pointer | b->cycle; ep[3] = pointer >> 32;
            }
          else { assert(hw->halted); hw->host_toggle = 0; }
          ep[0] = (ep[0] & ~7u) | 3u; hw->stopped = true;
        }
    }
  return true;
}

static void class_setup(unsigned int slot, const struct xhci_trb_s *trb)
{
  class_reentry(); retain_old();
  uint64_t setup = trb->parameter;
  unsigned int type = setup & 255u;
  unsigned int request = (setup >> 8) & 255u;
  unsigned int value = (setup >> 16) & 65535u;
  unsigned int index = (setup >> 32) & 65535u;
  unsigned int length = setup >> 48;
  if (type == 0x80u && request == 6u)
    { hm.configuration_reads++; return; }
  assert(slot == periodic[0].slot);
  if (hm.operation == 2u)
    {
      struct xhci_bulk_endpoint_s *b = &interrupts[0].ring_state;
      struct fake_bulk_s *hw = &fake.devices[slot].bulk[b->id];
      assert(index == b->address && !value);
      if (!hm.recovery_controls)
        {
          assert(type == 2u && request == 1u && !length);
          hw->halted = false; hw->device_toggle = 0;
        }
      else { assert(hm.recovery_controls == 1u && type == 0x82u && !request && length == 2u); }
      hm.recovery_controls++;
    }
  else
    {
      assert(index == 9u);
      if (request == 9u)
        {
          assert(type == 0x21u && value == 0x0200u && length == 1u);
          if (hm.led_race)
            {
              const uint8_t input[8] = { 2u, 0, 4u };
              send_report(input, 8u, 1u);
            }
        }
      else
        {
          static const unsigned int requests[] = { 11u, 3u, 10u, 2u };
          assert(hm.calls < 4u && request == requests[hm.calls] && value == 0);
          assert(type == (hm.calls & 1u ? 0xa1u : 0x21u));
          assert(length == (hm.calls & 1u ? 1u : 0));
        }
    }
  hm.calls++; hm.request = request; hm.length = length;
  bool fail = hm.calls == hm.fail_at;
  if (!fail || hm.fail_mode > 1u)
    {
      if (request == 11u) { hm.protocol = 0; }
      if (request == 10u) { hm.idle = 0; }
    }
  if (fail)
    {
      if (hm.fail_mode == 0u) { fake.transfer_stall = true; }
      if (hm.fail_mode == 1u) { fake.omit_control_status = true; }
      if (hm.fail_mode == 2u) { fake.bad_completion = true; }
      if (hm.fail_mode == 3u) { fake.data_slot_override = slot + 1u; }
      if (hm.fail_mode == 4u) { fake.control_event_data = true; }
      if (hm.fail_mode == 5u) { fake.short_transfer = true; }
    }
}

static bool class_in(unsigned int slot, const struct xhci_trb_s *trb)
{
  assert(slot == periodic[0].slot);
  uint8_t *bytes = (uint8_t *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
  memset(bytes, 0, trb->status);
  if (hm.operation == 2u) { return true; }
  assert((hm.request == 3u || hm.request == 2u) && trb->status == 1u);
  bytes[0] = hm.request == 3u ? hm.protocol : hm.idle;
  if (hm.calls == hm.fail_at && hm.fail_mode == 6u) { bytes[0] = 1u; }
  return true;
}

static void class_out(unsigned int slot, const struct xhci_trb_s *trb)
{
  assert(slot == periodic[0].slot && hm.request == 9u && trb->status == 1u);
  uint8_t *bytes = (uint8_t *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
  assert(bytes[0] == hm.set_leds); hm.leds = bytes[0];
}

static int config_transfer(void *context, uint8_t type, uint8_t request,
                             uint16_t value, uint16_t index, void *buffer,
                             size_t length, size_t *done)
{
  struct xhci_dma_buffer_s dma = { device_data[0], fake_bus(device_data[0]), 64u };
  struct xhci_setup_s setup = { type, request, value, index, length };
  int result = xhci_device_control(context, &setup, &dma, done);
  if (!result) { memcpy(buffer, dma.cpu, *done); }
  return result;
}

static struct xhci_device_s *class_prepare(unsigned int speed, unsigned int topology,
                                            unsigned int protocol, bool output)
{
  struct xhci_device_s *device = prepare(speed, topology);
  memset(&hid, 0, sizeof(hid)); memset(&hm, 0, sizeof(hm));
  uint8_t descriptors[] = { 9, 2, output ? 41 : 34, 0, 1, 1, 0, 0x80, 50,
                          9, 4, 9, 0, output ? 2 : 1, 3, 1, protocol, 0,
                          9, 0x21, 0x11, 1, 0, 1, 0x22, 63, 0,
                          7, 5, 0x81, 3, 8, 0, 10,
                          7, 5, 1, 3, 1, 0, 10 };
  memcpy(config, descriptors, sizeof(config));
  fake.configuration = config; fake.configuration_length = config[2];
  fake.configuration_index = 4u;
  fake.control_setup_hook = class_setup;
  /* Read the real descriptor through actual xHCI EP0, then choose/open IN,
   * and only then SET_CONFIGURATION, just as a board session must do. */
  struct usb_config_control_s ctl = { config_transfer, device };
  struct usb_hid_boot_match_s match = { USB_CONFIG_ANY_INTERFACE, protocol };
  struct usb_hid_boot_interface_s selected;
  uint8_t buffer[64];
  assert(usb_config_read_hid_boot(&ctl, 4u, buffer, sizeof(buffer), device->speed,
                                  &match, &selected) == 0);
  assert(hm.configuration_reads == 2u && selected.interface_number == 9u);
  assert(open_periodic(0, device, selected.in_address, 8u, 10u,
                         device->speed == 3u ? 9u : 6u, 1u) == 0);
  fake.control_setup_hook = NULL;
  select_configuration(device);
  fake.control_setup_hook = class_setup;
  fake.control_in_hook = class_in; fake.control_out_hook = class_out;
  fake.normal_trb_hook = class_normal; fake.endpoint_command_hook = class_command;
  xhci.io.flush_dcache = class_flush; xhci.io.invalidate_dcache = class_invalidate;
  hm.protocol = 1u; hm.idle = 125u;
  class_sessions++;
  return device;
}

static void bind_ok(unsigned int protocol)
{
  struct usb_hid_boot_workspace_s w = hid_workspace();
  struct usb_hid_boot_match_s match = { 9u, protocol };
  assert(usb_hid_boot_bind(&hid, interrupts[0].ring_state.device, &interrupts[0],
                           &w, config, config[2], &match) == 0);
  assert(hid.state == USB_HID_BOOT_READY && hm.protocol == 0);
  assert(hm.calls == (protocol == 1u ? 4u : 2u));
  if (protocol == 1u) { assert(hm.idle == 0); }
}

static void send_report(const uint8_t *bytes, size_t length, unsigned int code)
{
  struct periodic_model_s *p = &periodic[0];
  struct xhci_trb_s *td = p->held;
  assert(td && (td->status & 0x1ffffu) == 8u && length <= 8u);
  if (length) { memcpy((void *)(uintptr_t)(td->parameter - FAKE_BUS_OFFSET), bytes, length); }
  unsigned int index = fake.event_producer;
  emit_event(fake_bus(td), 32u, p->slot, p->id);
  event_ring[index].status = (code << 24) | (8u - length);
  if (code == 6u || code == 19u)
    {
      fake.devices[p->slot].output[p->id * 8u] = 2u;
      fake.devices[p->slot].bulk[p->id].halted = code == 6u;
    }
  p->held = NULL; input_reports++;
}

static void receive(const uint8_t *bytes, size_t length)
{
  assert(usb_hid_boot_submit(&hid) == 0);
  unsigned int writes = fake.mmio_writes;
  uint64_t elapsed = fake.elapsed_us;
  assert(usb_hid_boot_poll(&hid) == -EAGAIN);
  assert(fake.elapsed_us == elapsed && fake.mmio_writes == writes);
  assert(usb_hid_boot_submit(&hid) == -EBUSY);
  send_report(bytes, length, length == 8u ? 1u : 13u);
  assert(usb_hid_boot_poll(&hid) == 0);
}

static void event(unsigned int type, unsigned int usage, unsigned int value,
                     unsigned int buttons, int dx, int dy)
{
  struct usb_hid_boot_event_s e;
  assert(usb_hid_boot_read(&hid, &e) == 0);
  assert(e.type == type && e.usage == usage && e.value == value &&
         e.buttons == buttons && e.dx == dx && e.dy == dy);
  input_events++;
}

static void empty(void)
{
  struct usb_hid_boot_event_s e, before;
  memset(&e, 0xa5, sizeof(e)); before = e;
  assert(usb_hid_boot_read(&hid, &e) == -EAGAIN && !memcmp(&e, &before, sizeof(e)));
}

static void drain(void)
{
  struct usb_hid_boot_event_s e;
  while (usb_hid_boot_read(&hid, &e) == 0) { input_events++; }
  empty();
}

static void close_class(void)
{
  struct xhci_device_s *d = hid.device;
  assert(usb_hid_boot_retire(&hid) == -EBUSY);
  fake.bad_completion = false;
  if (xhci.command_fault)
    { assert(xhci_device_close(d) == -EIO && xhci_stop(&xhci) == 0); }
  else { assert(xhci_device_close(d) == 0); }
  /* Closed and zero-initialized endpoints must be harmless API inputs. */
  size_t done = 77u;
  struct xhci_dma_buffer_s s = hid_workspace().scratch;
  assert(xhci_device_check_dma(NULL, &s, 2u) == -ENODEV);
  assert(xhci_interrupt_poll(&interrupts[0], &done) == -ENODEV && !done);
  assert(xhci_interrupt_cancel(&interrupts[0]) == -ENODEV);
  assert(xhci_interrupt_clear_stall(&interrupts[0], &s) == -ENODEV);
  assert(usb_hid_boot_submit(&hid) < 0);
  if (hid.count != 0 || hid.buttons != 0 ||
      memcmp(hid.keys, (uint8_t[32]){ 0 }, sizeof(hid.keys)))
    { assert(usb_hid_boot_retire(&hid) == -EBUSY); }
  drain();
  assert(usb_hid_boot_release(&hid) == 0);
  if (hid.count != 0) { assert(usb_hid_boot_retire(&hid) == -EBUSY); }
  drain();
  assert(usb_hid_boot_retire(&hid) == 0 && !hid.self);
  assert(xhci_stop(&xhci) == 0);
  lifecycle_cases++;
}

static void keyboard(void)
{
  for (unsigned int topology = 0; topology < 4u; topology++)
    for (unsigned int s = 1; s <= 3u; s++)
      {
        if (topology == 3u && s != 1u) { continue; }
        class_prepare(s, topology, 1u, topology & 1u); bind_ok(1u);
        uint8_t report[8] = { 2u, 0xfau, 4u, 5u };
        receive(report, 8);
        event(1, 0xe1, 1, 0, 0, 0); event(1, 4, 1, 0, 0, 0); event(1, 5, 1, 0, 0, 0); empty();
        report[2] = 5; report[3] = 4; report[4] = 4; /* Reorder/deduplicate. */
        receive(report, 8); empty();
        report[0] = 1u; memset(report + 2, 1, 6);
        receive(report, 8);
        event(3, 0, 1, 0, 0, 0); event(1, 0xe1, 0, 0, 0, 0); event(1, 0xe0, 1, 0, 0, 0); empty();
        for (unsigned int error = 2u; error <= 3u; error++)
          {
            memset(report + 2, error, 6); receive(report, 8);
            event(3, 0, error, 0, 0, 0); empty();
          }
        memset(report, 0, 8); report[2] = 6;
        receive(report, 8);
        event(1, 4, 0, 0, 0, 0); event(1, 5, 0, 0, 0, 0); event(1, 0xe0, 0, 0, 0, 0);
        event(1, 6, 1, 0, 0, 0); empty();
        for (unsigned int n = 0; n < 130u; n++)
          {
            memset(report, 0, 8); report[2] = n & 1u ? 7u : 6u;
            receive(report, 8); drain();
          }
        assert(usb_hid_boot_submit(&hid) == 0);
        hm.set_leds = 0x15u;
        assert(usb_hid_boot_set_leds(&hid, hm.set_leds) == 0 && hm.leds == 0x15u && hid.leds == 0x15u);
        assert(hid.state == USB_HID_BOOT_WAITING && periodic[0].held);
        assert(usb_hid_boot_release(&hid) == -EBUSY);
        close_class();
      }
}

static void mouse(void)
{
  for (unsigned int s = 1; s <= 3; s++)
    for (unsigned int topology = 0; topology < 3; topology++)
      {
        class_prepare(s, topology, 2u, false); bind_ok(2u);
        uint8_t report[8] = { 0xfdu, 127u, 129u, 1, 2, 3, 4, 5 };
        for (unsigned int length = 3; length <= 8u; length++)
          { receive(report, length); event(2, 0, 0, 5, 127, -127); empty(); }
        report[1] = 129u; report[2] = 127u;
        receive(report, 3); event(2, 0, 0, 5, -127, 127); empty();
        report[1] = 128u; report[2] = 1u;
        receive(report, 3); event(2, 0, 0, 5, 0, 1); empty();
        report[1] = 255u; report[2] = 128u;
        receive(report, 3); event(2, 0, 0, 5, -1, 0); empty();
        report[1] = report[2] = 128u;
        receive(report, 3); empty(); /* Out of range fields ignored. */
        memset(report, 0, 8);
        receive(report, 3); event(2, 0, 0, 0, 0, 0); empty();
        assert(usb_hid_boot_set_leds(&hid, 0) == -ENOTSUP);
        close_class();
      }
}

static void pressure(void)
{
  class_prepare(2, 0, 1, false); bind_ok(1);
  uint8_t report[8] = { 255, 0, 4, 5, 6, 7, 8, 9 };
  receive(report, 8); assert(hid.count == 14u);
  memset(report, 0, 8);
  for (unsigned int i = 2; i < 8; i++) { report[i] = i + 8u; }
  assert(usb_hid_boot_submit(&hid) == 0); send_report(report, 8, 1);
  uint8_t prior_keys[32]; memcpy(prior_keys, hid.keys, sizeof(prior_keys));
  assert(usb_hid_boot_poll(&hid) == -ENOSPC && hid.state == USB_HID_BOOT_REPORT);
  assert(hid.count == 14u && !memcmp(prior_keys, hid.keys, sizeof(prior_keys)));
  unsigned int bells = fake.doorbell_writes;
  assert(usb_hid_boot_poll(&hid) == -ENOSPC && fake.doorbell_writes == bells);
  assert(usb_hid_boot_submit(&hid) == -EBUSY);
  drain(); assert(usb_hid_boot_poll(&hid) == 0 && hid.count == 20u);
  assert(fake.doorbell_writes == bells); drain();
  report[0] = 255u;
  for (unsigned int i = 2; i < 8; i++) { report[i] = i + 18u; }
  receive(report, 8u); assert(hid.count == 20u);
  memset(report, 0, sizeof(report));
  assert(usb_hid_boot_submit(&hid) == 0); send_report(report, 8u, 1u);
  assert(usb_hid_boot_poll(&hid) == -ENOSPC && hid.state == USB_HID_BOOT_REPORT);
  assert(usb_hid_boot_cancel(&hid) == -ENOSPC);
  drain(); start_operation(1u);
  assert(usb_hid_boot_cancel(&hid) == 0);
  hm.operation = 0;
  assert(hid.count == 14u && hid.report_length == 0u); drain();
  close_class();
}

static void start_operation(unsigned int operation)
{
  hm.operation = operation; hm.commands = hm.recovery_controls = 0;
  hm.dequeued = false;
  struct xhci_bulk_endpoint_s *b = &interrupts[0].ring_state;
  memcpy(hm.old_ring, b->ring.cpu, b->ring.size); hm.old_data = b->retained_data;
}

static void recovery(void)
{
  for (unsigned int topology = 0; topology < 4u; topology++)
    for (unsigned int protocol = 1; protocol <= 2; protocol++)
      for (unsigned int stalled = 0; stalled < 2; stalled++)
        {
          class_prepare(1, topology, protocol, false); bind_ok(protocol);
          uint8_t report[8] = { 1, 1, 4 };
          if (protocol == 1) { report[1] = 0; }
          receive(report, protocol == 1 ? 8 : 3); drain();
          assert(usb_hid_boot_submit(&hid) == 0);
          if (stalled)
            { send_report(NULL, 0, 6u); assert(usb_hid_boot_poll(&hid) == -EPIPE); }
          start_operation(stalled ? 2u : 1u);
          assert((stalled ? usb_hid_boot_clear_stall(&hid) : usb_hid_boot_cancel(&hid)) == 0);
          hm.operation = 0;
          assert(hm.commands == 2 && hm.dequeued && hid.state == USB_HID_BOOT_READY);
          if (protocol == 1) { event(1, 4, 0, 0, 0, 0); event(1, 0xe0, 0, 0, 0, 0); }
          else { event(2, 0, 0, 0, 0, 0); }
          empty();
          memset(report, 0, 8); receive(report, protocol == 1 ? 8 : 3); empty();
          close_class();
        }
}

static void recovery_pressure(void)
{
  for (unsigned int stalled = 0; stalled < 2; stalled++)
    {
      class_prepare(1, 0, 1, false); bind_ok(1);
      uint8_t report[8] = { 255, 0, 4, 5, 6, 7, 8, 9 };
      receive(report, 8);
      report[0] = 0; receive(report, 8);
      report[0] = 255; receive(report, 8);
      assert(hid.count == 30u);
      assert(usb_hid_boot_submit(&hid) == 0);
      if (stalled)
        { send_report(NULL, 0, 6); assert(usb_hid_boot_poll(&hid) == -EPIPE); }
      unsigned int writes = fake.mmio_writes;
      struct usb_hid_boot_s before = hid;
      assert((stalled ? usb_hid_boot_clear_stall(&hid) : usb_hid_boot_cancel(&hid)) == -ENOSPC);
      assert(fake.mmio_writes == writes && !memcmp(&before, &hid, sizeof(hid)));
      drain(); start_operation(stalled ? 2 : 1);
      assert((stalled ? usb_hid_boot_clear_stall(&hid) : usb_hid_boot_cancel(&hid)) == 0);
      hm.operation = 0;
      assert(hid.count == 14u); drain(); close_class();
    }
}

static void led_requests(void)
{
  class_prepare(1, 0, 1, true); bind_ok(1);
  assert(usb_hid_boot_submit(&hid) == 0);
  hm.led_race = true; hm.set_leds = 31u;
  assert(usb_hid_boot_set_leds(&hid, 31u) == 0 && hid.leds == 31u);
  assert(hid.state == USB_HID_BOOT_WAITING && interrupts[0].completed &&
         interrupts[0].ring_state.retained_data.size == 8u);
  assert(usb_hid_boot_poll(&hid) == 0);
  event(1, 0xe1, 1, 0, 0, 0); event(1, 4, 1, 0, 0, 0); empty();
  close_class();
  for (unsigned int mode = 0; mode <= 5u; mode++)
    {
      class_prepare(1, 0, 1, true); bind_ok(1);
      assert(usb_hid_boot_submit(&hid) == 0);
      hm.led_race = true; hm.set_leds = 17u;
      hm.fail_at = hm.calls + 1u; hm.fail_mode = mode;
      int expected = mode == 0 ? -EPIPE :
                     mode == 1 || mode == 3 ? -ETIMEDOUT : -EIO;
      assert(usb_hid_boot_set_leds(&hid, 17u) == expected &&
             hid.state == USB_HID_BOOT_FAILED && hid.leds == 0);
      assert(interrupts[0].ring_state.retained_data.size == 8u);
      empty(); close_class(); control_faults++;
    }
}

static void stop_failure(void)
{
  for (unsigned int stalled = 0; stalled < 2; stalled++)
    for (unsigned int step = 0; step < (stalled ? 4u : 2u); step++)
      {
        struct xhci_device_s *device = class_prepare(1, 0, 1, false); bind_ok(1);
        const uint8_t report[8] = { 2u, 0, 4u };
        receive(report, 8u); drain();
        assert(usb_hid_boot_submit(&hid) == 0);
        if (stalled) { send_report(NULL, 0, 6u); assert(usb_hid_boot_poll(&hid) == -EPIPE); }
        start_operation(stalled ? 2u : 1u);
        if (step == 0) { fake.command_fail_type = stalled ? 14u : 15u; }
        else if (!stalled || step == 3) { fake.command_fail_type = 16u; }
        else { hm.fail_at = hm.calls + step; hm.fail_mode = 0; }
        int result = stalled ? usb_hid_boot_clear_stall(&hid) : usb_hid_boot_cancel(&hid);
        hm.operation = 0;
        assert(result == (stalled && (step == 1 || step == 2) ? -EPIPE : -EIO));
        assert(hid.state == USB_HID_BOOT_FAILED && hid.count == 0u &&
               hid.keys[0] == 16u && hid.keys[28] == 2u);
        assert(interrupts[0].ring_state.retained_data.size == 8u);
        struct usb_hid_boot_s saved = hid;
        fake.command_fail_type = 10u;
        assert(xhci_device_close(device) == -EIO);
        assert(usb_hid_boot_retire(&hid) == -EBUSY && !memcmp(&saved, &hid, sizeof(hid)));
        fake.halt_stuck = true; assert(xhci_stop(&xhci) == -ETIMEDOUT);
        assert(usb_hid_boot_retire(&hid) == -EBUSY && !memcmp(&saved, &hid, sizeof(hid)));
        fake.halt_stuck = false; assert(xhci_stop(&xhci) == 0);
        assert(usb_hid_boot_release(&hid) == 0);
        event(1, 4, 0, 0, 0, 0); event(1, 0xe1, 0, 0, 0, 0); empty();
        assert(usb_hid_boot_retire(&hid) == 0); transport_faults++;
      }
}

static void control_failure(void)
{
  for (unsigned int topology = 0; topology < 4u; topology++)
    for (unsigned int protocol = 1; protocol <= 2; protocol++)
      for (unsigned int point = 1; point <= (protocol == 1 ? 4u : 2u); point++)
        for (unsigned int mode = 0; mode < (point & 1u ? 5u : 7u); mode++)
          {
            struct xhci_device_s *device = class_prepare(1, topology, protocol, false);
            hm.fail_at = point; hm.fail_mode = mode;
            struct usb_hid_boot_workspace_s w = hid_workspace();
            struct usb_hid_boot_match_s match = { 9u, protocol };
            int expected = mode == 0 ? -EPIPE : mode == 1 || mode == 3 ? -ETIMEDOUT :
                           mode >= 5 ? -EPROTO : -EIO;
            assert(usb_hid_boot_bind(&hid, device, &interrupts[0], &w, config, config[2], &match) == expected);
            assert(hid.self == &hid && hid.state == USB_HID_BOOT_FAILED && hm.calls == point);
            unsigned int writes = fake.mmio_writes;
            assert(usb_hid_boot_submit(&hid) == -EUCLEAN);
            assert(usb_hid_boot_poll(&hid) == -EUCLEAN);
            assert(usb_hid_boot_clear_stall(&hid) == -EUCLEAN);
            assert(usb_hid_boot_cancel(&hid) == -EUCLEAN);
            assert(fake.mmio_writes == writes);
            struct usb_hid_boot_s saved = hid;
            fake.command_fail_type = 10u; fake.bad_completion = false;
            assert(xhci_device_close(device) == -EIO);
            assert(usb_hid_boot_retire(&hid) == -EBUSY && !memcmp(&hid, &saved, sizeof(hid)));
            fake.halt_stuck = true; assert(xhci_stop(&xhci) == -ETIMEDOUT);
            assert(usb_hid_boot_retire(&hid) == -EBUSY && !memcmp(&hid, &saved, sizeof(hid)));
            fake.halt_stuck = false; assert(xhci_stop(&xhci) == 0);
            assert(usb_hid_boot_retire(&hid) == 0);
            control_faults++;
          }
}

static void bad_reports(void)
{
  for (unsigned int protocol = 1; protocol <= 2; protocol++)
    for (unsigned int mode = 0; mode < (protocol == 1 ? 16u : 10u); mode++)
      {
        class_prepare(1, 0, protocol, false); bind_ok(protocol);
        uint8_t report[8] = { 2, 0, 4 };
        receive(report, protocol == 1 ? 8 : 3); drain();
        uint8_t keys[32]; memcpy(keys, hid.keys, sizeof(keys));
        assert(usb_hid_boot_submit(&hid) == 0);
        if (mode < (protocol == 1 ? 8u : 3u))
          { send_report(report, mode, 13u); }
        else if (protocol == 1 && mode == 8u)
          { report[2] = 0xe0u; send_report(report, 8u, 1u); }
        else
          {
            unsigned int fault = mode - (protocol == 1 ? 9u : 3u);
            unsigned int index = fake.event_producer;
            send_report(report, 8u, fault == 0 ? 19u : fault <= 4u ? 6u : 1u);
            if (fault == 1u) { event_ring[index].control |= 4u; }
            if (fault == 2u) { event_ring[index].parameter += 16u; }
            if (fault == 3u) { event_ring[index].control ^= 3u << 24; }
            if (fault == 4u) { event_ring[index].control ^= 4u << 16; }
            if (fault == 5u)
              {
                emit_event(event_ring[index].parameter, 32u, periodic[0].slot, periodic[0].id);
              }
            if (fault == 6u)
              { event_ring[index].control = (37u << 10) | (event_ring[index].control & 1u); }
          }
        int result = usb_hid_boot_poll(&hid);
        assert(result == (mode < (protocol == 1 ? 9u : 3u) ? -EPROTO : -EIO));
        assert(hid.state == USB_HID_BOOT_FAILED && !memcmp(keys, hid.keys, sizeof(keys)));
        empty(); close_class(); transport_faults++;
      }
}

static void preflight(void)
{
  struct xhci_device_s *device = class_prepare(1, 0, 1, false);
  struct usb_hid_boot_workspace_s good = hid_workspace();
  struct usb_hid_boot_match_s match = { 9u, 1u };
  for (unsigned int mode = 0; mode < 21u; mode++)
    {
      struct usb_hid_boot_workspace_s bad = good;
      struct xhci_interrupt_endpoint_s saved_endpoint = interrupts[0];
      unsigned int saved_configuration = device->configuration;
      unsigned int saved_version = config[20];
      unsigned int saved_interface = match.interface_number;
      if (mode == 0) { bad.report.size = 7; }
      if (mode == 1) { bad.scratch.size = 1; }
      if (mode == 2) { bad.report.cpu = bad.scratch.cpu; }
      if (mode == 3) { bad.report.bus = bad.scratch.bus; }
      if (mode == 4) { bad.report.cpu = &hid; }
      if (mode == 5) { bad.scratch.cpu = device; }
      if (mode == 6) { bad.report.cpu = &interrupts[0]; }
      if (mode == 7) { bad.report.cpu = &xhci; }
      if (mode == 8) { bad.report.bus = UINT64_MAX; }
      if (mode == 9) { bad.scratch.cpu = (void *)UINTPTR_MAX; }
      if (mode == 10) { bad.report.bus = 65535u; }
      if (mode == 11) { bad.report.cpu = interrupts[0].ring_state.ring.cpu; }
      if (mode == 12) { interrupts[0].interval++; }
      if (mode == 13) { interrupts[0].ring_state.max_packet++; }
      if (mode == 14) { interrupts[0].burst++; }
      if (mode == 15) { config[20] = 0x12u; }
      if (mode == 16) { device->configuration = 0; }
      if (mode == 17) { interrupts[0].pending = true; }
      if (mode == 18) { interrupts[0].class_owner = &good; }
      if (mode == 19) { match.interface_number = 257u; }
      if (mode == 20) { xhci.hccparams1 &= ~1u; }
      unsigned int writes = fake.mmio_writes;
      struct usb_hid_boot_s before = hid;
      assert(usb_hid_boot_bind(&hid, device, &interrupts[0], &bad, config, config[2], &match) ==
               (mode == 10 || mode == 15 || mode == 20 ? -ENOTSUP :
                mode >= 16 && mode <= 18 ? -ENODEV : -EINVAL));
      assert(fake.mmio_writes == writes && !memcmp(&hid, &before, sizeof(hid)));
      interrupts[0] = saved_endpoint; device->configuration = saved_configuration;
      config[20] = saved_version; match.interface_number = saved_interface;
      xhci.hccparams1 |= 1u;
      preflights++;
    }
  bind_ok(1);
  struct usb_hid_boot_s duplicate = { 0 };
  unsigned int writes = fake.mmio_writes;
  assert(usb_hid_boot_bind(&duplicate, device, &interrupts[0], &good,
                           config, config[2], &match) == -ENODEV);
  assert(!duplicate.self && fake.mmio_writes == writes);
  assert(interrupts[0].class_owner == &hid);
  preflights++;
  struct usb_hid_boot_s copy = hid;
  assert(usb_hid_boot_submit(&copy) == -ENODEV);
  assert(usb_hid_boot_submit(NULL) == -EINVAL);
  assert(usb_hid_boot_read(&hid, NULL) == -EINVAL);
  assert(usb_hid_boot_read(&hid, &hid.queue[0]) == -EINVAL);
  assert(usb_hid_boot_set_leds(&hid, 32) == -EINVAL);
  assert(usb_hid_boot_clear_stall(&hid) == -EUCLEAN);
  preflights += 6;
  close_class();
}

#ifndef USB_HID_BOOT_TEST_MAIN
#define USB_HID_BOOT_TEST_MAIN main
#endif
int USB_HID_BOOT_TEST_MAIN(void)
{
  keyboard(); mouse(); pressure(); recovery(); recovery_pressure();
  led_requests(); control_failure(); stop_failure(); bad_reports(); preflight();
  printf("USB HID boot/xHCI passed: %u sessions, %u reports, %u events, %u control faults, %u transport faults, %u preflights, %u close/removal cases\n",
           class_sessions, input_reports, input_events, control_faults,
           transport_faults, preflights, lifecycle_cases);
  return 0;
}
