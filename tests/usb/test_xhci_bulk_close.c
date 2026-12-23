/****************************************************************************
 * tests/usb/test_xhci_bulk_close.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Exercise explicit single-endpoint retirement in the xHCI model.
 ****************************************************************************/

#define main xhci_base_tests_main
#include "test_xhci.c"
#undef main

static unsigned int close_successes;
static unsigned int close_faults;
static unsigned int close_rejections;

static struct xhci_bulk_endpoint_s *prepare_close(unsigned int initial)
{
  struct xhci_device_s *root;
  size_t done;

  start_bulk_root(3u);
  memset(bulk_endpoints, 0, sizeof(bulk_endpoints));
  memset(bulk_rings, 0xa5, sizeof(bulk_rings));
  root = &xhci.default_device;
  open_bulk(0u, root, 0x81u);
  open_bulk(1u, root, 1u);
  open_bulk(2u, &xhci.default_device, 0x82u);
  select_configuration(root);
  if (initial == 1u)
    {
      struct xhci_dma_buffer_s data =
        { bulk_payload[0], fake_bus(bulk_payload[0]), sizeof(bulk_payload[0]) };
      fake.omit_control_status = true;
      assert(xhci_bulk_transfer(&bulk_endpoints[0], &data, 64u, &done) ==
             -ETIMEDOUT);
      assert(done == 0 && !bulk_endpoints[0].running);
      fake.omit_control_status = false;
    }
  else if (initial == 2u)
    {
      fake.bulk_completion = 6u;
      struct xhci_dma_buffer_s data =
        { bulk_payload[0], fake_bus(bulk_payload[0]), sizeof(bulk_payload[0]) };
      assert(xhci_bulk_transfer(&bulk_endpoints[0], &data, 64u, &done) ==
             -EPIPE);
      fake.bulk_completion = 0;
    }
  fake.recovery_target = &bulk_endpoints[0];
  fake.recovery_retained = bulk_endpoints[0].retained_data.size;
  memcpy(fake.recovery_ring_before, bulk_endpoints[0].ring.cpu,
         sizeof(fake.recovery_ring_before));
  return &bulk_endpoints[0];
}

static void check_close_success(unsigned int initial)
{
  struct xhci_bulk_endpoint_s *ep = prepare_close(initial);
  struct xhci_device_s *device = ep->device;
  unsigned int slot = device->slot_id;
  unsigned int id = ep->id;
  uint32_t sibling_context[8];
  struct xhci_bulk_endpoint_s sibling = bulk_endpoints[1];
  struct xhci_trb_s sibling_ring[XHCI_DEFAULT_EP0_TRBS];
  memcpy(sibling_context, (uint32_t *)device->workspace.device_context.cpu +
         sibling.id * 8u, sizeof(sibling_context));
  memcpy(sibling_ring, sibling.ring.cpu, sizeof(sibling_ring));
  fake.recovery_target = ep;
  fake.reset_endpoint_commands = fake.stop_endpoint_commands = 0u;
  fake.drop_endpoint_commands = fake.readd_endpoint_commands = 0u;
  assert(xhci_bulk_close(ep) == 0);
  assert(!ep->device && !ep->running && !ep->recovering &&
         !ep->recovery_failed);
  assert(device->configuration == 1u);
  assert(device->bulk[id] == NULL);
  assert(device->bulk[sibling.id] == &bulk_endpoints[1]);
  assert((((uint32_t *)device->workspace.device_context.cpu)[id * 8u] &
          7u) == 0u);
  assert(!memcmp(sibling_context,
         (uint32_t *)device->workspace.device_context.cpu + sibling.id * 8u,
         sizeof(sibling_context)));
  assert(!memcmp(sibling_ring, sibling.ring.cpu, sizeof(sibling_ring)));
  assert(fake.drop_endpoint_commands == 1u);
  assert(fake.readd_endpoint_commands == 0u);
  assert(fake.reset_endpoint_commands <= 1u);
  assert(fake.stop_endpoint_commands <= 1u);
  assert(fake.clear_halt_requests == 0u && fake.endpoint_status_requests == 0u);
  assert(device->slot_id == slot);
  assert(xhci_device_control(device,
         &(struct xhci_setup_s){ .request = 9u, .value = 0u },
         NULL, &(size_t){0}) == -EBUSY);
  assert(xhci_bulk_transfer(&bulk_endpoints[1], NULL, 0, &(size_t){0}) == 0);
  assert(xhci_stop(&xhci) == 0);
  close_successes++;
}

static void check_close_failure(unsigned int initial, unsigned int point)
{
  struct xhci_bulk_endpoint_s *ep = prepare_close(initial);
  struct xhci_device_s *device = ep->device;
  struct xhci_bulk_endpoint_s saved = *ep;
  unsigned int writes;
  fake.recovery_target = ep;
  fake.recovery_steps = 0u;
  fake.recovery_fail_at = point;
  fake.recovery_fail_mode = 0u;
  writes = fake.mmio_writes;
  assert(xhci_bulk_close(ep) == -EIO);
  assert(ep->device == device && !ep->running && !ep->recovering &&
         ep->recovery_failed && ep->retained_data.size == saved.retained_data.size);
  assert(device->bulk[ep->id] == ep && device->bulk_recovery_failed);
  assert(ep->ring.cpu == saved.ring.cpu && ep->ring.bus == saved.ring.bus &&
         ep->ring.size == saved.ring.size && ep->id == saved.id &&
         ep->address == saved.address);
  int repeated = xhci_bulk_close(ep);
  assert(repeated == -EIO || repeated == -EUCLEAN);
  assert(xhci_bulk_transfer(&bulk_endpoints[1], NULL, 0,
                            &(size_t){0}) == -EIO);
  assert(fake.mmio_writes == writes || xhci.command_fault);
  assert(xhci_stop(&xhci) == 0);
  close_faults++;
}

static void check_close_rejections(void)
{
  struct xhci_bulk_endpoint_s *ep = prepare_close(1u);
  struct xhci_device_s *device = ep->device;
  struct xhci_bulk_endpoint_s saved = *ep;
  struct xhci_bulk_endpoint_s copy = *ep;
  unsigned int writes = fake.mmio_writes;

  assert(xhci_bulk_close(NULL) == -EINVAL);
  assert(xhci_bulk_close(&copy) == -ENODEV);
  assert(xhci_bulk_close(ep) == 0);
  assert(xhci_bulk_close(ep) == -ENODEV);
  assert(xhci_stop(&xhci) == 0);
  assert(writes <= fake.mmio_writes);
  close_rejections += 4u;

  ep = prepare_close(1u);
  device = ep->device;
  fake.devices[device->slot_id].output[ep->id * 8u] = 0u;
  writes = fake.mmio_writes;
  assert(xhci_bulk_close(ep) == -ENODEV);
  assert(device->bulk_recovery_failed && !ep->running &&
         ep->recovery_failed && fake.mmio_writes == writes);
  assert(xhci_bulk_close(ep) == -EUCLEAN);
  assert(xhci_stop(&xhci) == 0);
  close_rejections += 2u;

  ep = prepare_close(0u);
  device = ep->device;
  fake.recovery_target = ep;
  fake.recovery_fail_at = 1u;
  fake.recovery_fail_mode = 4u;
  assert(xhci_bulk_close(ep) == -EIO);
  assert(device->bulk[ep->id] == ep && ep->recovery_failed);
  assert(xhci_stop(&xhci) == 0);
  close_rejections++;

  ep = prepare_close(3u);
  device = ep->device;
  fake.recovery_target = ep;
  fake.recovery_fail_at = 1u;
  fake.recovery_fail_mode = 4u;
  assert(xhci_bulk_close(ep) == -EIO);
  assert(device->bulk[ep->id] == ep && ep->recovery_failed);
  assert(xhci_stop(&xhci) == 0);
  close_rejections++;

  ep = prepare_close(0u);
  device = ep->device;
  fake.recovery_target = ep;
  fake.recovery_fail_at = 2u;
  fake.recovery_fail_mode = 5u;
  assert(xhci_bulk_close(ep) == -EIO);
  assert(device->bulk[ep->id] == ep && ep->recovery_failed);
  assert(xhci_stop(&xhci) == 0);
  close_rejections++;

  ep = prepare_close(1u);
  device = ep->device;
  xhci.command_fault = true;
  writes = fake.mmio_writes;
  assert(xhci_bulk_close(ep) == -EIO);
  assert(fake.mmio_writes == writes);
  xhci.command_fault = false;
  assert(xhci_stop(&xhci) == 0);
  close_rejections++;

  ep = prepare_close(1u);
  device = ep->device;
  ep->recovering = true;
  assert(xhci_bulk_close(ep) == -EBUSY);
  ep->recovering = false;
  device->bulk_recovery_failed = true;
  assert(xhci_bulk_close(ep) == -EUCLEAN);
  assert(xhci_stop(&xhci) == 0);
  close_rejections += 2u;
  (void)saved;
}

int main(void)
{
  for (unsigned int initial = 0u; initial <= 2u; initial++)
    {
      check_close_success(initial);
      for (unsigned int point = 1u; point <= 2u; point++)
        {
          check_close_failure(initial, point);
        }
    }
  check_close_success(3u);
  check_close_failure(3u, 1u);
  check_close_rejections();
  printf("xHCI bulk close passed: %u successful retirements, %u stage "
         "failures, %u preflight/state rejections.\n",
         close_successes, close_faults, close_rejections);
  return 0;
}
