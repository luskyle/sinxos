/****************************************************************************
 * tests/usb/test_xhci_interrupt_cancel.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define XHCI_INTERRUPT_NO_MAIN
#include "test_xhci_interrupt.c"

enum stop_mode
{
  STOP_NAK, STOP_PARTIAL, STOP_SHORT, STOP_RACE, STOP_RACE_NEXT, STOP_CACHED,
  STOP_IDLE, STOP_LAST, STOP_LINK, STOP_AFTER_LINK, STOP_NOT_STARTED,
  STOP_ZERO
};

enum cancel_fault
{
  NO_FAULT, STOP_FAIL, STOP_TIMEOUT, STOP_COMMAND_POINTER, STOP_COMMAND_SLOT,
  STOP_STATE, STOP_LOW, STOP_HIGH, STOP_DCS, STOP_RESERVED,
  FSE_POINTER, FSE_BOTH_POINTER, FSE_ED, FSE_SLOT,
  FSE_DCI, FSE_LENGTH, FSE_DUPLICATE, FSE_MISSING, FSE_ORDER, HOST_EVENT,
  SET_FAIL, SET_TIMEOUT, SET_COMMAND_POINTER, SET_COMMAND_SLOT, SET_STATE,
  SET_LOW, SET_HIGH, SET_DCS, SET_RESERVED, SET_DUPLICATE, FAULT_COUNT
};

static struct
{
  struct xhci_interrupt_endpoint_s *endpoint;
  unsigned int row;
  enum stop_mode mode;
  enum cancel_fault fault;
  struct xhci_trb_s ring_before[XHCI_DEFAULT_EP0_TRBS];
  struct xhci_dma_buffer_s retained;
  bool dequeued;
  bool active;
  unsigned int stops;
  unsigned int dequeues;
  unsigned int prefix;
} cancel_model;
static unsigned int cancelled_sessions;
static unsigned int failed_sessions;
static unsigned int resumed_tds;
static unsigned int test_packet = 8u;
static unsigned int test_transactions = 1u;

static void check_old_lease(void)
{
  if (!cancel_model.active) { return; }
  struct xhci_bulk_endpoint_s *b = &cancel_model.endpoint->ring_state;
  assert((b->recovering && !b->running && b->recovery_failed) ||
         (!b->recovering && b->running && !b->recovery_failed)); /* preflight */
  assert(!memcmp(&b->retained_data, &cancel_model.retained, sizeof(b->retained_data)));
  if (!cancel_model.dequeued)
    { assert(!memcmp(b->ring.cpu, cancel_model.ring_before, b->ring.size)); }
}

static void cancel_flush(void *arg, const void *address, size_t length)
{
  check_old_lease();
  struct xhci_bulk_endpoint_s *b = &cancel_model.endpoint->ring_state;
  if (cancel_model.active && address == b->ring.cpu && length == b->ring.size)
    {
      assert(cancel_model.dequeued);
      uint32_t *ep = fake.devices[b->device->slot_id].output + b->id * 8u;
      assert((ep[0] & 7u) == 3u && ((uint64_t)ep[2] | (uint64_t)ep[3] << 32) ==
                                      (b->ring.bus | 1u));
    }
  fake_flush(arg, address, length);
}

static void cancel_invalidate(void *arg, const void *address, size_t length)
{
  check_old_lease();
  fake_invalidate(arg, address, length);
}

static void advance_prefix(unsigned int bytes)
{
  struct periodic_model_s *p = &periodic[cancel_model.row];
  struct fake_bulk_s *b = &fake.devices[p->slot].bulk[p->id];
  assert(p->held);
  unsigned int length = p->held->status & 0x1ffffu;
  assert(bytes <= length && b->host_toggle == b->device_toggle);
  uint8_t *data = (uint8_t *)(uintptr_t)(p->held->parameter - FAKE_BUS_OFFSET);
  for (unsigned int i = cancel_model.prefix; i < bytes; i++)
    {
      if (p->id & 1u) { data[i] = (uint8_t)(p->slot ^ p->id ^ i); }
      else { assert(data[i] == (uint8_t)(p->slot ^ p->id ^ i)); }
    }
  /* The partial case transfers exactly one 8-byte packet, and the short
   * case one 7-byte packet. They deliberately leave DATA1 on both sides.
   */
  if (bytes != cancel_model.prefix)
    {
      unsigned int packet = cancel_model.endpoint->ring_state.max_packet;
      unsigned int packets = (bytes - cancel_model.prefix + packet - 1u) / packet;
      b->host_toggle ^= packets & 1u;
      b->device_toggle ^= packets & 1u;
    }
  cancel_model.prefix = bytes;
}

static bool cancel_command(unsigned int type, unsigned int slot, unsigned int id,
                             const struct xhci_trb_s *trb, bool failed)
{
  struct xhci_interrupt_endpoint_s *e = cancel_model.endpoint;
  struct xhci_bulk_endpoint_s *b = &e->ring_state;
  if (!cancel_model.active || slot != b->device->slot_id || id != b->id)
    { return false; }
  assert(type == 15u || type == 16u); /* No Reset/Drop/Add or USB requests. */
  assert(trb->status == 0 && !(trb->control & ((1u << 9) | (1u << 23))));
  check_old_lease();
  unsigned int writes = fake.mmio_writes;
  size_t done = 99u;
  assert(xhci_interrupt_poll(e, &done) == -EBUSY && !done);
  assert(xhci_interrupt_cancel(e) == -EBUSY);
  assert(xhci_interrupt_submit(e, NULL, 0) == -ENODEV);
  assert(fake.mmio_writes == writes);
  uint32_t *ep = fake.devices[slot].output + id * 8u;
  struct periodic_model_s *p = &periodic[cancel_model.row];
  struct fake_bulk_s *hardware = &fake.devices[slot].bulk[id];
  if (type == 15u)
    {
      assert(trb->parameter == 0 && !hardware->stopped);
      cancel_model.stops++;
      if (failed) { return true; }
      if (cancel_model.fault == NO_FAULT && periodic[1].held &&
          (cancel_model.mode & 1u) == 0)
        { report(1, 1, 0); }
      unsigned int code = 27u;
      unsigned int count = 0xffffffu; /* Length Invalid really is ignored. */
      uint64_t pointer = b->ring.bus + b->index * 16u;
      unsigned int cycle = b->cycle;
      if (p->held)
        {
          pointer = fake_bus(p->held);
          unsigned int length = p->held->status & 0x1ffffu;
          if (cancel_model.mode == STOP_PARTIAL)
            { advance_prefix(b->max_packet); }
          if (cancel_model.mode == STOP_SHORT)
            { advance_prefix(b->max_packet - 1u); }
          if (cancel_model.mode == STOP_RACE || cancel_model.mode == STOP_RACE_NEXT)
            {
              advance_prefix(length);
              report(cancel_model.row, 1, 0);
              if (cancel_model.mode == STOP_RACE_NEXT)
                { pointer = b->ring.bus + b->index * 16u; }
            }
          else if (cancel_model.mode != STOP_NOT_STARTED)
            {
              code = cancel_model.mode == STOP_SHORT ? 28u : 26u;
              count = code == 28u ? b->max_packet - 1u : length - cancel_model.prefix;
            }
        }
      if (cancel_model.mode == STOP_LAST)
        { pointer = e->pending_trb; }
      if (cancel_model.mode == STOP_AFTER_LINK)
        { pointer = b->ring.bus; cycle ^= 1u; }
      ep[0] = (ep[0] & ~7u) | 3u;
      hardware->stopped = true;
      ep[2] = pointer | cycle; ep[3] = pointer >> 32;
      unsigned int index = fake.event_producer;
      if (cancel_model.fault != FSE_MISSING)
        {
          emit_event(pointer, 32u, slot, id);
          event_ring[index].status = (code << 24) | count;
          switch (cancel_model.fault)
            {
              case FSE_POINTER: event_ring[index].parameter += 16u; break;
              case FSE_BOTH_POINTER:
                event_ring[index].parameter += 16u; ep[2] += 16u;
                break;
              case FSE_ED: event_ring[index].control |= 4u; break;
              case FSE_SLOT: event_ring[index].control ^= 3u << 24; break;
              case FSE_DCI: event_ring[index].control ^= 4u << 16; break;
              case FSE_LENGTH: event_ring[index].status = (26u << 24) | 25u; break;
              case FSE_DUPLICATE:
                emit_event(pointer, 32u, slot, id);
                event_ring[fake.event_producer ? fake.event_producer - 1u :
                             XHCI_DEFAULT_EVENT_TRBS - 1u].status = 27u << 24;
                break;
              case FSE_ORDER:
                assert(p->held); report(cancel_model.row, 1, 0);
                break;
              case HOST_EVENT: emit_event(0, 37, 0, 0); break;
              default: break;
            }
        }
      switch (cancel_model.fault)
        {
          case STOP_STATE: ep[0] = (ep[0] & ~7u) | 1u; break;
          case STOP_LOW: ep[2] ^= 16u; break;
          case STOP_HIGH: ep[3] ^= 1u; break;
          case STOP_DCS: ep[2] ^= 1u; break;
          case STOP_RESERVED: ep[2] ^= 2u; break;
          default: break;
        }
      if (cancel_model.fault == NO_FAULT && periodic[1].held)
        { report(1, 1, 0); }
      if (cancel_model.fault == STOP_COMMAND_POINTER)
        { fake.bad_completion = true; }
    }
  else
    {
      assert(hardware->stopped && (ep[0] & 7u) == 3u &&
             trb->parameter == (b->ring.bus | 1u));
      cancel_model.dequeues++;
      if (failed) { return true; }
      /* Only Set Dequeue may throw away the opaque old TD. The saved
       * DATA toggle is preserved, including an odd transferred prefix.
       */
      assert(hardware->host_toggle == hardware->device_toggle);
      cancel_model.dequeued = true;
      p->held = NULL;
      hardware->consumer = 0; hardware->cycle = 1u;
      ep[2] = trb->parameter; ep[3] = trb->parameter >> 32;
      switch (cancel_model.fault)
        {
          case SET_STATE: ep[0] = (ep[0] & ~7u) | 1u; break;
          case SET_LOW: ep[2] ^= 16u; break;
          case SET_HIGH: ep[3] ^= 1u; break;
          case SET_DCS: ep[2] ^= 1u; break;
          case SET_RESERVED: ep[2] ^= 2u; break;
          case SET_DUPLICATE:
            {
              unsigned int index = fake.event_producer;
              emit_event(b->ring.bus, 32u, slot, id);
              event_ring[index].status = 27u << 24;
            }
            break;
          default: break;
        }
      if (cancel_model.fault == SET_COMMAND_POINTER)
        { fake.bad_completion = true; }
    }
  return true;
}

static void observe_cancel(unsigned int row, enum stop_mode mode,
                             enum cancel_fault fault)
{
  struct xhci_interrupt_endpoint_s *e = &interrupts[row];
  memset(&cancel_model, 0, sizeof(cancel_model));
  cancel_model.endpoint = e;
  cancel_model.row = row;
  cancel_model.mode = mode;
  cancel_model.fault = fault;
  cancel_model.retained = e->ring_state.retained_data;
  memcpy(cancel_model.ring_before, e->ring_state.ring.cpu, e->ring_state.ring.size);
  cancel_model.active = true;
  fake.endpoint_command_hook = cancel_command;
  xhci.io.flush_dcache = cancel_flush;
  xhci.io.invalidate_dcache = cancel_invalidate;
}

static void finish_observing(void)
{
  cancel_model.active = false;
  fake.endpoint_command_hook = NULL;
  xhci.io.flush_dcache = fake_flush;
  xhci.io.invalidate_dcache = fake_invalidate;
}

static struct xhci_device_s *prepare_cancel(unsigned int topology,
                                             unsigned int direction,
                                             enum stop_mode mode,
                                             unsigned int prefix)
{
  struct xhci_device_s *device = prepare(topology ? 1u : 3u, topology);
  assert(open_periodic(0, device, direction ? 1u : 0x81u, test_packet, 1,
                         device->speed == 3u ? 0u : 3u, test_transactions) == 0);
  assert(open_periodic(1, device, direction ? 0x82u : 2u, 8, 1,
                         device->speed == 3u ? 0u : 3u, 1) == 0);
  select_configuration(device);
  for (unsigned int i = 0; i < prefix; i++)
    {
      submit(0, 0, test_packet); report(0, 1, 0); poll_ok(0, 0, test_packet);
      struct fake_bulk_s *b = &fake.devices[device->slot_id].bulk[periodic[0].id];
      b->host_toggle ^= 1u; b->device_toggle ^= 1u;
    }
  if (mode == STOP_LAST || mode == STOP_LINK || mode == STOP_AFTER_LINK)
    {
      if (mode == STOP_LAST && interrupts[0].pending_trb == 0)
        { submit(0, 0, 8); report(0, 1, 0); poll_ok(0, 0, 8); }
      if (mode != STOP_LAST)
        {
          while (interrupts[0].ring_state.index != XHCI_DEFAULT_EP0_TRBS - 1u)
            { submit(0, 0, 8); report(0, 1, 0); poll_ok(0, 0, 8); }
        }
    }
  else if (mode != STOP_IDLE)
    {
      submit(0, 0, mode == STOP_ZERO ? 0 : test_packet * 3u);
      if (mode == STOP_CACHED)
        {
          report(0, direction ? 1u : 13u, direction ? 0 : test_packet * 2u + 1u);
          struct fake_bulk_s *b = &fake.devices[device->slot_id].bulk[periodic[0].id];
          b->host_toggle ^= 1u; b->device_toggle ^= 1u;
          assert(xhci_noop(&xhci) == 0);
        }
    }
  submit(1, 1, 8); /* Other endpoint remains leased across all commands. */
  return device;
}

static void check_cancel_success(unsigned int topology, unsigned int direction,
                                    enum stop_mode mode, unsigned int prefix)
{
  struct xhci_device_s *device = prepare_cancel(topology, direction, mode, prefix);
  struct xhci_interrupt_endpoint_s *e = &interrupts[0];
  struct xhci_bulk_endpoint_s *b = &e->ring_state;
  struct fake_bulk_s *hardware = &fake.devices[device->slot_id].bulk[b->id];
  uint32_t context_before[XHCI_DEVICE_CONTEXT_SIZE / 4u];
  memcpy(context_before, device->workspace.device_context.cpu, sizeof(context_before));
  unsigned int setups = fake.devices[device->slot_id].setup_count;
  unsigned int invalidates = fake.payload_invalidates;
  unsigned int toggle = hardware->host_toggle;
  size_t length = b->retained_data.size;
  if (mode == STOP_SHORT) { xhci.hccparams1 |= 1u << 9; }
  observe_cancel(0, mode, NO_FAULT);
  int ret = xhci_interrupt_cancel(e);
  if (ret != 0)
    {
      fprintf(stderr, "cancel topology=%u direction=%u mode=%u prefix=%u ret=%d "
                      "seen=%u error=%d completion=%d ptr=%llx cycle=%u index=%u\n",
              topology, direction, mode, prefix, ret, e->stop_seen, e->stop_error,
              e->completion_error, (unsigned long long)e->stop_event.parameter,
              b->cycle, b->index);
    }
  assert(ret == 0);
  assert(cancel_model.stops == 1 && cancel_model.dequeues == 1 && cancel_model.dequeued);
  finish_observing();
  assert(e->stopped && !e->stopping && !e->stop_seen && !e->pending &&
         !e->completed && !e->pending_trb && !e->completion_error && !e->stop_error);
  assert(b->running && !b->recovering && !b->recovery_failed &&
         !b->retained_data.size && b->device == device && b->index == 0 && b->cycle == 1);
  assert(!periodic[0].held && interrupts[1].pending &&
         interrupts[1].ring_state.retained_data.size == 8);
  if (length && !direction) { assert(fake.payload_invalidates == invalidates + 1u); }
  else { assert(fake.payload_invalidates == invalidates); }
  if (mode == STOP_PARTIAL || mode == STOP_SHORT)
    { assert(hardware->host_toggle == (toggle ^ 1u) &&
             hardware->device_toggle == (toggle ^ 1u)); }
  uint32_t *output = device->workspace.device_context.cpu;
  for (unsigned int i = 0; i < XHCI_DEVICE_CONTEXT_SIZE / 4u; i++)
    {
      if (i == b->id * 8u || i == b->id * 8u + 2u || i == b->id * 8u + 3u)
        { continue; }
      assert(output[i] == context_before[i]);
    }
  assert(fake.devices[device->slot_id].setup_count == setups &&
         !fake.reset_endpoint_commands && !fake.drop_endpoint_commands &&
         !fake.readd_endpoint_commands && !fake.clear_halt_requests && !fake.clear_tt_requests);
  /* Repeated cancel verifies an already-Stopped dequeue, then issues only
   * Set Dequeue. No forced event is invented for an absent Stop command.
   */
  observe_cancel(0, STOP_IDLE, NO_FAULT);
  assert(xhci_interrupt_cancel(e) == 0);
  assert(!cancel_model.stops && cancel_model.dequeues == 1);
  finish_observing();
  for (unsigned int i = 0; i < 65u; i++)
    {
      assert(hardware->host_toggle == hardware->device_toggle);
      submit(0, 0, test_packet * 3u); report(0, 1, 0);
      poll_ok(0, 0, test_packet * 3u);
      hardware->host_toggle ^= 1u; hardware->device_toggle ^= 1u; /* 3 packets. */
      resumed_tds++;
    }
  observe_cancel(0, STOP_IDLE, NO_FAULT);
  assert(xhci_interrupt_cancel(e) == 0);
  assert(cancel_model.stops == 1 && cancel_model.dequeues == 1);
  finish_observing();
  assert(interrupts[1].completed && !periodic[1].held);
  poll_ok(1, 1, 8);
  retire(device);
  cancelled_sessions++;
}

static void check_cancel_failure(unsigned int topology, unsigned int direction,
                                    enum cancel_fault fault, enum stop_mode mode)
{
  struct xhci_device_s *device = prepare_cancel(topology, direction, mode, 30);
  struct xhci_interrupt_endpoint_s *e = &interrupts[0];
  struct xhci_bulk_endpoint_s *b = &e->ring_state;
  observe_cancel(0, mode, fault);
  if (fault == STOP_FAIL || fault == SET_FAIL)
    { fake.command_fail_type = fault == STOP_FAIL ? 15u : 16u; }
  if (fault == STOP_TIMEOUT || fault == SET_TIMEOUT)
    { fake.command_omit_type = fault == STOP_TIMEOUT ? 15u : 16u; }
  if (fault == STOP_COMMAND_POINTER || fault == SET_COMMAND_POINTER)
    {
      fake.mismatch_command_type = fault == STOP_COMMAND_POINTER ? 15u : 16u;
    }
  if (fault == STOP_COMMAND_SLOT || fault == SET_COMMAND_SLOT)
    {
      fake.wrong_command_slot = true;
      fake.mismatch_command_type = fault == STOP_COMMAND_SLOT ? 15u : 16u;
    }
  unsigned int invalidates = fake.payload_invalidates;
  assert(xhci_interrupt_cancel(e) ==
           (fault == STOP_TIMEOUT || fault == SET_TIMEOUT ? -ETIMEDOUT : -EIO));
  finish_observing();
  assert(!b->running && !b->recovering && b->recovery_failed && b->device == device);
  assert(b->retained_data.size == 24 && e->pending && !e->stopping &&
         !memcmp(b->ring.cpu, cancel_model.ring_before, b->ring.size));
  assert(fake.payload_invalidates == invalidates);
  size_t done = 99u;
  unsigned int writes = fake.mmio_writes;
  assert(xhci_interrupt_poll(e, &done) < 0 && !done);
  assert(xhci_interrupt_submit(e, NULL, 0) < 0);
  assert(xhci_interrupt_cancel(e) < 0);
  assert(fake.mmio_writes == writes && b->retained_data.size == 24);
  fake.bad_completion = fake.wrong_command_slot = false;
  fake.command_fail_type = 10u;
  if (xhci.command_fault) { assert(xhci_device_close(device) == -EIO); }
  else { assert(xhci_device_close(device) < 0); }
  assert(b->device == device && b->retained_data.size == 24);
  fake.halt_stuck = true;
  assert(xhci_stop(&xhci) == -ETIMEDOUT);
  assert(b->device == device && b->retained_data.size == 24);
  fake.halt_stuck = false;
  assert(xhci_stop(&xhci) == 0);
  struct xhci_interrupt_endpoint_s zero = { 0 };
  assert(!memcmp(e, &zero, sizeof(zero)));
  failed_sessions++;
}

static void check_cancel_rejections(void)
{
  assert(xhci_interrupt_cancel(NULL) == -EINVAL);
  struct xhci_interrupt_endpoint_s empty = { 0 };
  assert(xhci_interrupt_cancel(&empty) == -ENODEV);
  struct xhci_device_s *root = prepare(3u, 0);
  assert(open_periodic(0, root, 0x81u, 8, 1, 0, 1) == 0);
  struct xhci_interrupt_endpoint_s copy = interrupts[0];
  unsigned int writes = fake.mmio_writes;
  assert(xhci_interrupt_cancel(&copy) == -ENODEV);
  assert(xhci_interrupt_cancel(&interrupts[0]) == -ENODEV);
  assert(fake.mmio_writes == writes);
  retire(root);
  /* Output EP State may lag the actual doorbell transition. The internal
   * model is Running while every possible stale output value is tried.
   */
  for (unsigned int state = 0; state < 8u; state++)
    {
      struct xhci_device_s *device = prepare_cancel(0, 0, STOP_NAK, 0);
      uint32_t *ep = fake.devices[device->slot_id].output + 3u * 8u;
      ep[0] = (ep[0] & ~7u) | state;
      observe_cancel(0, STOP_NAK, NO_FAULT);
      assert(xhci_interrupt_cancel(&interrupts[0]) == 0);
      finish_observing();
      /* Repeat the important Stopped->doorbell->cancel race. */
      submit(0, 0, 24);
      ep[0] = (ep[0] & ~7u) | state;
      observe_cancel(0, STOP_NAK, NO_FAULT);
      assert(xhci_interrupt_cancel(&interrupts[0]) == 0);
      assert(cancel_model.stops == 1 && cancel_model.dequeues == 1);
      finish_observing();
      retire(device);
      cancelled_sessions++;
    }
  struct xhci_device_s *device = prepare_cancel(0, 0, STOP_NAK, 0);
  report(0, 6, 0);
  assert(xhci_noop(&xhci) == 0);
  writes = fake.mmio_writes;
  assert(xhci_interrupt_cancel(&interrupts[0]) == -EUCLEAN);
  assert(fake.mmio_writes == writes);
  size_t done = 99u;
  assert(xhci_interrupt_poll(&interrupts[0], &done) == -EPIPE && !done);
  assert(interrupts[0].ring_state.retained_data.size == 24);
  retire(device);
  device = prepare_cancel(0, 0, STOP_IDLE, 0);
  observe_cancel(0, STOP_IDLE, NO_FAULT);
  assert(xhci_interrupt_cancel(&interrupts[0]) == 0);
  finish_observing();
  observe_cancel(0, STOP_IDLE, SET_DUPLICATE);
  assert(xhci_interrupt_cancel(&interrupts[0]) == -EIO);
  finish_observing();
  assert(interrupts[0].ring_state.recovery_failed);
  assert(xhci_stop(&xhci) == 0);
  for (unsigned int mode = 0; mode < 3u; mode++)
    {
      struct xhci_device_s *device = prepare_cancel(0, mode == 1u, STOP_SHORT, 0);
      if (mode != 0) { xhci.hccparams1 |= 1u << 9; }
      observe_cancel(0, STOP_SHORT, mode == 2u ? FSE_LENGTH : NO_FAULT);
      assert(xhci_interrupt_cancel(&interrupts[0]) == -EIO);
      finish_observing();
      assert(interrupts[0].ring_state.retained_data.size == 24);
      assert(xhci_stop(&xhci) == 0);
      (void)device;
    }
}

int main(void)
{
  static const unsigned int prefixes[] = { 0, 30, 32, 61 };
  for (unsigned int topology = 0; topology < 4u; topology++)
    for (unsigned int direction = 0; direction < 2u; direction++)
      for (unsigned int mode = STOP_NAK; mode <= STOP_ZERO; mode++)
        {
          if (mode == STOP_SHORT && direction) { continue; }
          for (unsigned int i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++)
            { check_cancel_success(topology, direction, mode, prefixes[i]); }
        }
  for (unsigned int transactions = 2; transactions <= 3u; transactions++)
    {
      test_packet = transactions == 2u ? 513u : 683u;
      test_transactions = transactions;
      for (unsigned int direction = 0; direction < 2u; direction++)
        for (unsigned int mode = STOP_NAK; mode <= STOP_RACE_NEXT; mode++)
          {
            if (mode == STOP_SHORT && direction) { continue; }
            check_cancel_success(0, direction, mode, 32);
          }
    }
  test_packet = 8u; test_transactions = 1u;
  for (unsigned int topology = 0; topology < 4u; topology++)
    for (unsigned int direction = 0; direction < 2u; direction++)
      for (unsigned int fault = STOP_FAIL; fault < FAULT_COUNT; fault++)
        { check_cancel_failure(topology, direction, fault, STOP_PARTIAL); }
  for (unsigned int topology = 0; topology < 4u; topology++)
    for (unsigned int direction = 0; direction < 2u; direction++)
      for (unsigned int fault = SET_FAIL; fault < FAULT_COUNT; fault++)
        { check_cancel_failure(topology, direction, fault, STOP_CACHED); }
  check_cancel_rejections();
  printf("xHCI interrupt cancel passed: %u successful sessions, %u resumed TDs, "
         "%u transition faults; FSE races, opaque-state retirement, paired "
         "DATA toggles, DMA leases and failed-close/Halt retention verified.\n",
         cancelled_sessions, resumed_tds, failed_sessions);
  return 0;
}
