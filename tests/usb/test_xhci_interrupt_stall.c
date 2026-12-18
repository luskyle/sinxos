/****************************************************************************
 * tests/usb/test_xhci_interrupt_stall.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define XHCI_INTERRUPT_NO_MAIN
#include "test_xhci_interrupt.c"

enum stall_fault
{
  FAIL, TIMEOUT, POINTER, SLOT, STATE, LOW, HIGH, DCS, RESERVED, DUPLICATE,
  HOST_EVENT, SHORT_STATUS, SHORT_STATUS_ONE, HALT_STATUS, RESERVED_STATUS, EP0_ED
};

static struct stall_model_s
{
  struct xhci_interrupt_endpoint_s *endpoint;
  struct xhci_dma_buffer_s retained;
  struct xhci_trb_s ring_before[XHCI_DEFAULT_EP0_TRBS];
  struct xhci_trb_s *old_td;
  unsigned int stage;
  unsigned int fault_stage;
  enum stall_fault fault;
  bool active;
  bool dequeued;
} stall_model;
static unsigned int recovered_sessions;
static unsigned int repeat_recoveries;
static unsigned int failed_recoveries;
static unsigned int rejected_recoveries;
static unsigned int fresh_tds;

static struct xhci_dma_buffer_s stall_scratch(void)
{
  return (struct xhci_dma_buffer_s){ scratch, fake_bus(scratch), sizeof(scratch) };
}

static void retained(void)
{
  if (!stall_model.active) { return; }
  struct xhci_bulk_endpoint_s *b = &stall_model.endpoint->ring_state;
  assert(b->recovering && b->recovery_failed && !b->running);
  assert(!memcmp(&b->retained_data, &stall_model.retained, sizeof(b->retained_data)));
  if (!stall_model.dequeued)
    { assert(!memcmp(b->ring.cpu, stall_model.ring_before, b->ring.size)); }
}

static void stall_flush(void *arg, const void *address, size_t length)
{
  retained();
  if (stall_model.active)
    {
      struct xhci_bulk_endpoint_s *b = &stall_model.endpoint->ring_state;
      if (address == b->ring.cpu && length == b->ring.size)
        {
          uint32_t *ep = fake.devices[b->device->slot_id].output + b->id * 8u;
          assert(stall_model.dequeued && stall_model.stage == 4u);
          assert((ep[0] & 7u) == 3u &&
                 ((uint64_t)ep[2] | (uint64_t)ep[3] << 32) == (b->ring.bus | 1u));
        }
    }
  fake_flush(arg, address, length);
}

static void stall_invalidate(void *arg, const void *address, size_t length)
{
  retained();
  fake_invalidate(arg, address, length);
}

static bool fault_here(void)
{
  return stall_model.fault_stage == stall_model.stage;
}

static void reentry(void)
{
  struct xhci_interrupt_endpoint_s *e = stall_model.endpoint;
  struct xhci_dma_buffer_s s = stall_scratch();
  size_t done = 77u;
  unsigned int writes = fake.mmio_writes;
  assert(xhci_interrupt_clear_stall(e, &s) == -EBUSY);
  assert(xhci_interrupt_poll(e, &done) == -EBUSY && done == 0);
  assert(xhci_interrupt_cancel(e) == -EBUSY);
  assert(xhci_interrupt_submit(e, NULL, 0) == -ENODEV);
  assert(fake.mmio_writes == writes);
}

static void unexpected_event(void)
{
  struct xhci_bulk_endpoint_s *b = &stall_model.endpoint->ring_state;
  unsigned int index = fake.event_producer;
  emit_event(fake_bus(stall_model.old_td),
               stall_model.fault == HOST_EVENT ? 37u : 32u,
               b->device->slot_id, b->id);
  event_ring[index].status = 6u << 24;
}

static bool stall_command(unsigned int type, unsigned int slot, unsigned int id,
                            const struct xhci_trb_s *trb, bool failed)
{
  if (!stall_model.active) { return false; }
  struct xhci_bulk_endpoint_s *b = &stall_model.endpoint->ring_state;
  assert(slot == b->device->slot_id && id == b->id);
  assert(trb->status == 0 && !(trb->control & ((1u << 9) | (1u << 23))));
  assert(type == 14u || type == 16u); /* No Stop, Drop/Add or bandwidth change. */
  retained(); reentry();
  uint32_t *ep = fake.devices[slot].output + id * 8u;
  struct fake_bulk_s *hw = &fake.devices[slot].bulk[id];
  if (type == 14u)
    {
      assert(stall_model.stage++ == 0 && (ep[0] & 7u) == 2u);
      assert(trb->parameter == 0 && hw->halted);
      fake.reset_endpoint_commands++;
      if (!failed)
        {
          ep[0] = (ep[0] & ~7u) | 3u;
          hw->host_toggle = 0;
          hw->stopped = true;
          /* Reset preserves the old cached TD/offset until Set Dequeue. */
          assert(stall_model.old_td && !stall_model.dequeued);
        }
      if (!fault_here() && periodic[1].held) { report(1u, 1u, 0); }
    }
  else
    {
      assert(stall_model.stage++ == 3u && (ep[0] & 7u) == 3u);
      assert(trb->parameter == (b->ring.bus | 1u) && !hw->halted);
      assert(hw->host_toggle == 0 && hw->device_toggle == 0);
      if (!failed)
        {
          hw->consumer = 0; hw->cycle = 1u;
          ep[2] = trb->parameter; ep[3] = trb->parameter >> 32;
          stall_model.dequeued = true;
        }
    }
  if (fault_here())
    switch (stall_model.fault)
      {
        case FAIL: assert(failed); break;
        case TIMEOUT: fake.command_omit_type = type; break;
        case POINTER: fake.bad_completion = true; break;
        case SLOT: fake.wrong_command_slot = true; break;
        case STATE: ep[0] = (ep[0] & ~7u) | 1u; break;
        case LOW: ep[2] ^= 16u; break;
        case HIGH: ep[3] ^= 1u; break;
        case DCS: ep[2] ^= 1u; break;
        case RESERVED: ep[2] ^= 2u; break;
        case DUPLICATE: case HOST_EVENT: unexpected_event(); break;
        default: assert(0);
      }
  return true;
}

static void stall_setup(unsigned int slot, const struct xhci_trb_s *trb)
{
  if (!stall_model.active) { return; }
  struct xhci_bulk_endpoint_s *b = &stall_model.endpoint->ring_state;
  struct fake_bulk_s *hw = &fake.devices[slot].bulk[b->id];
  retained(); reentry();
  assert(slot == b->device->slot_id);
  assert((fake.devices[slot].output[b->id * 8u] & 7u) == 3u);
  uint64_t expected = stall_model.stage == 1u ?
    (2ull | (1ull << 8) | ((uint64_t)b->address << 32)) :
    (0x82ull | ((uint64_t)b->address << 32) | (2ull << 48));
  assert((stall_model.stage == 1u || stall_model.stage == 2u) &&
         trb->parameter == expected);
  stall_model.stage++;
  if (stall_model.stage == 2u)
    {
      fake.clear_halt_requests++;
      if (!fault_here() || (stall_model.fault != FAIL &&
          stall_model.fault != TIMEOUT))
        { hw->device_toggle = 0; hw->halted = false; }
    }
  else { fake.endpoint_status_requests++; }
  if (fault_here())
    switch (stall_model.fault)
      {
        case FAIL: fake.transfer_stall = true; break;
        case TIMEOUT: fake.omit_control_status = true; break;
        case POINTER: fake.bad_completion = true; break;
        case SLOT: fake.data_slot_override = slot + 1u; break;
        case EP0_ED: fake.control_event_data = true; break;
        case DUPLICATE: case HOST_EVENT: unexpected_event(); break;
        case SHORT_STATUS: fake.short_transfer = true; break;
        case SHORT_STATUS_ONE: case HALT_STATUS: case RESERVED_STATUS: break;
        default: assert(0);
      }
  if (!fault_here() && periodic[2].held) { report(2u, 1u, 0); }
}

static bool stall_status(unsigned int slot, const struct xhci_trb_s *trb)
{
  if (!stall_model.active) { return false; }
  assert(slot == stall_model.endpoint->ring_state.device->slot_id &&
         stall_model.stage == 3u && trb->status == 2u);
  uint8_t *bytes = (uint8_t *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
  bytes[0] = fault_here() && stall_model.fault == HALT_STATUS ? 1u : 0;
  bytes[1] = fault_here() && stall_model.fault == RESERVED_STATUS ? 1u : 0;
  if (fault_here() && stall_model.fault == SHORT_STATUS_ONE)
    {
      unsigned int index = fake.event_producer;
      emit_event(fake_bus(trb), 32u, slot, 1u);
      event_ring[index].status = (13u << 24) | 1u;
    }
  return true;
}

static struct xhci_interrupt_endpoint_s *prepare_stall(unsigned int speed,
          unsigned int topology, unsigned int address, unsigned int packet,
          unsigned int transactions, unsigned int prefix, unsigned int rounds,
          bool cached, bool zero)
{
  stall_model.active = false;
  struct xhci_device_s *device = prepare(speed, topology);
  unsigned int actual_speed = topology == 3u ? 2u : speed;
  assert(open_periodic(0, device, address, packet,
           actual_speed == 3u ? 1u : 10u, actual_speed == 3u ? 0u : 6u,
           transactions) == 0);
  assert(open_periodic(1, device, address & 128u ? 1u : 0x8fu, packet,
           actual_speed == 3u ? 1u : 10u, actual_speed == 3u ? 0u : 6u,
           transactions) == 0);
  select_configuration(device);
  struct xhci_device_workspace_s w;
  init_device_workspace(7u, &w);
  assert(xhci_device_open(&xhci, &devices[7], &w, 2u, 1u, 8u) == 0);
  assert(open_periodic(2, &devices[7], 0x82u, 8u, 10u, 6u, 1u) == 0);
  select_configuration(&devices[7]);
  for (unsigned int n = 0; n < rounds; n++)
    { submit(0, 0, packet); report(0, 1u, 0); poll_ok(0, 0, packet); }
  submit(0, 0, zero ? 0 : packet * 3u);
  struct xhci_interrupt_endpoint_s *e = &interrupts[0];
  struct xhci_bulk_endpoint_s *b = &e->ring_state;
  struct fake_bulk_s *hw = &fake.devices[device->slot_id].bulk[b->id];
  struct xhci_trb_s *old_td = periodic[0].held;
  if (prefix && !zero)
    {
      unsigned int length = old_td->status & 0x1ffffu;
      assert(prefix <= length);
      if (address & 128u)
        for (unsigned int i = 0; i < prefix; i++)
          { bulk_payload[0][i] = (uint8_t)(device->slot_id ^ b->id ^ i); }
    }
  /* An odd acknowledged prefix leaves DATA1 on each peer. The endpoint
   * then stalls; a real USB2 interrupt TT has no bulk/control TT buffer. */
  hw->host_toggle = hw->device_toggle = prefix ? 1u : 0;
  hw->halted = true;
  uint32_t *ep = fake.devices[device->slot_id].output + b->id * 8u;
  ep[0] = (ep[0] & ~7u) | 2u;
  ep[2] = fake_bus(old_td) | hw->cycle; ep[3] = fake_bus(old_td) >> 32;
  report(0, 6u, 0xffffffu); /* STALL's length is not a publishable prefix. */
  size_t done = 99u;
  if (cached)
    {
      assert(xhci_noop(&xhci) == 0);
      assert(e->pending && e->completed && e->completion_error == -EPIPE);
    }
  else { assert(xhci_interrupt_poll(e, &done) == -EPIPE && !done && !e->pending); }
  submit(1, 1, packet);
  submit(2, 1, 0); /* Zero length has no alias with sibling's held data. */
  stall_model = (struct stall_model_s){ .endpoint = e, .retained = b->retained_data,
                                      .old_td = old_td };
  memcpy(stall_model.ring_before, b->ring.cpu, b->ring.size);
  fake.endpoint_command_hook = stall_command;
  fake.control_setup_hook = stall_setup;
  fake.control_in_hook = stall_status;
  xhci.io.flush_dcache = stall_flush;
  xhci.io.invalidate_dcache = stall_invalidate;
  return e;
}

static void success(unsigned int speed, unsigned int topology,
                      unsigned int address, unsigned int packet,
                      unsigned int transactions, unsigned int prefix,
                      unsigned int rounds, bool cached, bool zero)
{
  struct xhci_interrupt_endpoint_s *e = prepare_stall(speed, topology, address,
                          packet, transactions, prefix, rounds, cached, zero);
  struct xhci_bulk_endpoint_s *b = &e->ring_state;
  struct xhci_device_s *device = b->device;
  struct xhci_dma_buffer_s s = stall_scratch();
  uint32_t before[XHCI_DEVICE_CONTEXT_SIZE / 4u];
  memcpy(before, device->workspace.device_context.cpu, sizeof(before));
  unsigned int invalidates = fake.payload_invalidates;
  unsigned int bells = fake.doorbell_writes;
  stall_model.active = true;
  assert(xhci_interrupt_clear_stall(e, &s) == 0);
  stall_model.active = false;
  assert(stall_model.stage == 4u && stall_model.dequeued);
  assert(b->running && !b->recovering && !b->recovery_failed && e->stopped);
  assert(b->device == device && device->configuration == 1u &&
         !b->retained_data.size && b->index == 0 && b->cycle == 1u);
  assert(!e->pending && !e->completed && !e->completion_error && !e->pending_trb);
  assert(fake.payload_invalidates == invalidates + (!zero && (address & 128u) ? 1u : 0));
  assert(fake.doorbell_writes == bells + 4u); /* Two commands, two EP0; no report replay. */
  assert(fake.reset_endpoint_commands == 1u && !fake.stop_endpoint_commands &&
         !fake.drop_endpoint_commands && !fake.readd_endpoint_commands &&
         !fake.clear_tt_requests && fake.clear_halt_requests == 1u &&
         fake.endpoint_status_requests == 1u);
  uint32_t *after = device->workspace.device_context.cpu;
  for (unsigned int i = 0; i < sizeof(before) / sizeof(before[0]); i++)
    if (i != b->id * 8u && i != b->id * 8u + 2u && i != b->id * 8u + 3u &&
        (i < 8u || i >= 16u))
      { assert(before[i] == after[i]); }
  poll_ok(1, 1, packet);
  poll_ok(2, 1, 0);
  assert(xhci_interrupt_clear_stall(e, &s) == -EINVAL);
  for (unsigned int n = 0; n < 65u; n++)
    {
      unsigned int length = n % 3u == 0 ? 0 : packet;
      submit(0, 0, length);
      struct fake_bulk_s *hw = &fake.devices[device->slot_id].bulk[b->id];
      assert(hw->host_toggle == hw->device_toggle);
      hw->host_toggle ^= 1u; hw->device_toggle ^= 1u;
      report(0, 1u, 0); poll_ok(0, 0, length); fresh_tds++;
    }
  /* A second STALL after reuse must establish new evidence, reset DATA1
   * again and discard the newly failed TD, not reuse the previous event.
   */
  submit(0, 0, packet);
  struct xhci_trb_s *old_td = periodic[0].held;
  struct fake_bulk_s *hw = &fake.devices[device->slot_id].bulk[b->id];
  hw->host_toggle = hw->device_toggle = 1u;
  hw->halted = true;
  after[b->id * 8u] = (after[b->id * 8u] & ~7u) | 2u;
  after[b->id * 8u + 2u] = fake_bus(old_td) | hw->cycle;
  after[b->id * 8u + 3u] = fake_bus(old_td) >> 32;
  report(0, 6u, 0xffffffu);
  size_t done = 77u;
  assert(xhci_interrupt_poll(e, &done) == -EPIPE && !done);
  stall_model = (struct stall_model_s){ .endpoint = e,
                       .retained = b->retained_data, .old_td = old_td };
  memcpy(stall_model.ring_before, b->ring.cpu, b->ring.size);
  stall_model.active = true;
  assert(xhci_interrupt_clear_stall(e, &s) == 0);
  stall_model.active = false;
  assert(stall_model.dequeued && e->stopped && !b->retained_data.size);
  submit(0, 0, packet);
  report(0, 1u, 0); poll_ok(0, 0, packet); fresh_tds++;
  repeat_recoveries++;
  retire(device);
  recovered_sessions++;
}

static void failure(unsigned int topology, unsigned int stage,
                      enum stall_fault fault, unsigned int variant)
{
  struct xhci_interrupt_endpoint_s *e = prepare_stall(1u, topology,
                    variant & 1u ? 1u : 0x81u, 8u, 1u, 8u, 32u,
                    (variant & 2u) != 0, variant == 3u);
  struct xhci_bulk_endpoint_s *b = &e->ring_state;
  struct xhci_device_s *device = b->device;
  struct xhci_dma_buffer_s s = stall_scratch();
  stall_model.fault_stage = stage; stall_model.fault = fault;
  if (fault == FAIL && (stage == 1u || stage == 4u))
    { fake.command_fail_type = stage == 1u ? 14u : 16u; }
  unsigned int invalidates = fake.payload_invalidates;
  struct xhci_dma_buffer_s sibling_lease = interrupts[1].ring_state.retained_data;
  stall_model.active = true;
  int result = xhci_interrupt_clear_stall(e, &s);
  stall_model.active = false;
  int expected = fault == TIMEOUT || (fault == SLOT && (stage == 2u || stage == 3u)) ? -ETIMEDOUT :
                 fault == FAIL && (stage == 2u || stage == 3u) ? -EPIPE :
                 fault == SHORT_STATUS || fault == SHORT_STATUS_ONE ? -EPROTO : -EIO;
  if (result != expected || stall_model.stage != stage)
    { fprintf(stderr, "topology=%u stage=%u fault=%u result=%d expected=%d reached=%u\n",
                topology, stage, fault, result, expected, stall_model.stage); }
  assert(result == expected && stall_model.stage == stage);
  assert(b->device == device && !b->running && b->recovery_failed && !b->recovering);
  assert(!memcmp(&b->retained_data, &stall_model.retained, sizeof(b->retained_data)));
  assert(!memcmp(b->ring.cpu, stall_model.ring_before, b->ring.size));
  assert(fake.payload_invalidates == invalidates);
  assert(!memcmp(&interrupts[1].ring_state.retained_data, &sibling_lease,
                 sizeof(sibling_lease)));
  if (stage == 3u && (fault == FAIL || fault == TIMEOUT || fault == POINTER ||
                     fault == SLOT || fault == EP0_ED))
    { assert(device->retained_data.cpu == s.cpu && device->retained_data.size == 2u); }
  struct xhci_interrupt_endpoint_s saved = *e;
  unsigned int writes = fake.mmio_writes;
  assert(xhci_interrupt_clear_stall(e, &s) == (xhci.command_fault ? -EIO : -EUCLEAN));
  size_t done = 99u;
  assert(xhci_interrupt_poll(e, &done) < 0 && !done);
  assert(xhci_interrupt_cancel(e) < 0);
  assert(xhci_interrupt_submit(e, NULL, 0) < 0);
  assert(!memcmp(&saved, e, sizeof(saved)) && fake.mmio_writes == writes);
  fake.bad_completion = fake.wrong_command_slot = false;
  fake.command_omit_type = 0;
  fake.command_fail_type = 10u;
  assert(xhci_device_close(device) == -EIO);
  assert(!memcmp(&saved, e, sizeof(saved)));
  fake.halt_stuck = true;
  assert(xhci_stop(&xhci) == -ETIMEDOUT);
  assert(!memcmp(&saved, e, sizeof(saved)));
  fake.halt_stuck = false;
  assert(xhci_stop(&xhci) == 0 && !e->ring_state.device && !e->pending);
  failed_recoveries++;
}

static void rejections_before_io(void)
{
  struct xhci_interrupt_endpoint_s *e = prepare_stall(1, 0, 0x81u, 8, 1,
                                                     0, 0, false, false);
  struct xhci_dma_buffer_s s = stall_scratch();
  struct xhci_interrupt_endpoint_s saved = *e;
  unsigned int writes = fake.mmio_writes;
  assert(xhci_interrupt_clear_stall(NULL, &s) == -EINVAL);
  assert(xhci_interrupt_clear_stall(e, NULL) == -EINVAL);
  struct xhci_interrupt_endpoint_s copy = *e;
  assert(xhci_interrupt_clear_stall(&copy, &s) == -ENODEV);
  rejected_recoveries += 3;
  for (unsigned int i = 0; i < 10u; i++)
    {
      struct xhci_dma_buffer_s bad = s;
      if (i == 0) { bad.size = 1; }
      if (i == 1) { bad.cpu = NULL; }
      if (i == 2) { bad.cpu = e->ring_state.retained_data.cpu; }
      if (i == 3) { bad.bus = e->ring_state.retained_data.bus; }
      if (i == 4) { bad.cpu = e->ring_state.ring.cpu; }
      if (i == 5) { bad.bus = e->ring_state.ring.bus; }
      if (i == 6) { bad.cpu = (void *)UINTPTR_MAX; }
      if (i == 7) { bad.bus = UINT64_MAX; }
      if (i == 8) { bad.bus = 65535u; }
      if (i == 9) { xhci.hccparams1 &= ~1u; }
      assert(xhci_interrupt_clear_stall(e, &bad) == (i >= 8u ? -ENOTSUP : -EINVAL));
      xhci.hccparams1 |= 1u;
      assert(fake.mmio_writes == writes && !memcmp(&saved, e, sizeof(saved)));
      rejected_recoveries++;
    }
  for (unsigned int i = 0; i < 13u; i++)
    {
      *e = saved;
      if (i == 0) { e->completion.parameter += 16u; }
      if (i == 1) { e->completion.control |= 4u; }
      if (i == 2) { e->completion.slot_id++; }
      if (i == 3) { e->completion.endpoint_id++; }
      if (i == 4) { e->completion.type = 33u; }
      if (i == 5) { e->completion.completion_code = 19u; }
      if (i == 6) { e->completion_error = -EIO; }
      if (i == 7) { e->ring_state.running = true; }
      if (i == 8) { e->stopped = true; }
      if (i == 9) { e->ring_state.index = 0; }
      if (i == 10) { e->ring_state.recovery_failed = true; }
      if (i == 11) { e->ring_state.recovering = true; }
      if (i == 12) { e->stopping = true; }
      struct xhci_interrupt_endpoint_s invalid = *e;
      assert(xhci_interrupt_clear_stall(e, &s) ==
               (i == 10 ? -EUCLEAN : i == 11 ? -EBUSY : -EINVAL));
      assert(fake.mmio_writes == writes && !memcmp(&invalid, e, sizeof(invalid)));
      rejected_recoveries++;
    }
  *e = saved;
  assert(xhci_stop(&xhci) == 0);
}

int main(void)
{
  static const unsigned int rounds[] = { 0, 1, 29, 30, 31, 32, 60, 61, 62 };
  for (unsigned int topology = 0; topology < 4u; topology++)
    for (unsigned int direction = 0; direction < 2u; direction++)
      for (unsigned int n = 0; n < sizeof(rounds) / sizeof(rounds[0]); n++)
        success(topology == 3u ? 1u : 2u, topology,
                   direction ? 1u : 0x8fu, 8u, 1u, n & 1u ? 8u : 0,
                   rounds[n], n & 1u, n % 3u == 0);
  for (unsigned int speed = 1; speed <= 3u; speed += 2u)
    for (unsigned int topology = 0; topology < 3u; topology++)
      for (unsigned int direction = 0; direction < 2u; direction++)
        success(speed, topology, direction ? 1u : 0x81u, speed == 3u ? 1024u : 64u,
                   speed == 3u ? 3u : 1u, 7u, 31u, true, false);
  for (unsigned int topology = 0; topology < 4u; topology++)
    for (unsigned int stage = 1; stage <= 4u; stage++)
      for (enum stall_fault fault = FAIL; fault <= EP0_ED; fault++)
        {
          bool command = stage == 1u || stage == 4u;
          if (command && fault > HOST_EVENT) { continue; }
          if (stage == 1u && fault >= LOW && fault <= RESERVED) { continue; }
          if (!command && fault >= STATE && fault <= RESERVED) { continue; }
          if (stage == 2u && fault >= SHORT_STATUS && fault <= RESERVED_STATUS) { continue; }
          for (unsigned int variant = 0; variant < 4u; variant++)
            { failure(topology, stage, fault, variant); }
        }
  rejections_before_io();
  printf("xHCI interrupt STALL: %u sessions + %u repeat recoveries, %u fresh TDs, %u stage faults, %u preflight rejections passed\n",
           recovered_sessions, repeat_recoveries, fresh_tds, failed_recoveries,
           rejected_recoveries);
  return 0;
}
