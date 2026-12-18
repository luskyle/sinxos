/****************************************************************************
 * tests/usb/test_raspi4b_xhci.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Compile the real BSP orchestration with a synchronous controller model.
 * The separate xHCI tests exercise the real command/transfer-ring driver.
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_xhci.c"
#include "owner_fixture.h"

static unsigned int connected;
static unsigned int mode;
static unsigned int descriptor_fault;
static unsigned int starts;
static unsigned int stops;
static unsigned int controller_stops;
static unsigned int mmio_reads;
static unsigned int evaluations;
static unsigned int closed;
static bool watchdog;
static bool resource_failure;
static bool close_failure;
static bool stop_failure;
static unsigned int header_reads[6];
static unsigned int full_reads[6];
static const unsigned int speeds[6] = { 0, 3, 2, 1, 4, 3 };

const char *fdt_get(void) { return "model"; }
uint32_t fdt_get_size(void) { return 6; }
void up_udelay(unsigned int us) { (void)us; }
void up_flush_dcache(uintptr_t begin, uintptr_t end)
{ assert(end >= begin); }
void up_invalidate_dcache(uintptr_t begin, uintptr_t end)
{ assert(end >= begin); }
uint32_t getreg32(unsigned long address)
{ (void)address; assert(watchdog); mmio_reads++; return 0; }
void putreg32(uint32_t value, unsigned long address)
{ (void)value; (void)address; assert(0); }

int raspi4b_pcie_resources(const void *fdt, unsigned int size,
                            struct raspi4b_pcie_resources_s *r)
{
  assert(raspi4b_xhci_owner_held());
  assert(fdt != NULL && size == 6u);
  if (resource_failure) { return -ENODEV; }
  memset(r, 0, sizeof(*r));
  r->cpu_address = RASPI4B_PCIE_CPU_WINDOW_BASE;
  r->window_size = RASPI4B_PCIE_CPU_WINDOW_SIZE;
  r->dma_size = UINT64_MAX;
  return 0;
}

int bcm2835_pm_wdt_initialize(struct bcm2835_pm_wdt_s *w,
                              uintptr_t base, size_t size)
{ assert(base == XHCI_PM_BASE && size == XHCI_PM_SIZE); w->base = base; return 0; }
int bcm2835_pm_wdt_start(struct bcm2835_pm_wdt_s *w, unsigned int seconds)
{
  assert(raspi4b_xhci_owner_held());
  assert(w->base && seconds == 15u && !watchdog);
  if (mode == 14u) { return -EIO; }
  starts++; watchdog = true; return 0;
}
int bcm2835_pm_wdt_stop(struct bcm2835_pm_wdt_s *w)
{ (void)w; assert(watchdog && !g_xhci.running); stops++; watchdog = false; return 0; }

int xhci_initialize(struct xhci_s *x, uintptr_t base,
                    const struct xhci_io_s *io,
                    const struct xhci_workspace_s *w, uint64_t offset)
{
  assert(watchdog && x == &g_xhci && !x->running);
  assert(base == RASPI4B_PCIE_CPU_WINDOW_BASE && offset == 0);
  assert(io->read32 && io->write32 && io->delay_us);
  memset(x, 0, sizeof(*x));
  x->workspace = *w;
  x->running = true;
  x->op_base = 1u;
  x->rt_base = 2u;
  x->max_ports = 5u;
  x->max_slots = 32u;
  assert(w->device_context.size == 1024u);
  return mode == 15u ? -EIO : 0;
}
int xhci_power_ports(const struct xhci_s *x)
{ assert(x->running && watchdog); return 0; }
int xhci_port_read(const struct xhci_s *x, unsigned int port, uint32_t *value)
{
  assert(x->running && port >= 1u && port <= 5u);
  *value = ((connected & (1u << (port - 1u))) ? 3u : 0) |
           (speeds[port] << 10);
  return 0;
}
int xhci_port_reset(const struct xhci_s *x, unsigned int port, uint32_t *value)
{ assert(connected & (1u << (port - 1u))); return xhci_port_read(x, port, value); }
int xhci_noop(struct xhci_s *x) { assert(x->running && watchdog); return 0; }
int xhci_enable_slot(struct xhci_s *x, unsigned int *slot)
{
  for (*slot = 1; x->slot_enabled[*slot]; (*slot)++) { assert(*slot < 32u); }
  x->slot_enabled[*slot] = true;
  return 0;
}

static void bind_device(struct xhci_s *x, struct xhci_device_s *d,
                          const struct xhci_device_workspace_s *w,
                          unsigned int slot, unsigned int port,
                          unsigned int speed, unsigned int packet)
{
  assert(x->slot_enabled[slot] && d->controller == NULL);
  assert(speed == speeds[port]);
  assert(packet == (speed == 4u ? 512u : speed == 1u || speed == 2u ? 8u : 64u));
  assert(w->device_context.size == 1024u);
  for (unsigned int i = 1; i < slot; i++)
    {
      assert(x->devices[i]->workspace.device_context.cpu != w->device_context.cpu);
      assert(x->devices[i]->workspace.ep0_ring.cpu != w->ep0_ring.cpu);
    }
  d->controller = x;
  d->workspace = *w;
  d->slot_id = slot;
  d->root_port = port;
  d->speed = speed;
  d->max_packet = packet;
  d->ep0_running = true;
  x->devices[slot] = d;
  ((uint64_t *)x->workspace.dcbaa.cpu)[slot] = w->device_context.bus;
}

int xhci_address_device(struct xhci_s *x, unsigned int slot, unsigned int port,
                        unsigned int speed, unsigned int packet)
{
  struct xhci_device_workspace_s w =
    { x->workspace.device_context, x->workspace.ep0_ring };
  bind_device(x, &x->default_device, &w, slot, port, speed, packet);
  return 0;
}
int xhci_device_open(struct xhci_s *x, struct xhci_device_s *d,
                      const struct xhci_device_workspace_s *w,
                      unsigned int port, unsigned int speed, unsigned int packet)
{
  unsigned int slot;
  assert(x->default_device.controller == x && x->default_device.ep0_running);
  xhci_enable_slot(x, &slot);
  bind_device(x, d, w, slot, port, speed, packet);
  return 0;
}
int xhci_device_update_ep0_packet(struct xhci_device_s *d, unsigned int packet)
{
  assert(header_reads[d->root_port] == 1u && full_reads[d->root_port] == 0);
  if (packet == 15u) { return -EINVAL; }
  if (d->max_packet != packet)
    {
      assert(d->speed == 1u && packet == 64u && d->max_packet == 8u);
      evaluations++;
      d->max_packet = packet;
    }
  return 0;
}

int xhci_device_control(struct xhci_device_s *d, const struct xhci_setup_s *s,
                         const struct xhci_dma_buffer_s *data, size_t *done)
{
  uint8_t bytes[32] = { 0 };
  size_t count = s->length;
  unsigned int port = d->root_port;
  assert(d->controller == &g_xhci && d->ep0_running && watchdog);
  assert(g_xhci.devices[d->slot_id] == d);
  if (s->request_type == 0x80u && s->request == 6u && s->value == 0x0100u)
    {
      bytes[0] = 18u; bytes[1] = 1u;
      bytes[2] = 0u; bytes[3] = d->speed == 4u ? 3u : 2u;
      bytes[4] = port == 1u ? 9u : 0u;
      bytes[7] = d->speed == 4u ? 9u : d->speed == 2u ? 8u : 64u;
      bytes[8] = (uint8_t)port; bytes[9] = 0x12u;
      bytes[10] = (uint8_t)port; bytes[11] = 0x34u;
      bytes[17] = 1u;
      if (count == 8u)
        {
          assert(d->max_packet == (d->speed == 1u || d->speed == 2u ? 8u :
                                      d->speed == 4u ? 512u : 64u));
          header_reads[port]++;
        }
      else
        {
          assert(count == 18u && header_reads[port] == 1u);
          assert(d->max_packet == (d->speed == 2u ? 8u :
                                      d->speed == 4u ? 512u : 64u));
          full_reads[port]++;
        }
      if (port == 3u)
        {
          if (descriptor_fault == 1u && count == 8u) { count--; }
          if (descriptor_fault == 2u) { bytes[0] = 17u; }
          if (descriptor_fault == 3u) { bytes[1] = 2u; }
          if (descriptor_fault == 4u) { bytes[7] = 15u; }
          if (descriptor_fault == 5u && count == 18u) { count--; }
          if (descriptor_fault == 6u && count == 18u) { bytes[4]++; }
        }
      if (mode == 9u && port == 4u)
        {
          d->ep0_running = false;
          return -ETIMEDOUT;
        }
    }
  else if (s->request_type == 0x80u && s->request == 6u && s->value == 0x0200u)
    {
      assert(port == 1u && (count == 9u || count == 25u));
      bytes[0] = 9u; bytes[1] = 2u; bytes[2] = 25u;
      bytes[4] = 1u; bytes[5] = 1u; bytes[7] = 0x80u;
      bytes[9] = 9u; bytes[10] = 4u; bytes[14] = 9u;
      bytes[18] = 7u; bytes[19] = 5u;
    }
  else if (s->request_type == 0 && s->request == 9u)
    {
      assert(port == 1u && s->value == 1u && count == 0);
      for (unsigned int p = 1; p <= 5u; p++)
        {
          if (connected & (1u << (p - 1u))) { assert(full_reads[p] == 1u); }
        }
    }
  else if (s->request_type == 0xa0u && s->request == 6u && s->value == 0x2900u)
    {
      assert(port == 1u && (count == 7u || count == 9u));
      bytes[0] = 9u; bytes[1] = 0x29u; bytes[2] = 4u; bytes[8] = 0xffu;
    }
  else
    {
      assert(port == 1u && (s->request_type == 0xa0u || s->request_type == 0xa3u));
      assert(s->request == 0 && count == 4u);
    }
  if (count != 0)
    {
      assert(data && data->size >= count && count <= sizeof(bytes));
      memcpy(data->cpu, bytes, count);
    }
  *done = count;
  return 0;
}
int xhci_control_transfer(struct xhci_s *x, unsigned int slot,
                          const struct xhci_setup_s *s,
                          const struct xhci_dma_buffer_s *data, size_t *done)
{ assert(slot == x->default_device.slot_id); return xhci_device_control(&x->default_device, s, data, done); }
int xhci_device_close(struct xhci_device_s *d)
{
  unsigned int slot = d->slot_id;
  assert(watchdog && d->controller == &g_xhci);
  if (close_failure && d->root_port == 3u)
    {
      g_xhci.command_fault = true;
      d->ep0_running = false;
      return -EIO;
    }
  if (d == &g_xhci.default_device)
    {
      assert(closed + 1u == (connected == 1u ? 1u : 5u));
    }
  g_xhci.devices[slot] = NULL;
  g_xhci.slot_enabled[slot] = false;
  ((uint64_t *)g_xhci.workspace.dcbaa.cpu)[slot] = 0;
  memset(d, 0, sizeof(*d));
  closed++;
  return 0;
}
int xhci_stop(struct xhci_s *x)
{
  assert(watchdog && x->running);
  controller_stops++;
  if (stop_failure) { return -ETIMEDOUT; }
  for (unsigned int i = 1; i <= 32u; i++)
    {
      if (x->devices[i]) { memset(x->devices[i], 0, sizeof(*x->devices[i])); }
      x->devices[i] = NULL; x->slot_enabled[i] = false;
    }
  x->running = false;
  return 0;
}

static void blocked_waiter(void)
{
  struct raspi4b_xhci_result_s r;
  unsigned int reads = mmio_reads;
  owner_fixture.task = 2;
  assert(raspi4b_xhci_selftest(&r) == -EUCLEAN && r.owner_error == -EIO &&
         r.stage == 0 && mmio_reads == reads);
  owner_fixture.task = 1;
}

int main(void)
{
  struct raspi4b_xhci_result_s result;
  for (unsigned int scenario = 0; scenario < 16u; scenario++)
    {
      /* Every scenario starts with an independent simulated controller. */
      memset(&g_xhci, 0, sizeof(g_xhci));
      memset(g_xhci_root_devices, 0, sizeof(g_xhci_root_devices));
      memset(header_reads, 0, sizeof(header_reads));
      memset(full_reads, 0, sizeof(full_reads));
      starts = stops = controller_stops = mmio_reads = evaluations = closed = 0;
      watchdog = false; resource_failure = false;
      mode = scenario;
      connected = scenario == 1u ? 1u : scenario == 2u ? 0u : 31u;
      descriptor_fault = scenario >= 3u && scenario <= 8u ? scenario - 2u : 0;
      close_failure = scenario == 10u || scenario == 12u;
      stop_failure = scenario == 11u || scenario == 12u;
      int ret = raspi4b_xhci_selftest(&result);
      if (scenario <= 1u || scenario == 13u)
        {
          assert(ret == 0 && result.stopped == 1u && !watchdog);
          assert(result.root_devices == (scenario == 1u ? 1u : 5u));
          assert(result.slots_closed == result.root_devices);
          assert(result.hub_status_reads == 128u && result.noop_commands == 128u);
          assert(evaluations == (scenario == 1u ? 0u : 1u));
          for (unsigned int p = 1; p <= result.root_devices; p++)
            {
              assert(result.root_identity[p - 1u].vendor == 0x1200u + p);
              assert(result.root_identity[p - 1u].product == 0x3400u + p);
            }
        }
      else
        {
          assert(ret < 0 && result.error == ret);
        }
      if (stop_failure)
        {
          struct xhci_s saved = g_xhci;
          struct xhci_device_s saved_roots[4];
          memcpy(saved_roots, g_xhci_root_devices, sizeof(saved_roots));
          assert(ret == -EUCLEAN && watchdog && g_xhci.running && stops == 0);
          unsigned int reads = mmio_reads;
          assert(raspi4b_xhci_selftest(&result) == -EBUSY);
          assert(memcmp(&saved, &g_xhci, sizeof(saved)) == 0);
          assert(memcmp(saved_roots, g_xhci_root_devices, sizeof(saved_roots)) == 0);
          assert(mmio_reads == reads && starts == 1u && controller_stops == 1u);
        }
      else if (scenario == 13u)
        {
          /* A later DTB failure must not touch stale MMIO from an earlier run. */
          unsigned int reads = mmio_reads;
          unsigned int halted = controller_stops;
          resource_failure = true;
          assert(raspi4b_xhci_selftest(&result) == -ENODEV);
          assert(mmio_reads == reads && controller_stops == halted && starts == 1u);
        }
      else
        {
          assert(!watchdog && !g_xhci.running);
          assert(scenario == 14u ? starts == 0u : starts == 1u && stops == 1u);
        }
    }
  /* The public BSP entry must refuse admission before DTB/MMIO/watchdog,
   * and must quarantine before an unlocked waiter can run.
   */
  unsigned int reads = mmio_reads, armed = starts;
  assert(raspi4b_xhci_selftest(NULL) == -EINVAL);
  owner_fixture.lock_error = -ETIMEDOUT;
  assert(raspi4b_xhci_selftest(&result) == -ETIMEDOUT && result.stage == 0);
  owner_fixture.lock_error = 1;
  assert(raspi4b_xhci_selftest(&result) == -EIO && result.stage == 0);
  owner_fixture.lock_error = 0;
  owner_fixture.irq = true;
  assert(raspi4b_xhci_selftest(&result) == -EPERM);
  owner_fixture.irq = false;
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  assert(owner->lock(owner->context) == 0);
  assert(raspi4b_xhci_selftest(&result) == -EDEADLK);
  assert(owner->unlock(owner->context) == 0);
  assert(mmio_reads == reads && starts == armed && !watchdog);
  resource_failure = true;
  owner_fixture.unlock_error = -EIO;
  owner_fixture.release_on_error = true;
  owner_fixture.after_release = blocked_waiter;
  struct xhci_s saved = g_xhci;
  assert(raspi4b_xhci_selftest(&result) == -EUCLEAN &&
         result.owner_error == -EIO && result.error == -EUCLEAN && result.stage == 1);
  assert(!memcmp(&saved, &g_xhci, sizeof(saved)) && mmio_reads == reads &&
         starts == armed && !watchdog);
  unsigned int locks = owner_fixture.locks, unlocks = owner_fixture.unlocks;
  assert(raspi4b_xhci_selftest(&result) == -EUCLEAN && result.stage == 0);
  assert(locks == owner_fixture.locks && unlocks == owner_fixture.unlocks);
  puts("Pi 4B xHCI orchestration passed: 16 controller scenarios plus actual owner "
       "admission/unlock faults, five root devices, EP0/close/stop and retry quarantine.");
  return 0;
}
