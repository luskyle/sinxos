/****************************************************************************
 * tests/usb/test_raspi4b_xhci_hub.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Real BSP and USB Hub client, with an independent controller/port model.
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

uint64_t test_read_cntfrq_el0(void);
uint64_t test_read_cntvct_el0(void);
#define CONFIG_RASPI4B_XHCI_HUB_SELFTEST 1
#include "bsp/arm64/raspi4b/src/raspi4b_xhci.c"

enum scenario_e
{
  NORMAL, EMPTY, FOUR, CONFIGURE_FAIL, POWER_ERROR, RESET_STUCK,
  RESET_DROPPED, ADDRESS_FAIL, SHORT_HEADER, CHANGED_DESCRIPTOR,
  EP0_TIMEOUT, DISABLE_DROPPED, POWER_RESTORE_DROPPED, CLOSE_FAIL,
  ADDRESS_HALT_FAIL, HALT_FAIL, RESET_DISCONNECT, RESET_OVERCURRENT,
  RESTORE_READ_ERROR, MULTI_CAPABLE, TOO_MANY_PORTS, CLOCK_INVALID,
  FINAL_OVERCURRENT, SCENARIOS
};

static enum scenario_e scenario;
static uint64_t now_us;
static uint64_t powered_at[5];
static uint64_t reset_at[5];
static uint64_t recovery_at[5];
static uint16_t status[5];
static uint16_t change[5];
static const unsigned int child_speed[5] = { 0, 2, 1, 3, 1 };
static const unsigned int root_speed[6] = { 0, 3, 2, 1, 4, 3 };
static unsigned int header_reads[11];
static unsigned int full_reads[11];
static unsigned int children;
static unsigned int closed;
static unsigned int starts;
static unsigned int stops;
static unsigned int halt_calls;
static unsigned int mmio_reads;
static unsigned int configured;
static unsigned int resets;
static unsigned int disables;
static unsigned int power_offs;
static bool watchdog;
static bool cleanup_started;
static bool injected;
static struct xhci_device_s *reserved;

uint64_t test_read_cntfrq_el0(void)
{ return scenario == CLOCK_INVALID ? 0 : 1000000u; }
uint64_t test_read_cntvct_el0(void) { return now_us; }
const char *fdt_get(void) { return "model"; }
uint32_t fdt_get_size(void) { return 6; }
void up_udelay(unsigned int us) { now_us += us; }
void up_flush_dcache(uintptr_t begin, uintptr_t end) { assert(end >= begin); }
void up_invalidate_dcache(uintptr_t begin, uintptr_t end) { assert(end >= begin); }
uint32_t getreg32(unsigned long address)
{ (void)address; assert(watchdog); mmio_reads++; return 0; }
void putreg32(uint32_t value, unsigned long address)
{ (void)value; (void)address; assert(0); }

int raspi4b_pcie_resources(const void *fdt, unsigned int size,
                            struct raspi4b_pcie_resources_s *r)
{
  assert(raspi4b_xhci_owner_held());
  assert(fdt && size == 6u);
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
{ assert(w->base && seconds == 15u && !watchdog); starts++; watchdog = true; return 0; }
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
  x->op_base = 1u; x->rt_base = 2u; x->max_ports = 5u; x->max_slots = 32u;
  return 0;
}
int xhci_power_ports(const struct xhci_s *x) { assert(x->running); return 0; }
int xhci_port_read(const struct xhci_s *x, unsigned int port, uint32_t *value)
{
  assert(x->running && port >= 1u && port <= 5u);
  *value = 3u | (root_speed[port] << 10);
  return 0;
}
int xhci_port_reset(const struct xhci_s *x, unsigned int port, uint32_t *value)
{ return xhci_port_read(x, port, value); }
int xhci_noop(struct xhci_s *x) { assert(x->running && watchdog); return 0; }
int xhci_enable_slot(struct xhci_s *x, unsigned int *slot)
{
  for (*slot = 1; x->slot_enabled[*slot]; (*slot)++) { assert(*slot < 32u); }
  x->slot_enabled[*slot] = true;
  return 0;
}
static void bind_device(struct xhci_s *x, struct xhci_device_s *d,
                        const struct xhci_device_workspace_s *w,
                        unsigned int slot, unsigned int speed,
                        unsigned int packet)
{
  assert(x->slot_enabled[slot] && !d->controller);
  assert(packet == (speed == 4u ? 512u : speed <= 2u ? 8u : 64u));
  assert(w->device_context.size == 1024u &&
         w->ep0_ring.size == XHCI_DEFAULT_EP0_TRBS * sizeof(struct xhci_trb_s));
  assert(((uintptr_t)w->ep0_ring.cpu & 4095u) == 0);
  for (unsigned int i = 1; i <= 32u; i++)
    {
      if (x->devices[i])
        {
          assert(x->devices[i]->workspace.device_context.cpu != w->device_context.cpu);
          assert(x->devices[i]->workspace.ep0_ring.cpu != w->ep0_ring.cpu);
        }
    }
  d->controller = x; d->workspace = *w; d->slot_id = slot;
  d->speed = speed; d->max_packet = packet; d->ep0_running = true;
  x->devices[slot] = d;
  ((uint64_t *)x->workspace.dcbaa.cpu)[slot] = w->device_context.bus;
}
int xhci_address_device(struct xhci_s *x, unsigned int slot, unsigned int port,
                        unsigned int speed, unsigned int packet)
{
  struct xhci_device_workspace_s w =
    { x->workspace.device_context, x->workspace.ep0_ring };
  assert(speed == root_speed[port]);
  bind_device(x, &x->default_device, &w, slot, speed, packet);
  x->default_device.root_port = port;
  return 0;
}
int xhci_device_open(struct xhci_s *x, struct xhci_device_s *d,
                     const struct xhci_device_workspace_s *w,
                     unsigned int port, unsigned int speed, unsigned int packet)
{
  unsigned int slot;
  assert(speed == root_speed[port]);
  xhci_enable_slot(x, &slot);
  bind_device(x, d, w, slot, speed, packet);
  d->root_port = port;
  return 0;
}
int xhci_device_configure_hub(struct xhci_device_s *d, unsigned int ports,
                             bool multi, unsigned int think)
{
  assert(d == &g_xhci.default_device && ports == 4u && !multi && think == 2u);
  assert(!resets && !children);
  configured++;
  if (scenario == CONFIGURE_FAIL) { g_xhci.command_fault = true; return -EIO; }
  d->hub_configured = true; d->hub_ports = ports; d->hub_multi = multi;
  return 0;
}
int xhci_device_open_child(struct xhci_device_s *parent, struct xhci_device_s *d,
                           const struct xhci_device_workspace_s *w,
                           unsigned int port, unsigned int speed,
                           unsigned int packet)
{
  unsigned int slot;
  assert(parent == &g_xhci.default_device && parent->hub_configured);
  assert(port >= 1u && port <= 4u && speed == child_speed[port]);
  assert((status[port] & 0x13u) == 3u && !(change[port] & 16u));
  assert(recovery_at[port] && now_us - recovery_at[port] >= 10000u);
  xhci_enable_slot(&g_xhci, &slot);
  bind_device(&g_xhci, d, w, slot, speed, packet);
  d->parent = parent; d->parent_port = port; d->root_port = 1u;
  d->depth = 1u; d->route = port;
  d->tt_slot = speed == 3u ? 0 : parent->slot_id;
  d->tt_port = speed == 3u ? 0 : port;
  assert(!parent->hub_multi);
  children++;
  if ((scenario == ADDRESS_FAIL || scenario == ADDRESS_HALT_FAIL) && port == 2u)
    { g_xhci.command_fault = true; d->ep0_running = false; return -EIO; }
  return 0;
}
static unsigned int device_index(const struct xhci_device_s *d)
{ return d->parent ? 6u + d->parent_port : d->root_port; }
int xhci_device_update_ep0_packet(struct xhci_device_s *d, unsigned int packet)
{
  unsigned int i = device_index(d);
  assert(header_reads[i] == 1u && !full_reads[i]);
  assert(packet == (d->speed == 4u ? 512u : d->speed == 2u ? 8u : 64u));
  d->max_packet = packet;
  return 0;
}
static void assert_children_closed(void)
{
  for (unsigned int i = 0; i < 4u; i++) { assert(!g_xhci_children[i].controller); }
}
static int port_transfer(const struct xhci_setup_s *s, uint8_t *bytes)
{
  unsigned int p = s->index;
  assert(p >= 1u && p <= 4u && configured);
  if (s->request_type == 0x23u)
    {
      assert(s->length == 0 && (s->request == 1u || s->request == 3u));
      if (s->value == 8u)
        {
          if (s->request == 3u)
            {
              assert(!resets && !cleanup_started);
              status[p] |= 0x100u; powered_at[p] = now_us;
              if (scenario == POWER_ERROR && !injected)
                { injected = true; return -EIO; }
            }
          else
            {
              assert_children_closed();
              assert(cleanup_started || !resets);
              assert(!(status[p] & 0x12u));
              power_offs++;
              if (scenario != POWER_RESTORE_DROPPED) { status[p] &= ~0x100u; }
            }
        }
      else if (s->value == 4u)
        {
          assert(s->request == 3u && !cleanup_started);
          assert(now_us >= 220000u);
          assert(!powered_at[p] || now_us - powered_at[p] >= 120000u);
          resets++; reset_at[p] = now_us;
          if (scenario != RESET_DROPPED) { status[p] |= 0x10u; }
        }
      else if (s->value == 1u)
        {
          assert(s->request == 1u);
          assert_children_closed();
          cleanup_started = true; disables++;
          if (scenario != DISABLE_DROPPED) { status[p] &= ~0x12u; reset_at[p] = 0; }
        }
      else
        {
          assert(s->request == 1u && s->value >= 16u && s->value <= 20u);
          if (s->value == 20u && (change[p] & 16u))
            { recovery_at[p] = now_us; }
          change[p] &= ~(1u << (s->value - 16u));
        }
      return 0;
    }
  assert(s->request_type == 0xa3u && s->request == 0 && s->length == 4u);
  if (reset_at[p] && !cleanup_started && now_us - reset_at[p] >= 20000u)
    {
      if (scenario == RESET_DISCONNECT) { status[p] &= ~1u; }
      else if (scenario == RESET_OVERCURRENT) { status[p] |= 8u; }
      else if (scenario != RESET_STUCK && scenario != RESET_DROPPED)
        { status[p] = (status[p] & ~0x10u) | 2u; change[p] |= 16u; }
      if (scenario != RESET_STUCK && scenario != RESET_DROPPED)
        {
          /* Complete only once; C_RESET must stay cleared after ACK. */
          reset_at[p] = 0;
        }
    }
  if (power_offs && scenario == RESTORE_READ_ERROR) { return -EIO; }
  if (power_offs && scenario == FINAL_OVERCURRENT) { change[p] |= 8u; }
  bytes[0] = status[p]; bytes[1] = status[p] >> 8;
  bytes[2] = change[p]; bytes[3] = change[p] >> 8;
  return 0;
}
int xhci_device_control(struct xhci_device_s *d, const struct xhci_setup_s *s,
                        const struct xhci_dma_buffer_s *data, size_t *done)
{
  uint8_t bytes[32] = { 0 };
  size_t count = s->length;
  unsigned int i = device_index(d);
  assert(d->controller == &g_xhci && d->ep0_running && watchdog);
  assert(g_xhci.devices[d->slot_id] == d);
  assert(!reserved || !reserved->controller);
  now_us += 1000u;
  if (g_xhci.command_fault) { return -EIO; }
  if (s->request_type == 0x80u && s->request == 6u && s->value == 0x100u)
    {
      bytes[0] = 18u; bytes[1] = 1u; bytes[3] = d->speed == 4u ? 3u : 2u;
      bytes[4] = !d->parent && i == 1u ? 9u : 0;
      bytes[6] = !d->parent && i == 1u ? (scenario == MULTI_CAPABLE ? 2u : 1u) : 0;
      bytes[7] = d->speed == 4u ? 9u : d->speed == 2u ? 8u : 64u;
      bytes[8] = i; bytes[9] = 0x12u; bytes[10] = i; bytes[11] = 0x34u;
      bytes[17] = 1u;
      if (count == 8u) { header_reads[i]++; }
      else { assert(count == 18u && header_reads[i] == 1u); full_reads[i]++; }
      if (d->parent && d->parent_port == 2u)
        {
          if (scenario == SHORT_HEADER && count == 8u) { count--; }
          if (scenario == CHANGED_DESCRIPTOR && count == 18u) { bytes[4]++; }
          if (scenario == EP0_TIMEOUT)
            { d->ep0_running = false; reserved = d; return -ETIMEDOUT; }
        }
    }
  else if (s->request_type == 0x80u && s->request == 6u && s->value == 0x200u)
    {
      assert(!d->parent && i == 1u && (count == 9u || count == 25u));
      bytes[0] = 9u; bytes[1] = 2u; bytes[2] = 25u;
      bytes[4] = 1u; bytes[5] = 1u; bytes[7] = 0x80u;
      bytes[9] = 9u; bytes[10] = 4u; bytes[14] = 9u;
      bytes[18] = 7u; bytes[19] = 5u;
    }
  else if (s->request_type == 0 && s->request == 9u)
    {
      assert(!d->parent && i == 1u && s->value == 1u && count == 0);
      for (unsigned int p = 1; p <= 5u; p++) { assert(full_reads[p] == 1u); }
    }
  else if (s->request_type == 0xa0u && s->request == 6u && s->value == 0x2900u)
    {
      assert(i == 1u && (count == 7u || count == 9u));
      bytes[0] = 9u; bytes[1] = 0x29u;
      bytes[2] = scenario == TOO_MANY_PORTS ? 5u : 4u;
      bytes[3] = 0x40u; bytes[5] = 10u; bytes[8] = 0xffu;
    }
  else if (s->request_type == 0xa0u && s->request == 0)
    { assert(i == 1u && count == 4u); }
  else
    {
      assert(i == 1u && !d->parent);
      int ret = port_transfer(s, bytes);
      if (ret) { return ret; }
    }
  if (count)
    { assert(data && data->size >= count && count <= sizeof(bytes)); memcpy(data->cpu, bytes, count); }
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
  if (g_xhci.command_fault) { return -EIO; }
  if (d->parent)
    {
      assert(!disables && !power_offs);
      for (unsigned int p = d->parent_port; p < 4u; p++)
        { assert(!g_xhci_children[p].controller); }
      if (scenario == CLOSE_FAIL && d->parent_port == 2u)
        { g_xhci.command_fault = true; return -EIO; }
    }
  else
    {
      assert_children_closed();
      assert(status[1] & 0x100u); assert(!(status[2] & 0x100u));
      assert(status[3] & 0x100u); assert(!(status[4] & 0x100u));
      if (d == &g_xhci.default_device) { assert(closed + 1u == 5u + children); }
    }
  g_xhci.devices[slot] = NULL; g_xhci.slot_enabled[slot] = false;
  ((uint64_t *)g_xhci.workspace.dcbaa.cpu)[slot] = 0;
  memset(d, 0, sizeof(*d)); closed++;
  return 0;
}
int xhci_stop(struct xhci_s *x)
{
  assert(watchdog && x->running); halt_calls++;
  if (scenario == HALT_FAIL || scenario == ADDRESS_HALT_FAIL) { return -ETIMEDOUT; }
  for (unsigned int i = 1; i <= 32u; i++)
    {
      if (x->devices[i]) { memset(x->devices[i], 0, sizeof(*x->devices[i])); }
      x->devices[i] = NULL; x->slot_enabled[i] = false;
    }
  x->running = false;
  return 0;
}

int main(void)
{
  for (scenario = NORMAL; scenario < SCENARIOS; scenario++)
    {
      struct raspi4b_xhci_result_s r;
      memset(&g_xhci, 0, sizeof(g_xhci));
      memset(g_xhci_children, 0, sizeof(g_xhci_children));
      memset(g_xhci_root_devices, 0, sizeof(g_xhci_root_devices));
      memset(header_reads, 0, sizeof(header_reads)); memset(full_reads, 0, sizeof(full_reads));
      memset(reset_at, 0, sizeof(reset_at)); memset(powered_at, 0, sizeof(powered_at));
      memset(recovery_at, 0, sizeof(recovery_at));
      now_us = 1000000u; children = closed = starts = stops = halt_calls = mmio_reads = 0;
      configured = resets = disables = power_offs = 0;
      watchdog = cleanup_started = injected = false; reserved = NULL;
      for (unsigned int p = 1; p <= 4u; p++)
        {
          status[p] = (p == 1u || p == 3u ? 0x100u : 0) |
            (scenario == EMPTY || (p == 4u && scenario != FOUR) ? 0 : 1u) |
            (child_speed[p] == 2u ? 0x200u : child_speed[p] == 3u ? 0x400u : 0);
          change[p] = 1u;
        }
      int ret = raspi4b_xhci_selftest(&r);
      bool success = scenario == NORMAL || scenario == EMPTY ||
                     scenario == FOUR || scenario == MULTI_CAPABLE;
      assert(success ? ret == 0 : ret < 0);
      assert(r.error == ret && starts == 1u && halt_calls == 1u);
      if (success)
        {
          unsigned int expected = scenario == EMPTY ? 0 : scenario == FOUR ? 4u : 3u;
          assert(r.child_devices == expected && r.root_devices == 5u);
          assert(r.slots_closed == expected + 5u && r.hub_cleanup_ok == 1u);
          assert(r.hub_cleanup_error == 0 && r.hub_power_before == 5u && r.hub_power_added == 10u);
          assert(r.hub_reset_attempted == (1u << expected) - 1u);
          assert(r.hub_ports_disabled == r.hub_reset_attempted);
          assert(r.hub_status_reads == 128u && r.noop_commands == 128u);
          for (unsigned int p = 1; p <= expected; p++)
            {
              const struct raspi4b_xhci_identity_s *d = &r.child_identity[p - 1u];
              assert(d->slot == 5u + p && d->parent_slot == 1u && d->parent_port == p);
              assert(d->route == p && d->speed == child_speed[p]);
              assert(d->tt_slot == (p == 3u ? 0 : 1u) && d->tt_port == (p == 3u ? 0 : p));
              assert(d->vendor == 0x1206u + p && d->product == 0x3406u + p);
              assert(header_reads[6u + p] == 1u && full_reads[6u + p] == 1u);
            }
        }
      if (scenario == POWER_ERROR) { assert(r.hub_power_added == 2u && power_offs == 1u && r.hub_cleanup_ok); }
      if (scenario == RESET_DROPPED || scenario == RESET_STUCK) { assert(ret == -ETIMEDOUT && !children); }
      if (scenario == DISABLE_DROPPED || scenario == POWER_RESTORE_DROPPED ||
          scenario == RESTORE_READ_ERROR || scenario == FINAL_OVERCURRENT || scenario == CLOSE_FAIL)
        { assert(!r.hub_cleanup_ok && r.hub_cleanup_error < 0); }
      if (scenario == DISABLE_DROPPED || scenario == CLOSE_FAIL) { assert(!power_offs); }
      if (scenario == ADDRESS_FAIL || scenario == ADDRESS_HALT_FAIL)
        { assert(!r.hub_cleanup_ok && r.hub_cleanup_error == -EIO && children == 2u && !disables); }
      if (scenario == TOO_MANY_PORTS) { assert(!configured && !resets && !power_offs); }
      if (scenario == HALT_FAIL || scenario == ADDRESS_HALT_FAIL)
        {
          struct xhci_s saved = g_xhci;
          struct xhci_device_s saved_children[4], saved_roots[4];
          memcpy(saved_children, g_xhci_children, sizeof(saved_children));
          memcpy(saved_roots, g_xhci_root_devices, sizeof(saved_roots));
          unsigned int reads = mmio_reads;
          assert(ret == -EUCLEAN && watchdog && !stops && g_xhci.running);
          assert(raspi4b_xhci_selftest(&r) == -EBUSY);
          assert(!memcmp(&saved, &g_xhci, sizeof(saved)));
          assert(!memcmp(saved_children, g_xhci_children, sizeof(saved_children)));
          assert(!memcmp(saved_roots, g_xhci_root_devices, sizeof(saved_roots)));
          assert(reads == mmio_reads && starts == 1u && halt_calls == 1u);
        }
      else { assert(!g_xhci.running && !watchdog && stops == 1u && r.stopped == 1u); }
    }
  puts("Pi 4B Hub orchestration passed: 23 scenarios, mixed-speed children, "
       "single-TT default, ordered teardown/power restore, failed-DMA quarantine.");
  return 0;
}
