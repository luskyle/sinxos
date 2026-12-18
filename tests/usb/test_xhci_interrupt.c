/****************************************************************************
 * tests/usb/test_xhci_interrupt.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define main xhci_base_tests_main
#include "test_xhci.c"
#undef main

/* The model checks raw controller contexts against descriptor-derived
 * expectations supplied by the test. It holds a consumed Normal TD while
 * NAKing; only report() writes payload/emits an event. No production API is
 * stubbed. All normal/configuration/control/command rings are real xhci.c.
 */
static struct xhci_interrupt_endpoint_s interrupts[4];
static struct periodic_model_s
{
  unsigned int slot;
  unsigned int id;
  uint32_t context0;
  uint32_t context1;
  uint32_t context4;
  struct xhci_trb_s *held;
} periodic[4];
static unsigned int configurations;
static unsigned int submissions;
static unsigned int reports;
static unsigned int sessions;
static unsigned int faults;
static unsigned int rejections;
static uint8_t scratch[64] __attribute__((aligned(64)));

static void check_context(unsigned int slot, unsigned int id, const uint32_t *ep)
{
  for (unsigned int i = 0; i < 4u; i++)
    {
      struct periodic_model_s *p = &periodic[i];
      if (p->slot == slot && p->id == id)
        {
          assert(ep[0] == p->context0 && ep[1] == p->context1 &&
                 ep[4] == p->context4);
          assert(ep[5] == 0 && ep[6] == 0 && ep[7] == 0);
          configurations++;
          return;
        }
    }
  /* Bulk may coexist without inheriting interval/burst/ESIT fields. */
  assert(ep[0] == 0 && ep[1] ==
           ((id & 1u ? 6u : 2u) << 3 | 6u | (512u << 16)));
  assert(ep[4] == 512u && !ep[5] && !ep[6] && !ep[7]);
}

static bool hold_normal(unsigned int slot, unsigned int id,
                          struct xhci_trb_s *trb)
{
  for (unsigned int i = 0; i < 4u; i++)
    {
      struct periodic_model_s *p = &periodic[i];
      if (p->slot == slot && p->id == id)
        {
          struct xhci_interrupt_endpoint_s *e = &interrupts[i];
          assert(!p->held && e->pending && !e->completed);
          assert(e->pending_trb == fake_bus(trb));
          assert(e->ring_state.retained_data.size == (trb->status & 0x1ffffu));
          fake.devices[slot].output[id * 8u] =
            (fake.devices[slot].output[id * 8u] & ~7u) | 1u;
          fake.devices[slot].bulk[id].stopped = false;
          p->held = trb;
          submissions++;
          return true;
        }
    }
  return false;
}

static struct xhci_device_s *prepare(unsigned int speed, unsigned int topology)
{
  struct xhci_device_s *device;
  if (!topology)
    {
      start_bulk_root(speed);
      device = &xhci.default_device;
    }
  else
    {
      open_root_hub(3u, topology == 2u, 31u, 2u);
      select_configuration(&xhci.default_device);
      device = open_child(0u, &xhci.default_device, 17u, speed);
      if (topology == 3u)
        {
          assert(speed == 1u);
          assert(xhci_device_configure_hub(device, 4u, false, 0) == 0);
          select_configuration(device);
          device = open_child(1u, device, 3u, 2u);
        }
    }
  memset(interrupts, 0, sizeof(interrupts));
  memset(periodic, 0, sizeof(periodic));
  memset(bulk_endpoints, 0, sizeof(bulk_endpoints));
  memset(bulk_rings, 0xa5, sizeof(bulk_rings));
  fake.endpoint_context_hook = check_context;
  fake.normal_trb_hook = hold_normal;
  sessions++;
  return device;
}

static int open_periodic(unsigned int row, struct xhci_device_s *device,
                           unsigned int address, unsigned int packet,
                           unsigned int binterval, unsigned int exponent,
                           unsigned int transactions)
{
  struct periodic_model_s *p = &periodic[row];
  unsigned int payload = packet * transactions;
  struct xhci_dma_buffer_s ring = bulk_ring(row);
  *p = (struct periodic_model_s)
    {
      .slot = device->slot_id,
      .id = (address & 15u) * 2u + (address >> 7),
      .context0 = exponent << 16,
      .context1 = (packet << 16) | ((transactions - 1u) << 8) |
                    (address & 128u ? 0x3eu : 0x1eu),
      .context4 = (payload << 16) | payload
    };
  return xhci_interrupt_open(device, &interrupts[row], &ring, address,
                               packet | ((transactions - 1u) << 11), binterval);
}

static struct xhci_dma_buffer_s payload(unsigned int row)
{
  return (struct xhci_dma_buffer_s)
    { bulk_payload[row], fake_bus(bulk_payload[row]), sizeof(bulk_payload[row]) };
}

static void submit(unsigned int row, unsigned int data_row, size_t length)
{
  struct xhci_dma_buffer_s data = payload(data_row);
  struct periodic_model_s *p = &periodic[row];
  bool in = (p->id & 1u) != 0;
  for (size_t i = 0; i < length; i++)
    { bulk_payload[data_row][i] = in ? 0xccu : (uint8_t)(p->slot ^ p->id ^ i); }
  unsigned int before = fake.doorbell_writes;
  uint64_t elapsed = fake.elapsed_us;
  unsigned int invalidates = fake.payload_invalidates;
  unsigned int flushes = fake.payload_flushes;
  assert(xhci_interrupt_submit(&interrupts[row], length ? &data : NULL, length) == 0);
  assert(fake.doorbell_writes == before + 1u && fake.elapsed_us == elapsed);
  assert(p->held);
  if (length)
    {
      assert(in ? fake.payload_invalidates == invalidates + 1u :
                  fake.payload_flushes == flushes + 1u);
    }
}

static void report(unsigned int row, unsigned int completion, unsigned int residual)
{
  struct periodic_model_s *p = &periodic[row];
  struct xhci_trb_s *trb = p->held;
  assert(trb && fake.running && fake.devices[p->slot].enabled);
  size_t length = trb->status & 0x1ffffu;
  if (length && residual <= length && (completion == 1u || completion == 13u))
    {
      uint8_t *bytes = (uint8_t *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
      for (size_t i = 0; i < length - residual; i++)
        {
          if (p->id & 1u) { bytes[i] = (uint8_t)(p->slot ^ p->id ^ i); }
          else { assert(bytes[i] == (uint8_t)(p->slot ^ p->id ^ i)); }
        }
    }
  unsigned int index = fake.event_producer;
  emit_event(fake_bus(trb), 32u, p->slot, p->id);
  event_ring[index].status = (completion << 24) | residual;
  p->held = NULL;
  reports++;
}

static void poll_ok(unsigned int row, unsigned int data_row, size_t expected)
{
  size_t done = 99u;
  unsigned int invalidates = fake.payload_invalidates;
  struct xhci_interrupt_endpoint_s *e = &interrupts[row];
  size_t submitted = e->ring_state.retained_data.size;
  assert(xhci_interrupt_poll(e, &done) == 0 && done == expected);
  assert(e->ring_state.running && !e->pending &&
         e->ring_state.retained_data.size == 0);
  if (submitted && (periodic[row].id & 1u))
    {
      assert(fake.payload_invalidates == invalidates + 1u);
      for (size_t i = 0; i < expected; i++)
        { assert(bulk_payload[data_row][i] == (uint8_t)(periodic[row].slot ^ periodic[row].id ^ i)); }
    }
}

static void retire(struct xhci_device_s *device)
{
  unsigned int slot = device->slot_id;
  assert(xhci_device_close(device) == 0);
  for (unsigned int i = 0; i < 4u; i++)
    {
      if (periodic[i].slot == slot)
        {
          assert(!interrupts[i].ring_state.device && !interrupts[i].pending &&
                 !interrupts[i].completed && !interrupts[i].pending_trb);
        }
    }
  assert(xhci_stop(&xhci) == 0);
}

static void check_speeds_intervals(void)
{
  static const struct
  {
    unsigned int speed, packet, binterval, exponent, transactions;
  } cases[] =
    {
      { 2, 1, 1, 3, 1 }, { 2, 8, 10, 6, 1 }, { 2, 8, 255, 10, 1 },
      { 1, 1, 1, 3, 1 }, { 1, 64, 3, 4, 1 }, { 1, 64, 128, 10, 1 },
      { 1, 64, 255, 10, 1 }, { 3, 1, 1, 0, 1 }, { 3, 1024, 16, 15, 1 },
      { 3, 513, 1, 0, 2 }, { 3, 683, 1, 0, 3 },
      { 3, 1024, 1, 0, 2 }, { 3, 1024, 1, 0, 3 }
    };
  static const size_t lengths[] = { 0, 1, 8, 65, 4097, 65536 };
  for (unsigned int c = 0; c < sizeof(cases) / sizeof(cases[0]); c++)
    {
      struct xhci_device_s *device = prepare(cases[c].speed, 0);
      for (unsigned int i = 0; i < 2u; i++)
        {
          assert(open_periodic(i, device, i ? 1u : 0x8fu,
                                 cases[c].packet, cases[c].binterval,
                                 cases[c].exponent, cases[c].transactions) == 0);
        }
      assert((device_context[0] >> 27) == 31u);
      assert(device->bulk[31] == &interrupts[0].ring_state);
      select_configuration(device);
      for (unsigned int round = 0; round < 140u; round++)
        {
          size_t length = lengths[round % 6u];
          submit(0, 0, length);
          submit(1, 1, length);
          size_t done = 99u;
          uint64_t elapsed = fake.elapsed_us;
          unsigned int writes = fake.mmio_writes;
          for (unsigned int n = 0; n < 3u; n++)
            {
              assert(xhci_interrupt_poll(&interrupts[n & 1u], &done) == -EAGAIN && !done);
            }
          assert(fake.elapsed_us == elapsed && fake.mmio_writes == writes);
          if (length) { assert(bulk_payload[0][0] == 0xccu); } /* NAK wrote nothing. */
          assert(xhci_interrupt_submit(&interrupts[0], NULL, 0) == -EBUSY);
          unsigned int residual = length > 1u && round % 3u == 0 ? 1u : 0;
          report(1u, 1u, 0);
          report(0u, residual ? 13u : 1u, residual);
          /* Poll OUT drains both; IN stays leased until its owner polls. */
          poll_ok(1u, 1u, length);
          assert(interrupts[0].pending && interrupts[0].completed);
          assert(interrupts[0].ring_state.retained_data.size == length);
          poll_ok(0u, 0u, length - residual);
        }
      retire(device);
    }
}

static void check_interleaved(void)
{
  for (unsigned int topology = 0; topology < 4u; topology++)
    {
      struct xhci_device_s *device = prepare(topology == 0 ? 3u : 1u, topology);
      assert(open_periodic(0, device, 0x81u, 8u, 10u,
                             device->speed == 3u ? 9u : 6u, 1u) == 0);
      assert(open_periodic(1, device, 1u, 8u, 10u,
                             device->speed == 3u ? 9u : 6u, 1u) == 0);
      if (!topology)
        {
          struct xhci_dma_buffer_s ring = bulk_ring(2);
          assert(xhci_bulk_open(device, &bulk_endpoints[2], &ring, 0x82u, 512u) == 0);
        }
      select_configuration(device);
      for (unsigned int round = 0; round < 140u; round++)
        {
          submit(0, 0, 8);
          report(0, 1, 0);
          submit(1, 1, 8);
          report(1, 1, 0);
          if (round % 3u == 0)
            {
              assert(xhci_noop(&xhci) == 0); /* Command wait routes both reports. */
            }
          else if (round % 3u == 1u || topology)
            {
              transfer_device(device, 0u, round); /* EP0 wait routes reports. */
            }
          else
            {
              struct xhci_dma_buffer_s data =
                { scratch, fake_bus(scratch), sizeof(scratch) };
              size_t done = 99u;
              assert(xhci_bulk_transfer(&bulk_endpoints[2], &data, 8u, &done) == 0 &&
                     done == 8u);
              for (size_t i = 0; i < done; i++)
                { assert(scratch[i] == (uint8_t)(device->slot_id ^ 5u ^ i)); }
            }
          poll_ok(1, 1, 8);
          poll_ok(0, 0, 8);
        }
      retire(device);
    }
}

static void check_rejections(void)
{
  static const unsigned int bad[][4] =
    {
      { 2, 9, 10, EINVAL }, { 2, 8 | 0x800, 1, EINVAL },
      { 1, 65, 1, EINVAL }, { 1, 8, 256, EINVAL },
      { 3, 1025, 1, EINVAL }, { 3, 0x1c00, 1, EINVAL },
      { 3, 0xc00, 2, EINVAL }, { 3, 8, 17, EINVAL },
      { 3, 8, 0, EINVAL }, { 3, 0, 1, EINVAL },
      { 3, 0x2008, 1, EINVAL }, { 4, 8, 1, ENOTSUP },
      { 3, 512 | 0x800, 1, EINVAL }, { 3, 682 | 0x1000, 1, EINVAL }
    };
  for (unsigned int i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    {
      struct xhci_device_s *device = prepare(bad[i][0], 0);
      struct xhci_dma_buffer_s ring = bulk_ring(0);
      unsigned int writes = fake.mmio_writes;
      assert(xhci_interrupt_open(device, &interrupts[0], &ring, 0x81u,
                                   bad[i][1], bad[i][2]) == -(int)bad[i][3]);
      assert(!interrupts[0].ring_state.device && fake.mmio_writes == writes);
      retire(device);
      rejections++;
    }
  struct xhci_device_s *device = prepare(3u, 0);
  struct xhci_dma_buffer_s ring = bulk_ring(0);
  assert(xhci_interrupt_open(device, &interrupts[0], &ring, 0, 8, 1) == -EINVAL);
  ring.bus += 16u;
  assert(xhci_interrupt_open(device, &interrupts[0], &ring, 0x81, 8, 1) == -EINVAL);
  ring = bulk_ring(0); ring.cpu = command_ring;
  assert(xhci_interrupt_open(device, &interrupts[0], &ring, 0x81, 8, 1) == -EINVAL);
  assert(open_periodic(0, device, 0x81, 8, 1, 0, 1) == 0);
  ring = bulk_ring(1);
  assert(xhci_interrupt_open(device, &interrupts[1], &ring, 0x81, 8, 1) == -EBUSY);
  size_t done;
  assert(xhci_interrupt_submit(&interrupts[0], NULL, 0) == -ENODEV);
  assert(open_periodic(1, device, 1, 8, 1, 0, 1) == 0);
  select_configuration(device);
  struct xhci_interrupt_endpoint_s copy = interrupts[0];
  unsigned int writes = fake.mmio_writes;
  assert(xhci_interrupt_submit(&copy, NULL, 0) == -ENODEV);
  assert(xhci_interrupt_poll(&copy, &done) == -ENODEV && !done);
  assert(xhci_interrupt_poll(&interrupts[0], &done) == -EINVAL && !done);
  struct xhci_dma_buffer_s data = payload(0);
  assert(xhci_bulk_transfer(&interrupts[0].ring_state, NULL, 0, &done) == -EINVAL);
  assert(xhci_bulk_quiesce(&interrupts[0].ring_state) == -EINVAL);
  assert(xhci_bulk_reset(&interrupts[0].ring_state, &data) == -EINVAL);
  assert(fake.mmio_writes == writes);
  data.cpu = command_ring;
  assert(xhci_interrupt_submit(&interrupts[0], &data, 8) == -EINVAL);
  data = payload(0); data.bus += 65535u;
  assert(xhci_interrupt_submit(&interrupts[0], &data, 8) == -ENOTSUP);
  data = payload(0); data.size = 7;
  assert(xhci_interrupt_submit(&interrupts[0], &data, 8) == -EINVAL);
  assert(xhci_interrupt_submit(&interrupts[0], NULL, 8) == -EINVAL);
  assert(xhci_interrupt_submit(&interrupts[0], &data, 0) == -EINVAL);
  assert(xhci_interrupt_submit(&interrupts[0], &data, 65537) == -ENOTSUP);
  assert(fake.mmio_writes == writes);
  submit(0, 0, 8);
  data = payload(0);
  assert(xhci_interrupt_submit(&interrupts[1], &data, 8) == -EINVAL);
  data = payload(1); data.bus = fake_bus(bulk_payload[0]);
  assert(xhci_interrupt_submit(&interrupts[1], &data, 8) == -EINVAL);
  data = payload(1); data.cpu = bulk_payload[0];
  assert(xhci_interrupt_submit(&interrupts[1], &data, 8) == -EINVAL);
  report(0, 1, 0);
  assert(xhci_noop(&xhci) == 0);
  data = payload(0);
  assert(xhci_interrupt_submit(&interrupts[1], &data, 8) == -EINVAL);
  poll_ok(0, 0, 8);
  submit(1, 0, 8); report(1, 1, 0); poll_ok(1, 0, 8);
  struct xhci_setup_s setup = { .request = 9u, .value = 0 };
  assert(xhci_device_control(device, &setup, NULL, &done) == -EBUSY);
  setup.request = 11u; setup.request_type = 1u;
  assert(xhci_device_control(device, &setup, NULL, &done) == -EBUSY);
  setup.request = 1u; setup.request_type = 2u; setup.index = 0x81u;
  assert(xhci_device_control(device, &setup, NULL, &done) == -EBUSY);
  retire(device);
  rejections += 24u;
}

static void check_multiple_slots(void)
{
  struct xhci_device_s *root = prepare(3u, 0);
  assert(xhci_device_configure_hub(root, 31u, false, 2u) == 0);
  assert(open_periodic(0, root, 0x81u, 8, 12, 11, 1) == 0);
  select_configuration(root);
  struct xhci_device_s *child = open_child(0u, root, 17u, 2u);
  assert(open_periodic(1, child, 0x81u, 8, 10, 6, 1) == 0);
  select_configuration(child);
  assert(child->tt_slot == root->slot_id && child->tt_port == 17u);
  for (unsigned int round = 0; round < 140u; round++)
    {
      submit(0, 0, 8);
      submit(1, 1, 8);
      /* Both use DCI3: slot identity must select the original data lease. */
      report(round & 1u, 1, 0);
      report((round & 1u) ^ 1u, 13, 8); /* Valid short delivering zero bytes. */
      assert(xhci_noop(&xhci) == 0);
      poll_ok(round & 1u, round & 1u, 8);
      poll_ok((round & 1u) ^ 1u, (round & 1u) ^ 1u, 0);
    }
  submit(0, 0, 8);
  submit(1, 1, 8);
  size_t done;
  assert(xhci_device_close(root) == -EBUSY);
  report(0, 1, 0);
  assert(xhci_device_close(child) == 0);
  assert(!interrupts[1].pending && !interrupts[1].ring_state.device);
  assert(interrupts[0].pending && interrupts[0].completed &&
         interrupts[0].ring_state.retained_data.size == 8u);
  poll_ok(0, 0, 8);
  assert(xhci_interrupt_poll(&interrupts[1], &done) == -ENODEV && !done);
  retire(root);
}

static void check_faults(void)
{
  /* Every fault is tried through poll, synchronous command and control
   * consumers. A second pending interrupt makes cross-endpoint mistakes
   * visible; its independent report must survive a fault local to the first.
   */
  for (unsigned int consumer = 0; consumer < 3u; consumer++)
    for (unsigned int kind = 0; kind < 14u; kind++)
      {
        struct xhci_device_s *device = prepare(3u, 0);
        assert(open_periodic(0, device, 0x81, 8, 1, 0, 1) == 0);
        assert(open_periodic(1, device, 1, 8, 1, 0, 1) == 0);
        select_configuration(device);
        size_t length = kind == 12u ? 0 : 8;
        submit(0, 0, length);
        submit(1, 1, 8);
        unsigned int index = fake.event_producer;
        uint64_t trb_bus = fake_bus(periodic[0].held);
        report(0, kind == 0u ? 6u : kind == 1u ? 19u :
                     kind == 11u || kind == 12u ? 13u : 1u,
                  kind == 2u || kind == 11u ? 9u : kind == 3u ? 1u : 0);
        switch (kind)
          {
            case 4: event_ring[index].parameter += 16u; break;
            case 5: event_ring[index].control |= 4u; break;
            case 6: event_ring[index].control ^= 4u << 16; break; /* Unclaimed DCI. */
            case 7: event_ring[index].control ^= 3u << 24; break; /* Unclaimed slot. */
            case 8: event_ring[index].control &= 0x00ffffffu; break; /* Slot zero. */
            case 9:
              emit_event(trb_bus, 32, periodic[0].slot, periodic[0].id);
              break;
            case 10:
              event_ring[index].control &= ~(0x3fu << 10);
              event_ring[index].control |= 37u << 10; /* Host controller event. */
              break;
            case 13:
              /* Reserved completion code zero must not publish payload. */
              event_ring[index].status = 0;
              break;
            default: break;
          }
        bool global = kind >= 6u && kind <= 8u;
        if (consumer)
          {
            if (kind == 10u)
              {
                if (consumer == 1u) { assert(xhci_noop(&xhci) == -EIO); }
                else
                  {
                    struct xhci_setup_s setup = { .request_type = 0x80, .request = 6 };
                    size_t done = 99u;
                    assert(xhci_device_control(device, &setup, NULL, &done) == -EIO && !done);
                  }
                assert(xhci.command_fault);
              }
            else if (consumer == 1u) { assert(xhci_noop(&xhci) == 0); }
            else { transfer_device(device, 0u, 1u); }
          }
        size_t done = 99u;
        int expected = kind == 0u ? -EPIPE : -EIO;
        unsigned int invalidates = fake.payload_invalidates;
        assert(xhci_interrupt_poll(&interrupts[0], &done) == expected && !done);
        assert(!interrupts[0].ring_state.running);
        assert(interrupts[0].ring_state.retained_data.size == length);
        assert(fake.payload_invalidates == invalidates);
        if (global || kind == 10u)
          {
            assert(xhci_interrupt_poll(&interrupts[1], &done) == -EIO && !done);
            assert(!interrupts[1].ring_state.running &&
                   interrupts[1].ring_state.retained_data.size == 8u);
          }
        else
          {
            report(1, 1, 0);
            poll_ok(1, 1, 8);
            struct xhci_dma_buffer_s data = payload(0);
            if (length)
              { assert(xhci_interrupt_submit(&interrupts[1], &data, 8) == -EINVAL); }
          }
        unsigned int writes = fake.mmio_writes;
        assert(xhci_interrupt_submit(&interrupts[0], NULL, 0) < 0);
        assert(fake.mmio_writes == writes);
        fake.halt_stuck = true;
        assert(xhci_stop(&xhci) == -ETIMEDOUT);
        assert(interrupts[0].ring_state.device == device &&
               interrupts[0].ring_state.retained_data.size == length);
        fake.halt_stuck = false;
        assert(xhci_stop(&xhci) == 0);
        assert(!interrupts[0].pending_trb && !interrupts[0].ring_state.device);
        faults++;
      }

  struct xhci_device_s *device = prepare(3u, 0);
  assert(open_periodic(0, device, 1, 8, 1, 0, 1) == 0);
  select_configuration(device);
  submit(0, 0, 8); report(0, 13, 1);
  size_t done;
  assert(xhci_interrupt_poll(&interrupts[0], &done) == -EIO && !done);
  retire(device);
  faults++;
}

static unsigned int event_reads;
static unsigned int flood_mode;
static uint64_t flood_elapsed;

static void flood_invalidate(void *arg, const void *address, size_t length)
{
  fake_invalidate(arg, address, length);
  uintptr_t a = (uintptr_t)address;
  if (a < (uintptr_t)event_ring || a >= (uintptr_t)(event_ring + XHCI_DEFAULT_EVENT_TRBS))
    { return; }
  if (flood_mode == 1u && event_reads)
    {
      /* Every synchronous iteration must account for time even when all
       * consumed events belong to interrupt endpoints.
       */
      assert(fake.elapsed_us == flood_elapsed + 100u);
    }
  flood_elapsed = fake.elapsed_us;
  emit_event(0, flood_mode == 2u ? 34u : 32u,
                periodic[0].slot, periodic[0].id);
  event_reads++;
}

static void check_bounds_and_retirement(void)
{
  for (unsigned int consumer = 0; consumer < 3u; consumer++)
    {
      struct xhci_device_s *device = prepare(3u, 0);
      assert(open_periodic(0, device, 0x81, 8, 1, 0, 1) == 0);
      select_configuration(device);
      submit(0, 0, 8);
      event_reads = 0;
      flood_mode = consumer == 2u ? 2u : 1u;
      flood_elapsed = fake.elapsed_us;
      xhci.io.invalidate_dcache = flood_invalidate;
      size_t done = 99u;
      if (consumer == 0)
        {
          fake.command_omit_type = 23u;
          assert(xhci_noop(&xhci) == -ETIMEDOUT);
          assert(fake.elapsed_us == flood_elapsed); /* Callback tracked final iteration. */
          assert(event_reads == 50001u && xhci.command_fault);
        }
      else if (consumer == 1u)
        {
          struct xhci_setup_s setup = { .request_type = 0x80, .request = 6, .length = 18 };
          struct xhci_dma_buffer_s data = { scratch, fake_bus(scratch), sizeof(scratch) };
          fake.omit_control_status = true;
          assert(xhci_device_control(device, &setup, &data, &done) == -ETIMEDOUT);
          assert(!done && event_reads == 10001u);
        }
      else
        {
          uint64_t elapsed = fake.elapsed_us;
          assert(xhci_interrupt_poll(&interrupts[0], &done) == -EAGAIN && !done);
          assert(event_reads == xhci.event_count && fake.elapsed_us == elapsed);
        }
      xhci.io.invalidate_dcache = fake_invalidate;
      assert(interrupts[0].pending && interrupts[0].ring_state.retained_data.size == 8);
      assert(xhci_stop(&xhci) == 0);
      assert(!interrupts[0].pending && !interrupts[0].pending_trb);
      faults++;
    }
  for (unsigned int kind = 0; kind < 6u; kind++)
    {
      struct xhci_device_s *device = prepare(3u, 0);
      if (kind < 3u)
        {
          fake.command_fail_type = kind == 0u ? 12u : 0;
          fake.command_omit_type = kind == 1u ? 12u : 0;
          fake.bad_completion = kind == 2u;
          assert(open_periodic(0, device, 0x81, 8, 1, 0, 1) ==
                   (kind == 1u ? -ETIMEDOUT : -EIO));
          assert(interrupts[0].ring_state.device == device &&
                 !interrupts[0].ring_state.running && xhci.command_fault);
        }
      else
        {
          assert(open_periodic(0, device, 0x81, 8, 1, 0, 1) == 0);
          select_configuration(device);
          submit(0, 0, 8);
          fake.command_fail_type = kind == 3u ? 10u : 0;
          fake.command_omit_type = kind == 4u ? 10u : 0;
          fake.bad_completion = kind == 5u;
          assert(xhci_device_close(device) == (kind == 4u ? -ETIMEDOUT : -EIO));
          assert(interrupts[0].pending &&
                 interrupts[0].ring_state.retained_data.size == 8);
        }
      fake.bad_completion = false;
      fake.halt_stuck = true;
      assert(xhci_stop(&xhci) == -ETIMEDOUT);
      assert(interrupts[0].ring_state.device == device);
      fake.halt_stuck = false;
      assert(xhci_stop(&xhci) == 0);
      assert(!interrupts[0].ring_state.device && !interrupts[0].pending);
      faults++;
    }
}

void xhci_interrupt_basic_tests(void)
{
  check_speeds_intervals();
  check_interleaved();
  check_rejections();
  check_multiple_slots();
  check_faults();
  check_bounds_and_retirement();
}

#ifndef XHCI_INTERRUPT_NO_MAIN
int main(void)
{
  xhci_interrupt_basic_tests();
  printf("xHCI interrupt passed: %u sessions, %u contexts, %u submitted TDs/"
         "%u reports, %u faults, %u rejections; NAK leases, bounded poll/waits, "
         "interleaved event routing and failed-close/Halt retention verified.\n",
         sessions, configurations, submissions, reports, faults, rejections);
  return 0;
}
#endif
