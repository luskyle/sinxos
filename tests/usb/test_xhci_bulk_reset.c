/****************************************************************************
 * tests/usb/test_xhci_bulk_reset.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Reuse the independent controller model; run explicit recovery scenarios.
 ****************************************************************************/

#define main xhci_base_tests_main
#include "test_xhci.c"
#undef main

static uint8_t reset_scratch[64] __attribute__((aligned(64)));
static unsigned int reset_successes;
static unsigned int reset_faults;
static unsigned int reset_rejections;
static unsigned int resumed_transfers;

static struct xhci_dma_buffer_s scratch_buffer(void)
{
  struct xhci_dma_buffer_s b =
    { reset_scratch, fake_bus(reset_scratch), sizeof(reset_scratch) };
  return b;
}

/* topology: root, single-TT, multi-TT, inherited single-TT, inherited multi-TT.
 * initial: healthy Running, incomplete Running, Halted, already Stopped.
 */
static struct xhci_bulk_endpoint_s *prepare_reset(unsigned int topology,
                                                  unsigned int initial,
                                                  unsigned int address,
                                                  bool full_speed)
{
  struct xhci_device_s *target;
  struct xhci_device_workspace_s w;
  size_t done;
  if (topology == 0)
    {
      start_bulk_root(full_speed ? 1u : 3u);
      target = &xhci.default_device;
    }
  else
    {
      bool multi = topology == 2u || topology == 4u;
      open_root_hub(3u, multi, 31u, 2u);
      memset(bulk_endpoints, 0, sizeof(bulk_endpoints));
      memset(bulk_rings, 0xa5, sizeof(bulk_rings));
      select_configuration(&xhci.default_device);
      target = open_child(0u, &xhci.default_device, 17u, 1u);
      if (topology >= 3u)
        {
          assert(xhci_device_configure_hub(target, 4u, false, 0) == 0);
          select_configuration(target);
          target = open_child(1u, target, 3u, 1u);
        }
    }
  open_bulk(0u, target, address);
  open_bulk(2u, target, address == 0x8fu ? 1u : 0x8fu);
  select_configuration(target);
  init_device_workspace(7u, &w);
  assert(xhci_device_open(&xhci, &devices[7], &w, 2u, 1u, 8u) == 0);
  open_bulk(1u, &devices[7], 0x82u);
  select_configuration(&devices[7]);
  bulk_round(&bulk_endpoints[0], 0, 1u, false);
  if (initial != 0)
    {
      struct xhci_dma_buffer_s data =
        { bulk_payload[0], fake_bus(bulk_payload[0]), sizeof(bulk_payload[0]) };
      for (unsigned int i = 0; i < 64u; i++)
        { bulk_payload[0][i] = target->slot_id ^ bulk_endpoints[0].id ^ i; }
      fake.bulk_completion = initial == 2u ? 6u : 0;
      fake.omit_control_status = initial != 2u;
      assert(xhci_bulk_transfer(&bulk_endpoints[0], &data, 64u, &done) ==
               (initial == 2u ? -EPIPE : -ETIMEDOUT));
      assert(done == 0 && !bulk_endpoints[0].running);
      if (initial == 3u)
        { fake.devices[target->slot_id].output[bulk_endpoints[0].id * 8u] = 3u; }
      fake.bulk_completion = 0; fake.omit_control_status = false;
    }
  fake.recovery_target = &bulk_endpoints[0];
  fake.recovery_retained = bulk_endpoints[0].retained_data.size;
  memcpy(fake.recovery_ring_before, bulk_endpoints[0].ring.cpu,
         sizeof(fake.recovery_ring_before));
  assert(fake.recovery_retained == (initial ? 64u : 0));
  return &bulk_endpoints[0];
}

static void check_reset_success(unsigned int topology, unsigned int initial,
                                  unsigned int address, bool full_speed)
{
  struct xhci_bulk_endpoint_s *ep =
    prepare_reset(topology, initial, address, full_speed);
  struct xhci_device_s *device = ep->device;
  struct xhci_dma_buffer_s scratch = scratch_buffer();
  uint32_t other_context[XHCI_DEVICE_CONTEXT_SIZE / 4u];
  uint32_t sibling_context[8];
  struct xhci_bulk_endpoint_s sibling = bulk_endpoints[2];
  struct xhci_trb_s sibling_ring[XHCI_DEFAULT_EP0_TRBS];
  uint32_t slot_fields[3];
  memcpy(other_context, devices[7].workspace.device_context.cpu, sizeof(other_context));
  memcpy(sibling_context, (uint32_t *)device->workspace.device_context.cpu +
         sibling.id * 8u, sizeof(sibling_context));
  memcpy(sibling_ring, sibling.ring.cpu, sizeof(sibling_ring));
  memcpy(slot_fields, device->workspace.device_context.cpu, sizeof(slot_fields));
  assert(xhci_bulk_reset(ep, &scratch) == 0);
  assert(ep->device == device && ep->running && !ep->recovering && !ep->recovery_failed);
  assert(!device->bulk_recovery_failed && device->configuration == 1u);
  assert(ep->index == 0 && ep->cycle == 1u && !ep->retained_data.size);
  assert(fake.recovery_ring_initialized);
  assert(fake.recovery_steps == (initial == 3u ? 4u : 5u) + (topology ? 1u : 0));
  assert(fake.reset_endpoint_commands == (initial == 2u ? 1u : 0));
  assert(fake.stop_endpoint_commands == (initial < 2u ? 1u : 0));
  assert(fake.drop_endpoint_commands == 1u && fake.readd_endpoint_commands == 1u);
  assert(fake.clear_halt_requests == 1u && fake.endpoint_status_requests == 1u);
  assert(fake.clear_tt_requests == (topology ? 1u : 0));
  assert(!memcmp(other_context, devices[7].workspace.device_context.cpu, sizeof(other_context)));
  assert(!memcmp(sibling_context, (uint32_t *)device->workspace.device_context.cpu +
                 sibling.id * 8u, sizeof(sibling_context)));
  assert(!memcmp(&sibling, &bulk_endpoints[2], sizeof(sibling)));
  assert(!memcmp(sibling_ring, sibling.ring.cpu, sizeof(sibling_ring)));
  assert(!memcmp(slot_fields, device->workspace.device_context.cpu, sizeof(slot_fields)));
  struct xhci_setup_s setup =
    { .request_type = 2u, .request = 1u, .index = (uint16_t)address };
  size_t done;
  assert(xhci_device_control(device, &setup, NULL, &done) == -EBUSY);
  /* Actual nonzero TDs after reset, including an untouched sibling endpoint
   * and another root device; each ring crosses two full wraps.
   */
  for (unsigned int i = 0; i < 65u; i++)
    {
      bulk_round(ep, 0, i & 1u ? 63u : 512u, (address & 128u) && i % 5u == 0);
      bulk_round(&bulk_endpoints[2], 0, 63u, false);
      bulk_round(&bulk_endpoints[1], 1u, 63u, false);
      resumed_transfers += 3u;
    }
  assert(xhci_stop(&xhci) == 0);
  assert(!ep->device && !bulk_endpoints[1].device && !bulk_endpoints[2].device);
  reset_successes++;
}

static void check_reset_failure(unsigned int topology, unsigned int initial,
                                  unsigned int point, unsigned int mode)
{
  struct xhci_bulk_endpoint_s *ep = prepare_reset(topology, initial, 0x8fu, false);
  struct xhci_device_s *device = ep->device;
  struct xhci_dma_buffer_s scratch = scratch_buffer();
  unsigned int get_point = (initial == 3u ? 3u : 4u) + (topology ? 1u : 0);
  unsigned int clear_point = get_point - 1u;
  unsigned int tt_point = topology ? clear_point - 1u : 0;
  bool control = point == get_point || point == clear_point || point == tt_point;
  int expected = mode == 3u || (mode == 2u && control) ? -ETIMEDOUT :
                 mode == 0 && control ? -EPIPE : mode == 5u ? -EPROTO : -EIO;
  fake.recovery_fail_at = point;
  fake.recovery_fail_mode = mode;
  assert(xhci_bulk_reset(ep, &scratch) == expected);
  assert(ep->device == device && !ep->running && !ep->recovering && ep->recovery_failed);
  assert(device->bulk_recovery_failed && ep->retained_data.size == 64u);
  assert(fake.recovery_steps == point +
           (point == clear_point && mode == 4u ? 1u : 0));
  assert(control ? !xhci.command_fault : xhci.command_fault);
  if (!fake.recovery_ring_initialized)
    { assert(!memcmp(fake.recovery_ring_before, ep->ring.cpu, sizeof(fake.recovery_ring_before))); }
  struct xhci_bulk_endpoint_s saved = *ep;
  struct xhci_device_s saved_device = *device;
  unsigned int writes = fake.mmio_writes;
  assert(xhci_bulk_reset(ep, &scratch) == (xhci.command_fault ? -EIO : -EUCLEAN));
  assert(!memcmp(&saved, ep, sizeof(saved)));
  assert(!memcmp(&saved_device, device, sizeof(saved_device)) && fake.mmio_writes == writes);
  size_t done;
  assert(xhci_bulk_transfer(ep, NULL, 0, &done) == (xhci.command_fault ? -EIO : -ENODEV));
  assert(xhci_bulk_transfer(&bulk_endpoints[2], NULL, 0, &done) ==
           (xhci.command_fault ? -EIO : -ENODEV));
  if (!xhci.command_fault)
    {
      struct xhci_dma_buffer_s failed =
        { bulk_payload[0], fake_bus(bulk_payload[0]), sizeof(bulk_payload[0]) };
      assert(xhci_bulk_transfer(&bulk_endpoints[1], &failed, 64u, &done) == -EINVAL);
      if (device->retained_data.size)
        { assert(xhci_bulk_transfer(&bulk_endpoints[1], &scratch, 2u, &done) == -EINVAL); }
      bulk_round(&bulk_endpoints[1], 1u, 63u, false);
    }
  else
    { assert(xhci_bulk_transfer(&bulk_endpoints[1], NULL, 0, &done) == -EIO); }
  fake.command_fail_type = 10u;
  assert(xhci_device_close(device) == -EIO);
  assert(!memcmp(&saved, ep, sizeof(saved)));
  fake.halt_stuck = true;
  assert(xhci_stop(&xhci) == -ETIMEDOUT);
  assert(!memcmp(&saved, ep, sizeof(saved)));
  fake.halt_stuck = false;
  assert(xhci_stop(&xhci) == 0 && !ep->device && !bulk_endpoints[1].device);
  reset_faults++;
}

static void check_reset_rejections(void)
{
  struct xhci_bulk_endpoint_s *ep = prepare_reset(0, 2u, 0x81u, false);
  struct xhci_dma_buffer_s scratch = scratch_buffer();
  unsigned int writes = fake.mmio_writes;
  struct xhci_bulk_endpoint_s saved = *ep;
  struct xhci_bulk_endpoint_s copy = *ep;
  assert(xhci_bulk_reset(&copy, &scratch) == -ENODEV);
  assert(xhci_bulk_reset(NULL, &scratch) == -EINVAL);
  assert(xhci_bulk_reset(ep, NULL) == -EINVAL);
  for (unsigned int mode = 0; mode < 7u; mode++)
    {
      struct xhci_dma_buffer_s bad = scratch;
      if (mode == 0) { bad.size = 1u; }
      if (mode == 1u) { bad.cpu = NULL; }
      if (mode == 2u) { bad.cpu = bulk_payload[0]; }
      if (mode == 3u) { bad.bus = fake_bus(bulk_payload[0]); }
      if (mode == 4u) { bad.bus = 0xffffu; }
      if (mode == 5u) { bad.bus = UINT64_MAX; }
      if (mode == 6u) { bad.cpu = (void *)UINTPTR_MAX; }
      assert(xhci_bulk_reset(ep, &bad) == (mode == 4u ? -ENOTSUP : -EINVAL));
      reset_rejections++;
    }
  xhci.hccparams1 &= ~1u;
  assert(xhci_bulk_reset(ep, &scratch) == -ENOTSUP);
  xhci.hccparams1 |= 1u;
  assert(writes == fake.mmio_writes && !memcmp(&saved, ep, sizeof(saved)));
  assert(xhci_stop(&xhci) == 0);
  reset_rejections += 4u;
  for (unsigned int state = 0; state < 8u; state++)
    {
      if (state >= 1u && state <= 3u) { continue; }
      ep = prepare_reset(0, 2u, 0x81u, false);
      fake.devices[ep->device->slot_id].output[ep->id * 8u] = state;
      writes = fake.mmio_writes;
      assert(xhci_bulk_reset(ep, &scratch) == (state == 0 ? -ENODEV : -ENOTSUP));
      assert(fake.mmio_writes == writes && !fake.recovery_steps && ep->retained_data.size == 64u);
      assert(ep->recovery_failed && ep->device->bulk_recovery_failed && !ep->running);
      assert(xhci_bulk_reset(ep, &scratch) == -EUCLEAN);
      assert(fake.mmio_writes == writes);
      assert(xhci_stop(&xhci) == 0);
      reset_rejections++;
    }
  for (unsigned int mode = 0; mode < 8u; mode++)
    {
      ep = prepare_reset(4u, 2u, 0x81u, false);
      struct xhci_device_s *device = ep->device;
      if (mode == 0) { device->tt_slot = 33u; }
      if (mode == 1u) { device->tt_slot = 32u; }
      if (mode == 2u) { xhci.default_device.configuration = 0; }
      if (mode == 3u) { device->tt_port = 0; }
      if (mode == 4u) { device->tt_port = 32u; }
      if (mode == 5u) { device->tt_multi = false; }
      if (mode == 6u) { ((uint32_t *)device->workspace.device_context.cpu)[3] &= ~0xffu; }
      if (mode == 7u) { ((uint32_t *)device->workspace.device_context.cpu)[3] |= 0x80u; }
      writes = fake.mmio_writes;
      assert(xhci_bulk_reset(ep, &scratch) == (mode >= 6u ? -EPROTO : -ENODEV));
      assert(fake.mmio_writes == writes && !fake.recovery_steps &&
             ep->retained_data.size == 64u && !ep->recovery_failed);
      assert(xhci_stop(&xhci) == 0);
      reset_rejections++;
    }
}

int main(void)
{
  for (unsigned int speed = 0; speed < 2u; speed++)
    {
      for (unsigned int initial = 0; initial < 4u; initial++)
        {
          check_reset_success(0, initial, 0x8fu, speed != 0);
          check_reset_success(0, initial, 1u, speed != 0);
        }
    }
  for (unsigned int topology = 1u; topology <= 4u; topology++)
    {
      check_reset_success(topology, 2u, 0x8fu, true);
      check_reset_success(topology, 2u, 1u, true);
    }
  for (unsigned int topology = 0; topology <= 4u; topology++)
    {
      for (unsigned int initial = 1u; initial <= 3u; initial++)
        {
          if (topology && initial != 2u) { continue; }
          unsigned int steps = (initial == 3u ? 4u : 5u) + (topology ? 1u : 0);
          unsigned int get_point = steps - 1u;
          unsigned int clear_point = get_point - 1u;
          unsigned int tt_point = topology ? clear_point - 1u : 0;
          for (unsigned int point = 1u; point <= steps; point++)
            {
              for (unsigned int mode = 0; mode < 5u; mode++)
                {
                  if (mode == 4u && (point == tt_point ||
                      (point == clear_point && initial != 2u))) { continue; }
                  check_reset_failure(topology, initial, point, mode);
                }
            }
          check_reset_failure(topology, initial, get_point, 5u);
        }
    }
  check_reset_rejections();
  printf("xHCI bulk reset passed: %u successful sessions, %u resumed TDs, "
         "%u transition faults, %u preflight/state/TT rejections; "
         "DATA0/TT/retirement/failed-close/Halt verified.\n",
         reset_successes, resumed_transfers, reset_faults, reset_rejections);
  return 0;
}
