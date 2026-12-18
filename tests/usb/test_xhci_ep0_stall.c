/****************************************************************************
 * tests/usb/test_xhci_ep0_stall.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define main xhci_base_tests_main
#include "test_xhci.c"
#undef main

static unsigned int successes;
static unsigned int faults;
static unsigned int rejections;
static unsigned int resumed_controls;
static unsigned int resumed_bulk;

/* topology: root, single-TT, multi-TT, inherited single/multi-TT. */
static struct xhci_device_s *prepare(unsigned int topology, unsigned int speed,
                                      bool child)
{
  struct xhci_device_s *device;
  struct xhci_device_workspace_s w;
  if (topology == 0)
    {
      start_bulk_root(speed);
      device = &xhci.default_device;
    }
  else
    {
      open_root_hub(3u, topology == 2u || topology == 4u, 31u, 2u);
      memset(bulk_endpoints, 0, sizeof(bulk_endpoints));
      select_configuration(&xhci.default_device);
      device = open_child(0u, &xhci.default_device, 17u,
                            topology >= 3u ? 1u : speed);
      if (topology >= 3u)
        {
          assert(xhci_device_configure_hub(device, 4u, false, 0) == 0);
          select_configuration(device);
          device = open_child(1u, device, 3u, speed);
        }
    }
  if (speed == 1u || speed == 3u)
    {
      open_bulk(0u, device, 0x8fu);
      open_bulk(1u, device, 1u);
    }
  select_configuration(device);
  if (child)
    {
      assert(xhci_device_configure_hub(device, 4u, false, 0) == 0);
      open_child(3u, device, 2u, 2u);
    }
  init_device_workspace(7u, &w);
  assert(xhci_device_open(&xhci, &devices[7], &w, 2u, 1u, 8u) == 0);
  return device;
}

static void issue_stall(struct xhci_device_s *device, unsigned int stage,
                          size_t length, bool in, unsigned int prefix)
{
  size_t done;
  for (unsigned int i = 0; i < prefix; i++)
    {
      transfer_device(device, 0, i * 3u + 1u); /* Three TRBs each. */
    }
  struct xhci_setup_s setup =
    { .request_type = in ? 0xa1u : 0x21u, .request = 0xfeu,
      .index = 9u, .length = length };
  struct xhci_dma_buffer_s dma =
    { device_data[0], fake_bus(device_data[0]), sizeof(device_data[0]) };
  fake.transfer_stall = true;
  fake.control_stall_stage = stage;
  assert(xhci_device_control(device, &setup, length ? &dma : NULL, &done) == -EPIPE);
  assert(!done && !device->ep0_running && device->ep0_stalled);
  assert(!device->ep0_recovery_failed && device->retained_data.size == length);
  assert((fake.devices[device->slot_id].output[8] & 7u) == 2u);
  assert(fake.devices[device->slot_id].protocol_stall);
  fake.transfer_stall = false;
  fake.ep0_target = device;
  fake.ep0_retained = length;
  memcpy(fake.ep0_ring_before, device->workspace.ep0_ring.cpu,
         sizeof(fake.ep0_ring_before));
}

static void check_success(unsigned int topology, unsigned int speed,
                            unsigned int stage, size_t length, bool in,
                            unsigned int prefix)
{
  struct xhci_device_s *device = prepare(topology, speed, false);
  issue_stall(device, stage, length, in, prefix);
  struct xhci_bulk_endpoint_s saved_bulk[2];
  memcpy(saved_bulk, bulk_endpoints, sizeof(saved_bulk));
  uint32_t saved_context[XHCI_DEVICE_CONTEXT_SIZE / 4u];
  uint32_t other_context[XHCI_DEVICE_CONTEXT_SIZE / 4u];
  struct xhci_trb_s other_ring[XHCI_DEFAULT_EP0_TRBS];
  memcpy(saved_context, device->workspace.device_context.cpu, sizeof(saved_context));
  memcpy(other_context, devices[7].workspace.device_context.cpu, sizeof(other_context));
  memcpy(other_ring, devices[7].workspace.ep0_ring.cpu, sizeof(other_ring));
  unsigned int setups = fake.devices[device->slot_id].setup_count;
  assert(xhci_device_clear_ep0_stall(device) == 0);
  assert(device->ep0_running && !device->ep0_stalled && !device->ep0_recovering &&
         !device->ep0_recovery_failed && !device->retained_data.size);
  assert(device->ep0_index == 0 && device->ep0_cycle == 1u);
  assert(fake.ep0_initialized && fake.ep0_dequeued &&
         fake.ep0_reset_commands == 1u && fake.ep0_dequeue_commands == 1u);
  assert(fake.ep0_steps == (topology ? 4u : 2u));
  assert(fake.ep0_tt_requests == (topology ? 2u : 0));
  assert(fake.devices[device->slot_id].protocol_stall &&
         fake.devices[device->slot_id].setup_count == setups);
  assert(device->configuration == 1u); /* No retry, class fallback or reconfigure. */
  assert(!memcmp(saved_bulk, bulk_endpoints, sizeof(saved_bulk)));
  assert(!memcmp(other_context, devices[7].workspace.device_context.cpu, sizeof(other_context)));
  assert(!memcmp(other_ring, devices[7].workspace.ep0_ring.cpu, sizeof(other_ring)));
  uint32_t *output = device->workspace.device_context.cpu;
  for (unsigned int i = 0; i < XHCI_DEVICE_CONTEXT_SIZE / 4u; i++)
    {
      if (i != 8u && i != 10u && i != 11u) { assert(output[i] == saved_context[i]); }
    }
  assert(output[8] == 3u);
  /* The pipe stays Stopped until a new explicit Setup, which clears the
   * device's protocol STALL. Both endpoints retain their previous state.
   */
  for (unsigned int i = 0; i < 65u; i++)
    {
      transfer_device(device, 0, i);
      transfer_device(&devices[7], 7, i);
      resumed_controls += 2u;
      if (bulk_endpoints[0].device)
        {
          bulk_round(&bulk_endpoints[0], 0, 63u, i % 5u == 0);
          bulk_round(&bulk_endpoints[1], 1, 64u, false);
          resumed_bulk += 2u;
        }
    }
  assert(!fake.devices[device->slot_id].protocol_stall);
  unsigned int writes = fake.mmio_writes;
  assert(xhci_device_clear_ep0_stall(device) == -EINVAL);
  assert(fake.mmio_writes == writes);
  assert(xhci_device_close(device) == 0 && !device->controller);
  assert(xhci_stop(&xhci) == 0);
  successes++;
}

static void check_failure(unsigned int topology, unsigned int stage,
                            unsigned int point, unsigned int mode)
{
  struct xhci_device_s *device = prepare(topology, 1u, false);
  issue_stall(device, stage, 1u, true, 10u); /* GET_MAX_LUN, crosses Link. */
  unsigned int steps = topology ? 4u : 2u;
  bool command = point == 1u || point == steps;
  fake.ep0_fail_at = point;
  fake.ep0_fail_mode = mode;
  int expected = mode == 3u || (!command && mode == 2u) ? -ETIMEDOUT :
                 !command && mode == 0 ? -EPIPE : -EIO;
  assert(xhci_device_clear_ep0_stall(device) == expected);
  assert(device->ep0_stalled && !device->ep0_running && !device->ep0_recovering &&
         device->ep0_recovery_failed && device->retained_data.size == 1u);
  assert(fake.ep0_steps == point && !fake.ep0_initialized);
  assert(!memcmp(fake.ep0_ring_before, device->workspace.ep0_ring.cpu,
                 sizeof(fake.ep0_ring_before)));
  assert(xhci.command_fault == command);
  struct xhci_device_s saved = *device;
  unsigned int writes = fake.mmio_writes;
  assert(xhci_device_clear_ep0_stall(device) == (command ? -EIO : -EUCLEAN));
  assert(!memcmp(&saved, device, sizeof(saved)) && fake.mmio_writes == writes);
  size_t done;
  struct xhci_setup_s setup = { .request_type = 0x80u, .length = 1u };
  struct xhci_dma_buffer_s held =
    { device_data[0], fake_bus(device_data[0]), sizeof(device_data[0]) };
  assert(xhci_device_control(device, &setup, &held, &done) ==
           (command ? -EIO : -ENODEV));
  assert(xhci_bulk_transfer(&bulk_endpoints[0], NULL, 0, &done) ==
           (command ? -EIO : -ENODEV));
  if (!command)
    {
      assert(xhci_device_control(&devices[7], &setup, &held, &done) == -EINVAL);
      struct xhci_dma_buffer_s alias = held;
      alias.cpu = device_data[6];
      assert(xhci_device_control(&devices[7], &setup, &alias, &done) == -EINVAL);
      alias = held; alias.bus = fake_bus(device_data[6]);
      assert(xhci_device_control(&devices[7], &setup, &alias, &done) == -EINVAL);
      transfer_device(&devices[7], 7, 1u);
    }
  else
    { assert(xhci_device_control(&devices[7], &setup, &held, &done) == -EIO); }
  fake.command_fail_type = 10u;
  assert(xhci_device_close(device) == -EIO);
  assert(device->controller == &xhci && device->retained_data.size == 1u);
  fake.halt_stuck = true;
  assert(xhci_stop(&xhci) == -ETIMEDOUT);
  assert(device->controller == &xhci && device->retained_data.size == 1u);
  fake.halt_stuck = false;
  assert(xhci_stop(&xhci) == 0 && !device->controller && !devices[7].controller);
  faults++;
}

static void check_rejections(void)
{
  assert(xhci_device_clear_ep0_stall(NULL) == -EINVAL);
  for (unsigned int mode = 0; mode < 7u; mode++)
    {
      struct xhci_device_s *device = prepare(0, 3u, false);
      struct xhci_setup_s setup = { .request_type = 0xa1u, .request = 0xfeu, .length = 1u };
      struct xhci_dma_buffer_s dma =
        { device_data[0], fake_bus(device_data[0]), sizeof(device_data[0]) };
      size_t done;
      fake.transfer_stall = mode <= 4u;
      fake.bad_completion = mode == 0u;
      fake.control_event_data = mode == 1u || mode == 5u;
      fake.data_slot_override = mode == 2u ? 32u : 0;
      fake.data_endpoint_override = mode == 3u ? 2u : 0;
      fake.omit_control_status = mode == 4u || mode == 6u;
      int expected = mode == 0u || mode == 1u || mode == 5u ? -EIO : -ETIMEDOUT;
      assert(xhci_device_control(device, &setup, &dma, &done) == expected);
      assert(!device->ep0_stalled && !device->ep0_running);
      unsigned int writes = fake.mmio_writes;
      assert(xhci_device_clear_ep0_stall(device) == -EINVAL);
      assert(fake.mmio_writes == writes && device->retained_data.size == 1u);
      assert(xhci_stop(&xhci) == 0);
      rejections++;
    }
  for (unsigned int state = 0; state < 8u; state++)
    {
      if (state == 2u) { continue; }
      struct xhci_device_s *device = prepare(0, 3u, false);
      issue_stall(device, 2u, 1u, true, 0);
      ((uint32_t *)device->workspace.device_context.cpu)[8] = state;
      unsigned int writes = fake.mmio_writes;
      assert(xhci_device_clear_ep0_stall(device) == -ENOTSUP);
      assert(fake.mmio_writes == writes && !fake.ep0_steps &&
             device->ep0_recovery_failed && device->retained_data.size == 1u);
      assert(xhci_device_clear_ep0_stall(device) == -EUCLEAN);
      assert(xhci_stop(&xhci) == 0);
      rejections++;
    }
  for (unsigned int mode = 0; mode < 12u; mode++)
    {
      struct xhci_device_s *device = prepare(4u, 1u, false);
      issue_stall(device, 3u, 1u, true, 0);
      int expected = -ENODEV;
      if (mode == 0u) { device->tt_slot = 33u; }
      if (mode == 1u) { device->tt_slot = 32u; }
      if (mode == 2u) { xhci.default_device.configuration = 0; }
      if (mode == 3u) { device->tt_port = 0; }
      if (mode == 4u) { device->tt_port = 32u; }
      if (mode == 5u) { device->tt_multi = false; }
      if (mode == 6u) { ((uint32_t *)device->workspace.device_context.cpu)[3] &= ~0xffu; expected = -EPROTO; }
      if (mode == 7u) { ((uint32_t *)device->workspace.device_context.cpu)[3] |= 0x80u; expected = -EPROTO; }
      if (mode == 8u) { device->parent->ep0_running = false; }
      if (mode == 9u) { device->bulk_recovery_failed = true; }
      if (mode == 10u) { device->ep0_recovering = true; expected = -EBUSY; }
      if (mode == 11u) { xhci.command_fault = true; expected = -EIO; }
      struct xhci_device_s saved = *device;
      unsigned int writes = fake.mmio_writes;
      assert(xhci_device_clear_ep0_stall(device) == expected);
      assert(fake.mmio_writes == writes && !fake.ep0_steps &&
             !memcmp(&saved, device, sizeof(saved)));
      device->ep0_recovering = false;
      assert(xhci_stop(&xhci) == 0);
      rejections++;
    }
  struct xhci_device_s *device = prepare(1u, 1u, true);
  issue_stall(device, 2u, 1u, true, 0);
  size_t done;
  struct xhci_setup_s setup = { .request_type = 0x80u, .length = 1u };
  struct xhci_dma_buffer_s dma =
    { device_data[3], fake_bus(device_data[3]), sizeof(device_data[3]) };
  assert(xhci_device_control(&devices[3], &setup, &dma, &done) == -ENODEV);
  struct xhci_device_s copy = *device;
  unsigned int writes = fake.mmio_writes;
  assert(xhci_device_clear_ep0_stall(&copy) == -ENODEV);
  assert(fake.mmio_writes == writes);
  assert(xhci_device_clear_ep0_stall(device) == 0);
  transfer_device(&devices[3], 3, 1u);
  assert(xhci_stop(&xhci) == 0);
  rejections++;
}

int main(void)
{
  for (unsigned int speed = 1; speed <= 5u; speed++)
    for (unsigned int stage = 1; stage <= 3u; stage++)
      for (unsigned int in = 0; in < 2u; in++)
        { check_success(0, speed, stage, in ? 1u : 18u, in, speed * 3u + stage); }
  for (unsigned int topology = 1; topology <= 4u; topology++)
    for (unsigned int speed = 1; speed <= 2u; speed++)
      for (unsigned int stage = 1; stage <= 3u; stage++)
        for (unsigned int in = 0; in < 2u; in++)
          { check_success(topology, speed, stage, in ? 1u : 18u, in, 10u); }
  for (unsigned int prefix = 0; prefix < 31u; prefix++)
    { check_success(0, 3u, 2u, 1u, true, prefix); }
  for (unsigned int topology = 0; topology <= 4u; topology++)
    for (unsigned int stage = 1; stage <= 3u; stage += 2u)
      { check_success(topology, 1u, stage, 0, true, 10u); }
  for (unsigned int topology = 0; topology <= 4u; topology++)
    for (unsigned int stage = 1; stage <= 3u; stage++)
      for (unsigned int point = 1; point <= (topology ? 4u : 2u); point++)
        for (unsigned int mode = 0; mode < 8u; mode++)
          {
            if (mode >= 4u && topology && (point == 2u || point == 3u)) { continue; }
            check_failure(topology, stage, point, mode);
          }
  check_rejections();
  printf("xHCI EP0 STALL recovery passed: %u successful sessions, %u resumed "
         "controls/%u bulk TDs, %u transition faults, %u rejection cases; "
         "stage/TT/dequeue retirement/quarantine verified.\n",
         successes, resumed_controls, resumed_bulk, faults, rejections);
  return 0;
}
