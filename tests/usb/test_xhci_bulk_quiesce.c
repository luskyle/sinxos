/****************************************************************************
 * tests/usb/test_xhci_bulk_quiesce.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define main xhci_base_tests_main
#include "test_xhci.c"
#undef main

static uint8_t quiesce_scratch[64] __attribute__((aligned(64)));
static struct xhci_trb_s saved_rings[2][XHCI_DEFAULT_EP0_TRBS];
static struct xhci_bulk_endpoint_s saved_endpoints[2];
static unsigned int sessions;
static unsigned int faults;
static unsigned int rejections;
static unsigned int resumed;

static void observe(struct xhci_bulk_endpoint_s *ep)
{
  fake.recovery_target = ep;
  fake.recovery_retained = ep->retained_data.size;
  fake.recovery_steps = 0;
  fake.recovery_ring_initialized = false;
  memcpy(fake.recovery_ring_before, ep->ring.cpu, sizeof(fake.recovery_ring_before));
}

/* Initial state: healthy, partially executed/timeout, halted, stopped.
 * The two class pipes have independent DMA buffers and opaque cached TDs.
 */
static struct xhci_device_s *prepare(unsigned int topology, bool full_speed,
                                      unsigned int first, unsigned int second,
                                      unsigned int prefix)
{
  struct xhci_device_s *device;
  struct xhci_device_workspace_s w;
  if (!topology)
    {
      start_bulk_root(full_speed ? 1u : 3u);
      device = &xhci.default_device;
    }
  else
    {
      open_root_hub(3u, topology == 2u || topology == 4u, 31u, 2u);
      memset(bulk_endpoints, 0, sizeof(bulk_endpoints));
      memset(bulk_rings, 0xa5, sizeof(bulk_rings));
      select_configuration(&xhci.default_device);
      device = open_child(0u, &xhci.default_device, 17u, 1u);
      if (topology >= 3u)
        {
          assert(xhci_device_configure_hub(device, 4u, false, 0) == 0);
          select_configuration(device);
          device = open_child(1u, device, 3u, 1u);
        }
    }
  open_bulk(0u, device, 0x8fu);
  open_bulk(1u, device, 1u);
  select_configuration(device);
  init_device_workspace(7u, &w);
  assert(xhci_device_open(&xhci, &devices[7], &w, 2u, 1u, 8u) == 0);
  unsigned int initial[2] = { first, second };
  for (unsigned int row = 0; row < 2u; row++)
    for (unsigned int i = 0; i < prefix; i++)
      { bulk_round(&bulk_endpoints[row], row, 63u, false); }
  for (unsigned int row = 0; row < 2u; row++)
    {
      struct xhci_bulk_endpoint_s *ep = &bulk_endpoints[row];
      if (initial[row])
        {
          struct xhci_dma_buffer_s data =
            { bulk_payload[row], fake_bus(bulk_payload[row]), sizeof(bulk_payload[row]) };
          for (unsigned int i = 0; i < 128u; i++)
            { bulk_payload[row][i] = row ? (uint8_t)(device->slot_id ^ ep->id ^ i) : 0xccu; }
          fake.defer_bulk = initial[row] != 2u;
          fake.bulk_completion = initial[row] == 2u ? 6u : 0;
          size_t done;
          assert(xhci_bulk_transfer(ep, &data, 128u, &done) ==
                   (initial[row] == 2u ? -EPIPE : -ETIMEDOUT));
          assert(!done && !ep->running && ep->retained_data.size == 128u);
          if (initial[row] == 3u)
            { fake.devices[device->slot_id].output[ep->id * 8u] = 3u; }
          fake.bulk_completion = 0;
        }
      saved_endpoints[row] = *ep;
      memcpy(saved_rings[row], ep->ring.cpu, sizeof(saved_rings[row]));
    }
  /* Do not advance either pending TD until BOTH pipes have been stopped. */
  fake.defer_bulk = true;
  fake.bot_target = device;
  return device;
}

static void retained(unsigned int row)
{
  struct xhci_bulk_endpoint_s *ep = &bulk_endpoints[row];
  assert(ep->device == saved_endpoints[row].device && !ep->running &&
         !ep->recovering && !ep->recovery_failed);
  assert(ep->index == saved_endpoints[row].index && ep->cycle == saved_endpoints[row].cycle);
  assert(!memcmp(&ep->retained_data, &saved_endpoints[row].retained_data,
                 sizeof(ep->retained_data)));
  assert(!memcmp(saved_rings[row], ep->ring.cpu, sizeof(saved_rings[row])));
  assert(!fake.recovery_ring_initialized && !fake.drop_endpoint_commands &&
         !fake.readd_endpoint_commands && !fake.clear_halt_requests &&
         !fake.endpoint_status_requests && !fake.clear_tt_requests);
  struct fake_bulk_s *b = &fake.devices[ep->device->slot_id].bulk[ep->id];
  if (b->pending) { assert(b->pending_remaining == 64u); }
}

static void check_success(unsigned int topology, bool full_speed,
                            unsigned int first, unsigned int second,
                            unsigned int order, unsigned int prefix)
{
  struct xhci_device_s *device = prepare(topology, full_speed, first, second, prefix);
  uint32_t other_context[XHCI_DEVICE_CONTEXT_SIZE / 4u];
  struct xhci_trb_s other_ring[XHCI_DEFAULT_EP0_TRBS];
  uint32_t context[XHCI_DEVICE_CONTEXT_SIZE / 4u];
  memcpy(other_context, devices[7].workspace.device_context.cpu, sizeof(other_context));
  memcpy(other_ring, devices[7].workspace.ep0_ring.cpu, sizeof(other_ring));
  memcpy(context, device->workspace.device_context.cpu, sizeof(context));
  unsigned int setups = fake.devices[device->slot_id].setup_count;
  unsigned int initial[2] = { first, second };
  for (unsigned int step = 0; step < 2u; step++)
    {
      unsigned int row = step ^ order;
      struct xhci_bulk_endpoint_s *ep = &bulk_endpoints[row];
      observe(ep);
      assert(xhci_bulk_quiesce(ep) == 0);
      assert(fake.recovery_steps == (initial[row] == 3u ? 0 : 1u));
      assert((fake.devices[device->slot_id].output[ep->id * 8u] & 7u) == 3u);
      retained(row);
      unsigned int writes = fake.mmio_writes;
      struct xhci_bulk_endpoint_s saved = *ep;
      assert(xhci_bulk_quiesce(ep) == 0);
      assert(fake.mmio_writes == writes && !memcmp(&saved, ep, sizeof(saved)));
      size_t done;
      assert(xhci_bulk_transfer(ep, NULL, 0, &done) == -ENODEV && !done);
      assert(fake.mmio_writes == writes);
    }
  assert(fake.devices[device->slot_id].setup_count == setups);
  assert(fake.stop_endpoint_commands == (first <= 1u ? 1u : 0) + (second <= 1u ? 1u : 0));
  assert(fake.reset_endpoint_commands == (first == 2u ? 1u : 0) + (second == 2u ? 1u : 0));
  for (unsigned int i = 0; i < XHCI_DEVICE_CONTEXT_SIZE / 4u; i++)
    {
      if (i != bulk_endpoints[0].id * 8u && i != bulk_endpoints[1].id * 8u)
        { assert(((uint32_t *)device->workspace.device_context.cpu)[i] == context[i]); }
    }
  assert(!memcmp(other_context, devices[7].workspace.device_context.cpu, sizeof(other_context)));
  assert(!memcmp(other_ring, devices[7].workspace.ep0_ring.cpu, sizeof(other_ring)));
  fake.defer_bulk = false; /* Old TDs would now progress if a pipe still ran. */
  fake_delay_us(&fake, 100000u);
  assert(fake.late_bulk_bytes == 0);
  for (unsigned int row = 0; row < 2u; row++) { retained(row); }
  struct xhci_setup_s reset =
    { .request_type = 0x21u, .request = 0xffu, .index = 9u };
  size_t done;
  assert(xhci_device_control(device, &reset, NULL, &done) == 0 && !done);
  assert(fake.class_reset_requests == 1u && !fake.class_clear_requests);
  fake_delay_us(&fake, 100000u);
  assert(!fake.late_bulk_bytes);
  /* Quiesce does not release either old buffer to another EP0. */
  struct xhci_setup_s get = { .request_type = 0x80u, .length = 1u };
  for (unsigned int row = 0; row < 2u; row++)
    if (initial[row])
      {
        struct xhci_dma_buffer_s held = saved_endpoints[row].retained_data;
        assert(xhci_device_control(&devices[7], &get, &held, &done) == -EINVAL);
        held.cpu = device_data[7];
        assert(xhci_device_control(&devices[7], &get, &held, &done) == -EINVAL);
        held = saved_endpoints[row].retained_data;
        held.bus = fake_bus(device_data[7]);
        assert(xhci_device_control(&devices[7], &get, &held, &done) == -EINVAL);
      }
  transfer_device(&devices[7], 7u, 11u);
  struct xhci_dma_buffer_s scratch =
    { quiesce_scratch, fake_bus(quiesce_scratch), sizeof(quiesce_scratch) };
  for (unsigned int row = 0; row < 2u; row++) /* IN -> OUT */
    {
      struct xhci_bulk_endpoint_s *ep = &bulk_endpoints[row];
      observe(ep);
      assert(xhci_bulk_reset(ep, &scratch) == 0);
      assert(ep->running && !ep->retained_data.size);
      assert(!fake.devices[device->slot_id].bulk[ep->id].pending);
      assert(fake.class_clear_requests == row + 1u && !fake.late_bulk_bytes);
      if (!row)
        {
          assert(!bulk_endpoints[1].running);
          assert(!memcmp(saved_rings[1], bulk_endpoints[1].ring.cpu, sizeof(saved_rings[1])));
          assert(bulk_endpoints[1].retained_data.size == saved_endpoints[1].retained_data.size);
        }
    }
  fake_delay_us(&fake, 100000u);
  assert(!fake.late_bulk_bytes && device->configuration == 1u);
  for (unsigned int i = 0; i < 65u; i++)
    {
      bulk_round(&bulk_endpoints[0], 0, 63u, i % 5u == 0);
      bulk_round(&bulk_endpoints[1], 1u, 64u, false);
      resumed += 2u;
    }
  assert(xhci_device_close(device) == 0);
  assert(!bulk_endpoints[0].device && !bulk_endpoints[1].device);
  assert(xhci_stop(&xhci) == 0);
  sessions++;
}

static void check_fault(unsigned int topology, unsigned int initial,
                          unsigned int row, unsigned int mode)
{
  struct xhci_device_s *device = prepare(topology, false, initial, initial, 31u);
  if (row)
    {
      observe(&bulk_endpoints[0]);
      assert(xhci_bulk_quiesce(&bulk_endpoints[0]) == 0);
    }
  struct xhci_bulk_endpoint_s *ep = &bulk_endpoints[row];
  observe(ep);
  fake.recovery_fail_at = 1u;
  fake.recovery_fail_mode = mode;
  assert(xhci_bulk_quiesce(ep) == (mode == 3u ? -ETIMEDOUT : -EIO));
  assert(!ep->running && !ep->recovering && ep->recovery_failed &&
         device->bulk_recovery_failed && xhci.command_fault);
  assert(fake.recovery_steps == 1u && !fake.class_reset_requests && !fake.class_clear_requests);
  assert(!fake.drop_endpoint_commands && !fake.clear_tt_requests);
  for (unsigned int i = 0; i < 2u; i++)
    {
      assert(!memcmp(saved_rings[i], bulk_endpoints[i].ring.cpu, sizeof(saved_rings[i])));
      assert(!memcmp(&saved_endpoints[i].retained_data, &bulk_endpoints[i].retained_data,
                     sizeof(ep->retained_data)));
    }
  unsigned int writes = fake.mmio_writes;
  size_t done;
  assert(xhci_bulk_quiesce(ep) == -EIO);
  assert(xhci_bulk_quiesce(&bulk_endpoints[row ^ 1u]) == -EIO);
  assert(xhci_bulk_transfer(&bulk_endpoints[row ^ 1u], NULL, 0, &done) == -EIO);
  struct xhci_dma_buffer_s scratch =
    { quiesce_scratch, fake_bus(quiesce_scratch), sizeof(quiesce_scratch) };
  assert(xhci_bulk_reset(ep, &scratch) == -EIO);
  assert(fake.mmio_writes == writes);
  fake.command_fail_type = 10u;
  assert(xhci_device_close(device) == -EIO && ep->device == device);
  fake.halt_stuck = true;
  assert(xhci_stop(&xhci) == -ETIMEDOUT && ep->device == device);
  assert(ep->retained_data.size == saved_endpoints[row].retained_data.size);
  fake.halt_stuck = false;
  assert(xhci_stop(&xhci) == 0 && !ep->device && !bulk_endpoints[row ^ 1u].device);
  faults++;
}

static void check_rejections(void)
{
  assert(xhci_bulk_quiesce(NULL) == -EINVAL);
  rejections++;
  for (unsigned int mode = 0; mode < 13u; mode++)
    {
      struct xhci_device_s *device = prepare(4u, true, 1u, 2u, 0);
      struct xhci_bulk_endpoint_s *ep = &bulk_endpoints[0];
      struct xhci_bulk_endpoint_s copy = *ep;
      int expected = -ENODEV;
      if (!mode) { ep = &copy; }
      if (mode == 1u) { ep->device = NULL; }
      if (mode == 2u) { ep->id = 1u; }
      if (mode == 3u) { ep->id = 32u; }
      if (mode == 4u) { device->configuration = 0; }
      if (mode == 5u) { xhci.running = false; }
      if (mode == 6u) { device->parent->ep0_running = false; }
      if (mode == 7u) { device->ep0_running = false; }
      if (mode == 8u) { ep->recovering = true; expected = -EBUSY; }
      if (mode == 9u) { ep->recovery_failed = true; expected = -EUCLEAN; }
      if (mode == 10u) { device->bulk_recovery_failed = true; expected = -EUCLEAN; }
      if (mode == 11u) { xhci.command_fault = true; expected = -EIO; }
      if (mode == 12u) { device->parent->ep0_recovery_failed = true; }
      struct xhci_bulk_endpoint_s saved = *ep;
      unsigned int writes = fake.mmio_writes;
      assert(xhci_bulk_quiesce(ep) == expected);
      assert(!memcmp(&saved, ep, sizeof(saved)) && fake.mmio_writes == writes);
      /* Undo fixture corruption only to allow ordinary teardown. */
      bulk_endpoints[0].device = device;
      bulk_endpoints[0].id = saved_endpoints[0].id;
      xhci.running = true;
      assert(xhci_stop(&xhci) == 0);
      rejections++;
    }
  for (unsigned int state = 0; state < 8u; state++)
    {
      if (state >= 1u && state <= 3u) { continue; }
      struct xhci_device_s *device = prepare(0, false, 1u, 1u, 0);
      struct xhci_bulk_endpoint_s *ep = &bulk_endpoints[0];
      fake.devices[device->slot_id].output[ep->id * 8u] = state;
      unsigned int writes = fake.mmio_writes;
      assert(xhci_bulk_quiesce(ep) == (state ? -ENOTSUP : -ENODEV));
      assert(fake.mmio_writes == writes && ep->recovery_failed && !ep->running &&
             device->bulk_recovery_failed && ep->retained_data.size == 128u);
      assert(xhci_bulk_quiesce(&bulk_endpoints[1]) == -EUCLEAN);
      assert(xhci_bulk_quiesce(ep) == -EUCLEAN);
      assert(xhci_stop(&xhci) == 0);
      rejections++;
    }
}

static void check_pipe_fault(unsigned int topology, unsigned int row,
                               unsigned int point, unsigned int mode)
{
  struct xhci_device_s *device = prepare(topology, true, 2u, 2u, 31u);
  for (unsigned int i = 0; i < 2u; i++)
    {
      observe(&bulk_endpoints[i]);
      assert(xhci_bulk_quiesce(&bulk_endpoints[i]) == 0);
    }
  fake.defer_bulk = false;
  struct xhci_setup_s reset =
    { .request_type = 0x21u, .request = 0xffu, .index = 9u };
  size_t done;
  assert(xhci_device_control(device, &reset, NULL, &done) == 0);
  struct xhci_dma_buffer_s scratch =
    { quiesce_scratch, fake_bus(quiesce_scratch), sizeof(quiesce_scratch) };
  if (row)
    {
      observe(&bulk_endpoints[0]);
      assert(xhci_bulk_reset(&bulk_endpoints[0], &scratch) == 0);
    }
  struct xhci_bulk_endpoint_s *ep = &bulk_endpoints[row];
  observe(ep);
  unsigned int steps = topology ? 5u : 4u;
  bool control = point > 1u && point < steps;
  fake.recovery_fail_at = point;
  fake.recovery_fail_mode = mode;
  int expected = mode == 3u || (control && mode == 2u) ? -ETIMEDOUT :
                 control && mode == 0 ? -EPIPE : -EIO;
  assert(xhci_bulk_reset(ep, &scratch) == expected);
  assert(device->bulk_recovery_failed && ep->recovery_failed &&
         !ep->running && ep->retained_data.size == 128u);
  assert(xhci.command_fault == !control);
  assert(fake.class_reset_requests == 1u && !fake.late_bulk_bytes);
  if (!row)
    {
      assert(!bulk_endpoints[1].running && bulk_endpoints[1].retained_data.size == 128u);
      assert(!memcmp(saved_rings[1], bulk_endpoints[1].ring.cpu, sizeof(saved_rings[1])));
    }
  else { assert(!bulk_endpoints[0].retained_data.size); }
  unsigned int writes = fake.mmio_writes;
  int rejected = control ? -EUCLEAN : -EIO;
  assert(xhci_bulk_reset(ep, &scratch) == rejected);
  assert(xhci_bulk_quiesce(&bulk_endpoints[row ^ 1u]) == rejected);
  assert(xhci_bulk_transfer(&bulk_endpoints[row ^ 1u], NULL, 0, &done) ==
           (control ? -ENODEV : -EIO));
  assert(writes == fake.mmio_writes);
  fake.command_fail_type = 10u;
  assert(xhci_device_close(device) == -EIO && ep->retained_data.size == 128u);
  fake.halt_stuck = true;
  assert(xhci_stop(&xhci) == -ETIMEDOUT && ep->retained_data.size == 128u);
  fake.halt_stuck = false;
  assert(xhci_stop(&xhci) == 0 && !ep->device && !bulk_endpoints[row ^ 1u].device);
  faults++;
}

static void check_class_fault(unsigned int topology, unsigned int mode)
{
  struct xhci_device_s *device = prepare(topology, true, 1u, 1u, 31u);
  for (unsigned int i = 0; i < 2u; i++)
    {
      observe(&bulk_endpoints[i]);
      assert(xhci_bulk_quiesce(&bulk_endpoints[i]) == 0);
    }
  fake.defer_bulk = false;
  fake.transfer_stall = mode == 0;
  fake.bad_completion = mode == 1u;
  fake.omit_control_status = mode == 2u;
  struct xhci_setup_s reset =
    { .request_type = 0x21u, .request = 0xffu, .index = 9u };
  size_t done;
  assert(xhci_device_control(device, &reset, NULL, &done) ==
           (mode == 0 ? -EPIPE : mode == 1u ? -EIO : -ETIMEDOUT));
  assert(!device->ep0_running && fake.class_reset_requests == 1u);
  struct xhci_dma_buffer_s scratch =
    { quiesce_scratch, fake_bus(quiesce_scratch), sizeof(quiesce_scratch) };
  for (unsigned int i = 0; i < 2u; i++)
    {
      retained(i);
      assert(xhci_bulk_reset(&bulk_endpoints[i], &scratch) == -ENODEV);
      assert(xhci_bulk_transfer(&bulk_endpoints[i], NULL, 0, &done) == -ENODEV);
    }
  assert(!fake.class_clear_requests && !fake.late_bulk_bytes);
  fake.halt_stuck = true;
  assert(xhci_stop(&xhci) == -ETIMEDOUT && bulk_endpoints[0].retained_data.size == 128u);
  fake.halt_stuck = false;
  assert(xhci_stop(&xhci) == 0 && !bulk_endpoints[0].device && !bulk_endpoints[1].device);
  faults++;
}

static void check_delayed_model(void)
{
  /* Positive control: an unquiesced timed-out TD really can do more DMA
   * without a doorbell. The same scheduler remains silent after quiesce.
   */
  prepare(0, false, 1u, 1u, 0);
  fake.defer_bulk = false;
  fake_delay_us(&fake, 1000u);
  assert(fake.late_bulk_bytes == 128u);
  assert(xhci_stop(&xhci) == 0);
}

static void check_repeated_recovery(unsigned int topology)
{
  struct xhci_device_s *device = prepare(topology, true, 0, 0, 0);
  struct xhci_dma_buffer_s scratch =
    { quiesce_scratch, fake_bus(quiesce_scratch), sizeof(quiesce_scratch) };
  for (unsigned int round = 0; round < 33u; round++)
    {
      fake.drop_endpoint_commands = fake.readd_endpoint_commands = 0;
      fake.clear_halt_requests = fake.endpoint_status_requests = fake.clear_tt_requests = 0;
      for (unsigned int row = 0; row < 2u; row++)
        {
          struct xhci_bulk_endpoint_s *ep = &bulk_endpoints[row];
          struct xhci_dma_buffer_s data =
            { bulk_payload[row], fake_bus(bulk_payload[row]), sizeof(bulk_payload[row]) };
          for (unsigned int i = 0; i < 128u; i++)
            { bulk_payload[row][i] = row ? (uint8_t)(device->slot_id ^ ep->id ^ i) : 0xccu; }
          fake.defer_bulk = row == round % 2u;
          fake.bulk_completion = fake.defer_bulk ? 0 : 6u;
          size_t done;
          assert(xhci_bulk_transfer(ep, &data, 128u, &done) ==
                   (fake.defer_bulk ? -ETIMEDOUT : -EPIPE));
          saved_endpoints[row] = *ep;
          memcpy(saved_rings[row], ep->ring.cpu, sizeof(saved_rings[row]));
        }
      fake.bulk_completion = 0;
      fake.defer_bulk = true;
      for (unsigned int step = 0; step < 2u; step++)
        {
          unsigned int row = step ^ (round % 2u);
          observe(&bulk_endpoints[row]);
          assert(xhci_bulk_quiesce(&bulk_endpoints[row]) == 0);
          retained(row);
        }
      fake.defer_bulk = false;
      fake_delay_us(&fake, 100000u);
      assert(!fake.late_bulk_bytes);
      struct xhci_setup_s reset =
        { .request_type = 0x21u, .request = 0xffu, .index = 9u };
      size_t done;
      assert(xhci_device_control(device, &reset, NULL, &done) == 0);
      for (unsigned int row = 0; row < 2u; row++)
        {
          observe(&bulk_endpoints[row]);
          assert(xhci_bulk_reset(&bulk_endpoints[row], &scratch) == 0);
        }
      assert(fake.class_reset_requests == round + 1u &&
             fake.class_clear_requests == 2u * (round + 1u));
      for (unsigned int i = 0; i < 65u; i++)
        {
          bulk_round(&bulk_endpoints[0], 0, 63u, false);
          bulk_round(&bulk_endpoints[1], 1u, 63u, false);
          resumed += 2u;
        }
      sessions++;
    }
  assert(xhci_device_close(device) == 0 && !bulk_endpoints[0].device);
  assert(xhci_stop(&xhci) == 0);
}

int main(void)
{
  check_delayed_model();
  check_repeated_recovery(0);
  check_repeated_recovery(4u);
  for (unsigned int topology = 0; topology <= 4u; topology++)
    for (unsigned int fs = 0; fs < (topology ? 1u : 2u); fs++)
      for (unsigned int first = 0; first < 4u; first++)
        for (unsigned int second = 0; second < 4u; second++)
          for (unsigned int order = 0; order < 2u; order++)
            { check_success(topology, fs, first, second, order, 31u); }
  for (unsigned int prefix = 0; prefix < 31u; prefix++)
    { check_success(0, false, 1u, 1u, 0, prefix); }
  for (unsigned int topology = 0; topology <= 4u; topology++)
    for (unsigned int initial = 1u; initial <= 2u; initial++)
      for (unsigned int row = 0; row < 2u; row++)
        for (unsigned int mode = 0; mode < 11u; mode++)
          { check_fault(topology, initial, row, mode); }
  for (unsigned int topology = 0; topology <= 4u; topology++)
    {
      for (unsigned int mode = 0; mode < 3u; mode++)
        { check_class_fault(topology, mode); }
      for (unsigned int row = 0; row < 2u; row++)
        for (unsigned int point = 1u; point <= (topology ? 5u : 4u); point++)
          for (unsigned int mode = 0; mode < 5u; mode++)
            {
              if (topology && point == 2u && mode == 4u) { continue; }
              check_pipe_fault(topology, row, point, mode);
            }
    }
  check_rejections();
  printf("xHCI bulk quiesce passed: %u paired sessions, %u resumed TDs, "
         "%u transition faults, %u rejections; delayed DMA, opaque-TD "
         "retention, class reset/IN/OUT order and failed-close/Halt verified.\n",
         sessions, resumed, faults, rejections);
  return 0;
}
