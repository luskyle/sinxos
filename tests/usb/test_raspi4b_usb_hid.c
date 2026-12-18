/****************************************************************************
 * tests/usb/test_raspi4b_usb_hid.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Real BSP session/shared owner/config/class/xHCI; only hardware and OS
 * primitives are modeled. No production transport or class API is stubbed.
 ****************************************************************************/

#define USB_HID_BOOT_TEST_MAIN usb_hid_boot_base_tests_main
#include "test_usb_hid_boot.c"
#include "bsp/arm64/raspi4b/src/raspi4b_usb_hid.h"
#include "bsp/arm64/raspi4b/src/raspi4b_xhci_owner.h"
#include "owner_fixture.h"

static struct raspi4b_pcie_resources_s bh_resources;
static struct raspi4b_usb_hid_selector_s bh_selector;
static struct
{
  struct xhci_device_s *device;
  struct xhci_interrupt_endpoint_s *endpoint;
  struct xhci_trb_s *held;
  uint8_t identity[18];
  unsigned int controls;
  unsigned int request;
  unsigned int type;
  unsigned int value;
  unsigned int configured;
  unsigned int fail_at;
  unsigned int fail_mode;
  unsigned int protocol;
  unsigned int idle;
  unsigned int leds;
  unsigned int normal;
  bool recovering;
  bool led_race;
  const void *control_dma;
  const void *scratch_dma;
  const void *report_dma;
} bh;
static unsigned int bh_sessions;
static unsigned int bh_faults;
static unsigned int bh_preflights;
static unsigned int bh_events;

static void bh_send(const uint8_t *bytes, size_t length, unsigned int completion)
{
  assert(bh.held && length <= 8u);
  if (length)
    { memcpy((void *)(uintptr_t)(bh.held->parameter - FAKE_BUS_OFFSET), bytes, length); }
  unsigned int slot = bh.device->slot_id;
  unsigned int id = bh.endpoint->ring_state.id;
  unsigned int index = fake.event_producer;
  emit_event(fake_bus(bh.held), 32u, slot, id);
  event_ring[index].status = completion << 24 | (8u - length);
  if (completion == 6u)
    {
      fake.devices[slot].output[id * 8u] = 2u;
      fake.devices[slot].bulk[id].halted = true;
    }
  bh.held = NULL;
}

static void bh_context(unsigned int slot, unsigned int id, const uint32_t *ep)
{
  assert(raspi4b_xhci_owner_held() && slot == bh.device->slot_id && id == 3u);
  unsigned int exponent = bh.device->speed == 3u ? 9u : 6u;
  assert(ep[0] == exponent << 16 && ep[1] == (8u << 16 | 0x3eu) &&
         ep[4] == (8u << 16 | 8u));
  assert(bh.controls == 3u && !bh.device->configuration);
  bh.configured++;
  bh.endpoint = bh.device->bulk[id]->interrupt;
}

static bool bh_normal(unsigned int slot, unsigned int id, struct xhci_trb_s *trb)
{
  assert(raspi4b_xhci_owner_held() && slot == bh.device->slot_id && id == 3u);
  assert(!bh.held && bh.endpoint->pending && (trb->status & 0x1ffffu) == 8u);
  bh.report_dma = (void *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
  assert(bh.report_dma != bh.control_dma && bh.report_dma != bh.scratch_dma &&
         !((uintptr_t)bh.report_dma & 63u));
  fake.devices[slot].output[id * 8u] =
    (fake.devices[slot].output[id * 8u] & ~7u) | 1u;
  fake.devices[slot].bulk[id].stopped = false;
  bh.held = trb; bh.normal++;
  return true;
}

static bool bh_command(unsigned int type, unsigned int slot, unsigned int id,
                         const struct xhci_trb_s *trb, bool failed)
{
  assert(raspi4b_xhci_owner_held() && slot == bh.device->slot_id && id == 3u);
  if (failed) { return true; }
  struct xhci_bulk_endpoint_s *b = &bh.endpoint->ring_state;
  struct fake_bulk_s *hw = &fake.devices[slot].bulk[id];
  uint32_t *ep = &fake.devices[slot].output[id * 8u];
  if (type == 16u)
    {
      assert((ep[0] & 7u) == 3u && trb->parameter == (b->ring.bus | 1u));
      hw->consumer = 0; hw->cycle = 1u; bh.held = NULL;
      ep[2] = trb->parameter; ep[3] = trb->parameter >> 32;
    }
  else
    {
      assert(type == 14u || type == 15u);
      if (type == 15u)
        {
          uint64_t pointer = bh.endpoint->pending ? bh.endpoint->pending_trb :
                                            b->ring.bus + b->index * 16u;
          unsigned int index = fake.event_producer;
          emit_event(pointer, 32u, slot, id);
          event_ring[index].status = bh.endpoint->pending ? 26u << 24 | 8u : 27u << 24;
          ep[2] = pointer | b->cycle; ep[3] = pointer >> 32;
        }
      else { assert(hw->halted); hw->host_toggle = 0; bh.recovering = true; }
      ep[0] = (ep[0] & ~7u) | 3u; hw->stopped = true;
    }
  return true;
}

static void bh_setup(unsigned int slot, const struct xhci_trb_s *trb)
{
  assert(raspi4b_xhci_owner_held() && slot == bh.device->slot_id);
  uint64_t setup = trb->parameter;
  bh.type = setup & 255u; bh.request = setup >> 8 & 255u;
  bh.value = setup >> 16 & 65535u;
  unsigned int index = setup >> 32 & 65535u, length = setup >> 48;
  bh.controls++;
  if (bh.controls <= 3u)
    {
      assert(bh.type == 0x80u && bh.request == 6u && index == 0);
      assert(bh.value == (bh.controls == 1u ? 0x100u : 0x204u));
      assert(length == (bh.controls == 1u ? 18u : bh.controls == 2u ? 9u : config[2]));
    }
  else if (bh.controls == 4u)
    { assert(bh.type == 0 && bh.request == 9u && bh.value == 1u && !index && !length && bh.configured == 1u); }
  else if (bh.recovering)
    {
      assert(index == 0x81u && bh.value == 0);
      if (bh.type == 2u)
        {
          assert(bh.request == 1u && !length);
          fake.devices[slot].bulk[3].halted = false;
          fake.devices[slot].bulk[3].device_toggle = 0;
        }
      else { assert(bh.type == 0x82u && !bh.request && length == 2u); }
    }
  else
    {
      assert(index == 9u && bh.device->configuration == 1u);
      if (bh.request == 9u)
        {
          assert(bh.type == 0x21u && bh.value == 0x200u && length == 1u);
          if (bh.led_race)
            {
              const uint8_t keys[8] = { 2, 0, 4 };
              bh_send(keys, 8, 1);
            }
        }
      else
        {
          static const unsigned int requests[] = { 11, 3, 10, 2 };
          unsigned int n = bh.controls - 5u;
          assert(n < 4u && bh.request == requests[n] && bh.value == 0);
          assert(bh.type == (n & 1u ? 0xa1u : 0x21u) && length == (n & 1u));
          if (bh.request == 11u) { bh.protocol = 0; }
          if (bh.request == 10u) { bh.idle = 0; }
        }
    }
  /* Reentry during any start request must neither replace the session nor
   * retire the original object's DMA. Start has already retained EP0 here.
   */
  struct raspi4b_usb_hid_result_s nested;
  unsigned int writes = fake.mmio_writes;
  assert(raspi4b_usb_hid_start(bh.device, &bh_resources, &bh_selector, &nested) == -EBUSY);
  assert(raspi4b_usb_hid_retire() == -EBUSY && writes == fake.mmio_writes);
  if (bh.controls >= 5u)
    {
      struct usb_hid_boot_event_s event;
      assert(raspi4b_usb_hid_submit() == -EBUSY);
      assert(raspi4b_usb_hid_poll() == -EBUSY);
      assert(raspi4b_usb_hid_read(&event) == -EBUSY);
      assert(raspi4b_usb_hid_cancel() == -EBUSY);
      assert(raspi4b_usb_hid_clear_stall() == -EBUSY);
      assert(raspi4b_usb_hid_set_leds(0) == -EBUSY);
      assert(raspi4b_usb_hid_release() == -EBUSY);
      assert(writes == fake.mmio_writes);
    }
  if (bh.controls == bh.fail_at)
    {
      if (bh.fail_mode == 0) { fake.transfer_stall = true; }
      if (bh.fail_mode == 1) { fake.omit_control_status = true; }
      if (bh.fail_mode == 2) { fake.bad_completion = true; }
      if (bh.fail_mode == 3) { fake.short_transfer = true; }
    }
}

static bool bh_in(unsigned int slot, const struct xhci_trb_s *trb)
{
  assert(raspi4b_xhci_owner_held() && slot == bh.device->slot_id);
  uint8_t *bytes = (uint8_t *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
  if (bh.controls <= 3u)
    {
      if (bh.control_dma) { assert(bh.control_dma == bytes); }
      bh.control_dma = bytes;
    }
  else
    {
      if (bh.scratch_dma) { assert(bh.scratch_dma == bytes); }
      bh.scratch_dma = bytes;
      assert(bytes != bh.control_dma && bytes != bh.report_dma &&
             !((uintptr_t)bytes & 63u));
    }
  if (bh.controls == 1u)
    { assert(trb->status == 18u); memcpy(bytes, bh.identity, 18u); return true; }
  if (bh.controls <= 3u) { return false; }
  memset(bytes, 0, trb->status);
  if (!bh.recovering)
    {
      assert(trb->status == 1u);
      bytes[0] = bh.request == 3u ? bh.protocol : bh.idle;
      if (bh.controls == bh.fail_at && bh.fail_mode == 4u) { bytes[0] = 1u; }
    }
  return true;
}

static void bh_out(unsigned int slot, const struct xhci_trb_s *trb)
{
  assert(raspi4b_xhci_owner_held() && slot == bh.device->slot_id &&
         bh.request == 9u && trb->status == 1u);
  bh.leds = *(uint8_t *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
}

static void bh_start(unsigned int speed, unsigned int topology,
                       unsigned int protocol, bool output)
{
  assert(!raspi4b_usb_hid_retained());
  memset(&bh, 0, sizeof(bh));
  if (!topology)
    { start_bulk_root(speed); bh.device = &xhci.default_device; }
  else
    {
      open_root_hub(3u, topology == 2u, 4u, 2u);
      select_configuration(&xhci.default_device);
      bh.device = open_child(0u, &xhci.default_device, 3u, speed);
    }
  bh_selector = (struct raspi4b_usb_hid_selector_s)
    { 1, topology ? 3u : 0, 0x1234, 0x5678, 4, 9, protocol, 100 };
  bh_resources = (struct raspi4b_pcie_resources_s)
    { .dma_address = FAKE_BUS_OFFSET, .dma_size = UINT64_MAX - FAKE_BUS_OFFSET + 1u };
  uint8_t descriptor[] =
    { 18, 1, 0, 2, 0, 0, 0, bh.device->max_packet, 0x34, 0x12, 0x78, 0x56,
      0, 1, 0, 0, 0, 5 };
  memcpy(bh.identity, descriptor, sizeof(descriptor));
  uint8_t descriptors[] =
    { 9, 2, output ? 41 : 34, 0, 1, 1, 0, 0x80, 50,
      9, 4, 9, 0, output ? 2 : 1, 3, 1, protocol, 0,
      9, 0x21, 0x11, 1, 0, 1, 0x22, 63, 0,
      7, 5, 0x81, 3, 8, 0, 10, 7, 5, 1, 3, 1, 0, 10 };
  memcpy(config, descriptors, sizeof(config));
  fake.configuration = config; fake.configuration_length = config[2];
  fake.configuration_index = 4;
  fake.endpoint_context_hook = bh_context; fake.normal_trb_hook = bh_normal;
  fake.endpoint_command_hook = bh_command;
  fake.control_setup_hook = bh_setup; fake.control_in_hook = bh_in;
  fake.control_out_hook = bh_out;
  bh.protocol = 1; bh.idle = 75;
}

static int bh_open(struct raspi4b_usb_hid_result_s *r)
{
  int ret = raspi4b_usb_hid_start(bh.device, &bh_resources, &bh_selector, r);
  assert(r->error == ret);
  if (!ret)
    {
      assert(r->stage == 7u && r->configuration_value == 1u);
      assert(!bh.protocol && (bh_selector.protocol == 2u || !bh.idle));
      assert(bh.controls == (bh_selector.protocol == 1u ? 8u : 6u));
      assert(bh.normal == 0); /* Start never automatically submits input. */
    }
  return ret;
}

static unsigned int bh_drain(void)
{
  struct usb_hid_boot_event_s event;
  unsigned int n = 0;
  int ret;
  while ((ret = raspi4b_usb_hid_read(&event)) == 0) { n++; bh_events++; }
  assert(ret == -EAGAIN || ret == -ENODEV);
  return n;
}

static void bh_end(bool failed_close)
{
  if (raspi4b_usb_hid_retained() && bh.device->controller != NULL)
    {
      assert(raspi4b_usb_hid_retire() == -EBUSY);
      if (failed_close)
        {
          fake.command_fail_type = 10u;
          assert(xhci_device_close(bh.device) < 0);
          fake.halt_stuck = true;
          assert(xhci_stop(&xhci) == -ETIMEDOUT);
          assert(raspi4b_usb_hid_retire() == -EBUSY && raspi4b_usb_hid_retained());
          fake.halt_stuck = false;
        }
    }
  assert(xhci_stop(&xhci) == 0);
  bh_drain();
  int ret = raspi4b_usb_hid_release();
  assert(ret == 0 || ret == -ENODEV);
  bh_drain();
  assert(raspi4b_usb_hid_retire() == 0 && !raspi4b_usb_hid_retained());
  bh_sessions++;
}

static void bh_success(void)
{
  for (unsigned int speed = 1; speed <= 3u; speed++)
    for (unsigned int topology = 0; topology <= 2u; topology++)
      for (unsigned int protocol = 1; protocol <= 2u; protocol++)
        for (unsigned int output = 0; output < 2u; output++)
          {
            bh_start(speed, topology, protocol, output);
            struct raspi4b_usb_hid_result_s r;
            assert(bh_open(&r) == 0);
            assert(raspi4b_usb_hid_submit() == 0);
            /* NAK must not pin the shared controller mutex to one task.
             * Another legitimate owner can run commands and poll this
             * session, with input DMA still retained.
             */
            const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
            assert(owner->unlock(owner->context) == 0);
            struct usb_hid_boot_event_s untouched, saved;
            memset(&untouched, 0xa5, sizeof(untouched)); saved = untouched;
            assert(raspi4b_usb_hid_submit() == -EPERM);
            assert(raspi4b_usb_hid_poll() == -EPERM);
            assert(raspi4b_usb_hid_read(&untouched) == -EPERM &&
                   !memcmp(&untouched, &saved, sizeof(saved)));
            assert(raspi4b_usb_hid_cancel() == -EPERM);
            assert(raspi4b_usb_hid_clear_stall() == -EPERM);
            assert(raspi4b_usb_hid_set_leds(0) == -EPERM);
            assert(raspi4b_usb_hid_release() == -EPERM);
            assert(raspi4b_usb_hid_retire() == -EPERM);
            owner_fixture.task = 2;
            assert(owner->lock(owner->context) == 0 && xhci_noop(&xhci) == 0);
            assert(raspi4b_usb_hid_poll() == -EAGAIN);
            assert(owner->unlock(owner->context) == 0);
            owner_fixture.task = 1;
            assert(owner->lock(owner->context) == 0);
            unsigned int writes = fake.mmio_writes;
            assert(raspi4b_usb_hid_poll() == -EAGAIN && writes == fake.mmio_writes);
            if (protocol == 1u)
              {
                bh.led_race = true;
                assert(raspi4b_usb_hid_set_leds(3) == 0 && bh.leds == 3u);
              }
            else
              {
                const uint8_t mouse[] = { 1, 0xff, 2 };
                assert(raspi4b_usb_hid_set_leds(3) == -ENOTSUP);
                bh_send(mouse, 3, 13);
              }
            assert(raspi4b_usb_hid_poll() == 0 && bh.normal == 1u);
            assert(bh_drain() == (protocol == 1u ? 2u : 1u));
            assert(raspi4b_usb_hid_submit() == 0);
            assert(raspi4b_usb_hid_release() == -EBUSY);
            assert(raspi4b_usb_hid_cancel() == 0 && bh.normal == 2u);
            assert(bh_drain() == (protocol == 1u ? 2u : 1u));
            assert(raspi4b_usb_hid_submit() == 0);
            bh_send(NULL, 0, 6);
            assert(raspi4b_usb_hid_poll() == -EPIPE);
            assert(raspi4b_usb_hid_clear_stall() == 0 && bh.normal == 3u);
            bh.recovering = false;
            assert(raspi4b_usb_hid_submit() == 0);
            const uint8_t press[] = { 0, 0, 5, 0, 0, 0, 0, 0 };
            const uint8_t mouse[] = { 2, 0, 0 };
            bh_send(protocol == 1u ? press : mouse, protocol == 1u ? 8u : 3u,
                      protocol == 1u ? 1u : 13u);
            assert(raspi4b_usb_hid_poll() == 0);
            /* A successful slot close is still not permission to discard
             * queued presses or a held key/button.
             */
            assert(xhci_device_close(bh.device) == 0);
            assert(raspi4b_usb_hid_retire() == -EBUSY && bh_drain() == 1u);
            assert(raspi4b_usb_hid_retire() == -EBUSY);
            assert(raspi4b_usb_hid_release() == 0);
            assert(raspi4b_usb_hid_retire() == -EBUSY && bh_drain() == 1u);
            bh_end(false);
          }
}

static void bh_start_faults(void)
{
  for (unsigned int protocol = 1; protocol <= 2u; protocol++)
    for (unsigned int point = 1; point <= (protocol == 1u ? 8u : 6u); point++)
      for (unsigned int mode = 0; mode <= 4u; mode++)
        {
          if (mode == 3u && point != 1u && point != 2u && point != 3u &&
              point != 6u && point != 8u) { continue; }
          if (mode == 4u && point != 6u && point != 8u) { continue; }
          bh_start(2, 1, protocol, true);
          bh.fail_at = point; bh.fail_mode = mode;
          struct raspi4b_usb_hid_result_s r;
          assert(bh_open(&r) < 0 && bh.controls == point);
          assert(r.stage == (point == 1u ? 2u : point <= 3u ? 3u :
                              point == 4u ? 5u : 6u));
          assert(raspi4b_usb_hid_retained() && bh.normal == 0);
          unsigned int writes = fake.mmio_writes;
          assert(raspi4b_usb_hid_submit() < 0 && fake.mmio_writes == writes);
          bh_end(point & 1u); bh_faults++;
        }
}

static void bh_preflight(void)
{
  for (unsigned int mode = 0; mode < 25u; mode++)
    {
      bh_start(1, 0, 1, false);
      int expected = -EINVAL;
      if (mode == 0) { bh_selector.root_port = 0; }
      if (mode == 1) { bh_selector.root_port = 6; }
      if (mode == 2) { bh_selector.hub_port = 5; }
      if (mode == 3) { bh_selector.vendor = 0; }
      if (mode == 4) { bh_selector.vendor = 65536; }
      if (mode == 5) { bh_selector.product = 65536; }
      if (mode == 6) { bh_selector.configuration_index = 256; }
      if (mode == 7) { bh_selector.interface_number = 256; }
      if (mode == 8) { bh_selector.protocol = 0; }
      if (mode == 9) { bh_selector.protocol = 3; }
      if (mode == 10) { bh_selector.power_budget_ma = 501; }
      if (mode == 11) { bh_selector.root_port = 2; expected = -ENODEV; }
      if (mode == 12) { bh_selector.hub_port = 1; expected = -ENODEV; }
      if (mode == 13) { bh.device->speed = 4; expected = -ENOTSUP; }
      if (mode == 14) { bh.device->configuration = 1; expected = -EBUSY; }
      if (mode == 15) { bh_resources.dma_address++; }
      if (mode == 16) { bh_resources.dma_size = 1; expected = -ERANGE; }
      if (mode == 17) { bh_resources.dma_cpu_address = UINT64_MAX; }
      if (mode == 18) { bh.device->bulk[31] = &bulk_endpoints[0]; expected = -EBUSY; }
      if (mode == 19) { bh_resources.dma_size = 0; }
      if (mode == 20) { bh.device->slot_id = 0; expected = -ENODEV; }
      if (mode == 21) { bh.device->slot_id = 33; expected = -ENODEV; }
      if (mode == 22) { bh.device->controller = NULL; expected = -ENODEV; }
      if (mode == 23) { owner_fixture.irq = true; expected = -EPERM; }
      if (mode == 24) { owner_fixture.task = 2; expected = -EPERM; }
      struct raspi4b_usb_hid_result_s r;
      unsigned int writes = fake.mmio_writes, slot = 1u;
      assert(bh_open(&r) == expected && !bh.controls &&
             fake.mmio_writes == writes && !raspi4b_usb_hid_retained());
      owner_fixture.irq = false; owner_fixture.task = 1;
      bh.device->controller = &xhci; bh.device->slot_id = slot;
      bh.device->speed = 1; bh.device->configuration = 0; bh.device->bulk[31] = NULL;
      bh_end(false); bh_preflights++;
    }
}

static void bh_selection_faults(void)
{
  for (unsigned int mode = 0; mode < 13u; mode++)
    {
      bh_start(3, 0, 1, true);
      unsigned int expected_controls = mode <= 5u ? 1u : 3u;
      if (mode == 0) { bh.identity[0] = 17; }
      if (mode == 1) { bh.identity[1] = 2; }
      if (mode == 2) { bh.identity[7] = 8; }
      if (mode == 3) { bh.identity[8] ^= 1; }
      if (mode == 4) { bh.identity[10] ^= 1; }
      if (mode == 5) { bh.identity[17] = 4; }
      if (mode == 6) { bh_selector.power_budget_ma = 99; }
      if (mode == 7) { bh_selector.interface_number = 8; }
      if (mode == 8) { config[15] = 2; }
      if (mode == 9) { config[24] = 0x23; }
      if (mode == 10) { config[30] = 2; }
      if (mode == 11) { config[33] = 0; }
      if (mode == 12) { fake.command_fail_type = 12u; }
      struct raspi4b_usb_hid_result_s r;
      assert(bh_open(&r) < 0 && bh.controls == expected_controls &&
             bh.configured == (mode == 12u ? 1u : 0u) &&
             r.stage == (mode <= 5u ? 2u : mode == 12u ? 4u : 3u) &&
             raspi4b_usb_hid_retained());
      bh_end(false); bh_faults++;
    }
}

static void bh_admission(void)
{
  struct usb_hid_boot_event_s e, before;
  memset(&e, 0xa5, sizeof(e)); before = e;
  for (unsigned int mode = 0; mode < 3u; mode++)
    {
      if (mode == 1u) { owner_fixture.irq = true; }
      if (mode == 2u) { owner_fixture.task = 2; }
      int expected = mode ? -EPERM : -ENODEV;
      assert(raspi4b_usb_hid_submit() == expected);
      assert(raspi4b_usb_hid_poll() == expected);
      assert(raspi4b_usb_hid_read(&e) == expected && !memcmp(&e, &before, sizeof(e)));
      assert(raspi4b_usb_hid_cancel() == expected);
      assert(raspi4b_usb_hid_clear_stall() == expected);
      assert(raspi4b_usb_hid_set_leds(0) == expected);
      assert(raspi4b_usb_hid_release() == expected);
      assert(raspi4b_usb_hid_retire() == (mode ? -EPERM : 0));
      owner_fixture.irq = false; owner_fixture.task = 1;
    }
  assert(raspi4b_usb_hid_validate_selector(NULL) == -EINVAL);
}

static void bh_transport_faults(void)
{
  for (unsigned int mode = 0; mode < 4u; mode++)
    {
      bh_start(1, 2, 1, false);
      struct raspi4b_usb_hid_result_s r;
      assert(bh_open(&r) == 0 && raspi4b_usb_hid_submit() == 0);
      if (mode == 0)
        {
          const uint8_t malformed[3] = { 0 };
          bh_send(malformed, 3, 13);
          assert(raspi4b_usb_hid_poll() == -EPROTO);
        }
      if (mode == 1)
        {
          fake.command_fail_type = 15u;
          assert(raspi4b_usb_hid_cancel() < 0);
        }
      if (mode == 2)
        {
          bh_send(NULL, 0, 6);
          assert(raspi4b_usb_hid_poll() == -EPIPE);
          fake.command_fail_type = 14u;
          assert(raspi4b_usb_hid_clear_stall() < 0);
        }
      if (mode == 3)
        {
          bh.fail_at = bh.controls + 1u; bh.fail_mode = 1;
          assert(raspi4b_usb_hid_set_leds(4) < 0);
        }
      unsigned int writes = fake.mmio_writes;
      assert(raspi4b_usb_hid_submit() < 0 && writes == fake.mmio_writes &&
             raspi4b_usb_hid_retained() && bh.normal == 1u);
      bh_end(true); bh_faults++;
    }
}

#ifndef RASPI4B_HID_TEST_MAIN
#define RASPI4B_HID_TEST_MAIN main
#endif
int RASPI4B_HID_TEST_MAIN(void)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  assert(owner->lock(owner->context) == 0);
  bh_admission(); bh_preflight(); bh_selection_faults(); bh_start_faults();
  bh_success(); bh_transport_faults(); bh_admission();
  assert(owner->unlock(owner->context) == 0);
  printf("Pi 4B actual HID session/owner/config/class/xHCI passed: %u sessions, %u start/selection/transport faults, %u preflights, %u drained events; private DMA, explicit target/power, no replay and drain/release/retire verified.\n",
           bh_sessions, bh_faults, bh_preflights, bh_events);
  return 0;
}
