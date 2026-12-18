/****************************************************************************
 * tests/usb/test_raspi4b_usb_hid_diagnostic.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual BSP lifecycle/session/owner/Hub/HID/config/xHCI. OS, watchdog,
 * register/DMA/events and target replies are modeled. No driver API stubs.
 ****************************************************************************/

#define RASPI4B_HID_TEST_MAIN hid_session_base_tests_main
#include "test_raspi4b_usb_hid.c"

uint64_t test_read_cntfrq_el0(void);
uint64_t test_read_cntvct_el0(void);
#define CONFIG_RASPI4B_USB_HID_SESSION 1
#define CONFIG_RASPI4B_USB_HID_SELFTEST 1
/* Give the wire model the actual BSP controller and resident DMA objects. */
#define g_xhci xhci
#define g_xhci_dcbaa dcbaa
#define g_xhci_scratchpad_array scratchpad_array
#define g_xhci_command_ring command_ring
#define g_xhci_event_ring event_ring
#define g_xhci_erst erst
#define g_xhci_input_context input_context
#define g_xhci_device_context device_context
#define g_xhci_ep0_ring ep0_ring
#include "bsp/arm64/raspi4b/src/raspi4b_xhci.c"

enum diagnostic_fault_e
{
  NONE, RESOURCE, APERTURE, WDT_INIT, WDT_START, WDT_STOP, ROOT_EMPTY,
  ROOT_SS, ROOT_OC, ROOT_POWER_DROP, WRONG_ID, HUB_MULTITT, HUB_LAYOUT,
  HUB_DISABLE_DROP, HUB_POWER_DROP, HUB_GANGED, HUB_NO_SWITCH, HUB_RESERVED,
  HALT_STUCK, CRC_MISMATCH,
  CONTROL_OMIT, CONTROL_SHORT, COMMAND_FAIL, COMMAND_OMIT, REPEAT_CHANGED,
  INPUT_NAK, INPUT_EMPTY, INPUT_BAD, INPUT_ERROR, INPUT_STALL, INPUT_EXTRA,
  INPUT_DEADLINE, INPUT_CLOCK, INPUT_BACKWARD, INPUT_LATE_POLL, HUB_ID,
};

static enum diagnostic_fault_e diagnostic_fault;
static unsigned int inject_at;
static unsigned int setups;
static unsigned int command_count;
static unsigned int watchdog_starts;
#ifndef TEST_REAL_PM_GUARD
static unsigned int watchdog_stops;
#endif
static unsigned int diagnostic_cases;
static unsigned int root_writes;
static unsigned int child_writes;
static unsigned int root_read8;
static unsigned int target_read8;
static bool setup_has_data[128];
static bool watchdog;
static bool hub_target;
static bool initially_powered;
static uint16_t hub_status;
static uint16_t hub_change;
#ifdef TEST_REAL_PM_GUARD
/* Keep the PM clock monotonic across successful USB fixture sessions. */
static uint64_t pm_epoch;
static uint64_t pm_expiry;
static uint32_t pm_control, pm_ticks;
static unsigned int pm_writes;
static unsigned int pm_drop_write;

static bool pm_read(uintptr_t address, uint32_t *value)
{
  if (address < XHCI_PM_BASE || address >= XHCI_PM_BASE + XHCI_PM_SIZE)
    { return false; }
  switch (address - XHCI_PM_BASE)
    {
      case 0x1c: *value = pm_control; break;
      case 0x24:
        *value = watchdog && pm_expiry > pm_epoch + fake.elapsed_us ?
          (uint32_t)((pm_expiry - pm_epoch - fake.elapsed_us) * 65536u /
                     1000000u) : watchdog ? 0 : pm_ticks;
        break;
      default: assert(0);
    }
  return true;
}

static bool pm_write(uintptr_t address, uint32_t value)
{
  if (address < XHCI_PM_BASE || address >= XHCI_PM_BASE + XHCI_PM_SIZE)
    { return false; }
  assert((value >> 24) == 0x5a);
  pm_writes++;
  if (pm_writes == pm_drop_write) { return true; }
  value &= 0xffffffu;
  switch (address - XHCI_PM_BASE)
    {
      case 0x1c:
        pm_control = value;
        watchdog = (value & 0x30u) == 0x20u;
        break;
      case 0x24:
        pm_ticks = value & 0xfffffu;
        pm_expiry = pm_epoch + fake.elapsed_us +
                    ((uint64_t)pm_ticks * 1000000u + 65535u) / 65536u;
        break;
      default: assert(0);
    }
  return true;
}
#endif
static void diagnostic_deliver(void);
static const uint8_t hub_config[] =
{
  9, 2, 25, 0, 1, 1, 0, 0xe0, 0,
  9, 4, 0, 0, 1, 9, 0, 0, 0,
  7, 5, 0x81, 3, 1, 0, 12,
};
static const uint8_t hub_descriptor[] = { 9, 0x29, 4, 0x29, 0, 1, 0, 0, 255 };

uint64_t test_read_cntfrq_el0(void)
{ return diagnostic_fault == INPUT_CLOCK && bh.normal ? 500 : 1000000; }
uint64_t test_read_cntvct_el0(void)
{
  uint64_t value = fake.elapsed_us;
#ifdef TEST_REAL_PM_GUARD
  value += pm_epoch;
#endif
  return diagnostic_fault == INPUT_BACKWARD && bh.normal ? 0 : value;
}
const char *fdt_get(void) { return "model"; }
uint32_t fdt_get_size(void) { return 6; }

int raspi4b_pcie_resources(const void *fdt, unsigned int size,
                            struct raspi4b_pcie_resources_s *r)
{
  assert(raspi4b_xhci_owner_held() && fdt != NULL && size == 6);
  if (diagnostic_fault == RESOURCE) { return -ENODEV; }
  *r = bh_resources;
  if (diagnostic_fault == APERTURE) { r->dma_size = 1; }
  return 0;
}

#ifndef TEST_REAL_PM_GUARD
int bcm2835_pm_wdt_initialize(struct bcm2835_pm_wdt_s *w,
                              uintptr_t base, size_t size)
{
  assert(raspi4b_xhci_owner_held() && !watchdog);
  assert(base == XHCI_PM_BASE && size == XHCI_PM_SIZE);
  w->base = base;
  return diagnostic_fault == WDT_INIT ? -EIO : 0;
}

int bcm2835_pm_wdt_start(struct bcm2835_pm_wdt_s *w, unsigned int seconds)
{
  assert(raspi4b_xhci_owner_held() && w->base && seconds == 15 && !watchdog);
  if (diagnostic_fault == WDT_START) { return -EIO; }
  watchdog_starts++;
  watchdog = true;
  return 0;
}

int bcm2835_pm_wdt_stop(struct bcm2835_pm_wdt_s *w)
{
  assert(raspi4b_xhci_owner_held() && w->base && watchdog && !xhci.running);
  assert(!raspi4b_usb_hid_retained());
  if (diagnostic_fault == WDT_STOP) { return -EIO; }
  watchdog_stops++;
  watchdog = false;
  return 0;
}
#endif

void up_udelay(unsigned int us)
{
  assert(raspi4b_xhci_owner_held() && watchdog);
  fake_delay_us(&fake, us);
  diagnostic_deliver();
}
void up_flush_dcache(uintptr_t begin, uintptr_t end)
{ assert(watchdog && end >= begin); fake_flush(&fake, (void *)begin, end - begin); }
void up_invalidate_dcache(uintptr_t begin, uintptr_t end)
{
  assert(watchdog && end >= begin);
  if (diagnostic_fault == INPUT_LATE_POLL && bh.normal && !bh.held &&
      begin == (uintptr_t)bh.report_dma && end - begin == 8u)
    { fake.elapsed_us += 20000u; }
  fake_invalidate(&fake, (void *)begin, end - begin);
}

uint32_t getreg32(unsigned long address)
{
#ifdef TEST_REAL_PM_GUARD
  uint32_t value;
  if (pm_read(address, &value)) { return value; }
#endif
  assert(raspi4b_xhci_owner_held() && watchdog);
  assert(address >= RASPI4B_PCIE_CPU_WINDOW_BASE);
  return fake_read32(&fake, address - RASPI4B_PCIE_CPU_WINDOW_BASE + FAKE_MMIO_BASE);
}

void putreg32(uint32_t value, unsigned long address)
{
#ifdef TEST_REAL_PM_GUARD
  if (pm_write(address, value)) { return; }
#endif
  assert(raspi4b_xhci_owner_held() && watchdog);
  assert(address >= RASPI4B_PCIE_CPU_WINDOW_BASE);
  uintptr_t offset = address - RASPI4B_PCIE_CPU_WINDOW_BASE;
  uintptr_t mapped = FAKE_MMIO_BASE + offset;
  uint8_t reply[64] = { 0 };
  uint8_t *destination = NULL;
  unsigned int reply_length = 0;
  bool old_omit = fake.omit_control_status;
  bool old_short = fake.short_transfer;
  unsigned int old_command_fail = fake.command_fail_type;
  unsigned int old_command_omit = fake.command_omit_type;
  if (diagnostic_fault == HALT_STUCK && offset == FAKE_USBCMD_OFFSET &&
      !(value & 1u) && command_count)
    { fake.halt_stuck = true; }
  if (offset >= FAKE_SP_OFFSET && offset < FAKE_SP_OFFSET + 5u * 16u)
    {
      assert(offset == FAKE_SP_OFFSET); /* Every other root is untouched. */
      root_writes++;
      if (!(value & (1u << 9)))
        {
          for (unsigned int slot = 1; slot <= xhci.max_slots; slot++)
            { assert(!xhci.slot_enabled[slot] && !xhci.devices[slot]); }
        }
      if (diagnostic_fault == ROOT_POWER_DROP && !(value & (1u << 4))) { return; }
    }
  if (offset == FAKE_DB_OFFSET)
    {
      unsigned int c = fake.command_consumer, cycle = fake.command_cycle;
      struct xhci_trb_s *cmd = consume_trb(command_ring, XHCI_DEFAULT_COMMAND_TRBS, &c, &cycle);
      unsigned int type = cmd->control >> 10 & 63u;
      unsigned int slot = cmd->control >> 24;
      command_count++;
      if (type == 10 && slot == 1 && hub_target)
        {
          for (unsigned int i = 0; i < 4; i++)
            { assert(g_xhci_children[i].controller == NULL); }
        }
      if (command_count == inject_at && diagnostic_fault == COMMAND_FAIL)
        { fake.command_fail_type = type; }
      if (command_count == inject_at && diagnostic_fault == COMMAND_OMIT)
        { fake.command_omit_type = type; }
    }
  if (offset > FAKE_DB_OFFSET && offset <= FAKE_DB_OFFSET + 32u * 4u && value == 1)
    {
      unsigned int slot = (offset - FAKE_DB_OFFSET) / 4u;
      struct fake_device_s *dev = &fake.devices[slot];
      unsigned int c = dev->consumer, cycle = dev->cycle;
      struct xhci_trb_s *setup = consume_trb(dev->ring, XHCI_DEFAULT_EP0_TRBS, &c, &cycle);
      unsigned int type = setup->parameter & 255u;
      unsigned int req = setup->parameter >> 8 & 255u;
      unsigned int val = setup->parameter >> 16 & 65535u;
      unsigned int index = setup->parameter >> 32 & 65535u;
      unsigned int len = setup->parameter >> 48;
      bool parent = hub_target && slot == 1;
      setups++;
      assert(setups < sizeof(setup_has_data) / sizeof(setup_has_data[0]));
      setup_has_data[setups] = len != 0;
      if (setups == inject_at)
        {
          if (diagnostic_fault == CONTROL_OMIT) { fake.omit_control_status = true; }
          if (diagnostic_fault == CONTROL_SHORT && len) { fake.short_transfer = true; }
        }
      if (len && (type & 128u))
        {
          struct xhci_trb_s *data = consume_trb(dev->ring, XHCI_DEFAULT_EP0_TRBS, &c, &cycle);
          destination = (uint8_t *)(uintptr_t)(data->parameter - FAKE_BUS_OFFSET);
          reply_length = len;
          assert(len <= sizeof(reply));
        }
      if (type == 0x80 && req == 6 && val == 0x100)
        {
          assert(len == 8 || len == 18);
          memcpy(reply, bh.identity, sizeof(bh.identity));
          if (parent)
            {
              reply[4] = 9; reply[6] = diagnostic_fault == HUB_MULTITT ? 2 : 1;
              reply[7] = 64;
              reply[8] = 9; reply[9] = 0x21; reply[10] = 0x31; reply[11] = 0x34;
              if (diagnostic_fault == HUB_ID) { reply[8] ^= 1; }
              reply[17] = 1;
            }
          else if (diagnostic_fault == WRONG_ID) { reply[8] ^= 1; }
          if (len == 8) { if (parent) { root_read8++; } else { target_read8++; } }
        }
      else if (type == 0x80 && req == 6 && (val >> 8) == 2)
        {
          const uint8_t *cfg = parent ? hub_config : config;
          assert(index == 0 && (val & 255u) == (parent ? 0u : 4u));
          memcpy(reply, cfg, len);
          if (parent && diagnostic_fault == HUB_LAYOUT) { reply[2]++; }
        }
      else if (type == 0 && req == 9)
        {
          assert(index == 0 && !len && val == 1u);
          if (!parent)
            {
              bh.device = xhci.devices[slot];
              assert(bh.device->bulk[3] && !bh.device->bulk[2]);
            }
        }
      else if (type == 0xa0 && req == 6 && val == 0x2900)
        {
          assert(parent && (len == 7 || len == 9));
          memcpy(reply, hub_descriptor, len);
          if (diagnostic_fault >= HUB_GANGED && diagnostic_fault <= HUB_RESERVED)
            { reply[3] = (reply[3] & ~3u) | (diagnostic_fault - HUB_GANGED == 0 ? 0u :
                                            diagnostic_fault - HUB_GANGED == 1 ? 2u : 3u); }
        }
      else if (type == 0xa0 && req == 0)
        { assert(parent && !index && !val && len == 4); }
      else if (type == 0xa3 && req == 0)
        {
          assert(parent && index == bh_selector.hub_port && !val && len == 4);
          reply[0] = hub_status; reply[1] = hub_status >> 8;
          reply[2] = hub_change; reply[3] = hub_change >> 8;
        }
      else if (type == 0x23 && (req == 3 || req == 1))
        {
          assert(parent && index == bh_selector.hub_port && !len);
          child_writes++;
          if (val == 8) { assert(diagnostic_fault < HUB_GANGED || diagnostic_fault > HUB_RESERVED); }
          if (val == 8 && req == 3) { hub_status |= 0x100; }
          else if (val == 8 && req == 1)
            { if (diagnostic_fault != HUB_POWER_DROP) { hub_status &= ~0x100u; } }
          else if (val == 4 && req == 3)
            { hub_status |= 2; hub_change |= 16; }
          else if (val == 1 && req == 1)
            {
              assert(!g_xhci_children[bh_selector.hub_port - 1].controller);
              if (diagnostic_fault != HUB_DISABLE_DROP) { hub_status &= ~2u; }
            }
          else if (val == 20 && req == 1) { hub_change &= ~16u; }
          else { assert(0); }
        }
      else if (type == 0x21 || type == 0xa1)
        {
          assert(!parent && index == 9 && !val && bh.device->configuration == 1);
          static const unsigned int requests[] = { 11, 3, 10, 2 };
          unsigned int step = bh.controls;
#ifdef TEST_HID_REPEAT_CONTROL
          step %= bh_selector.protocol == 1u ? 4u : 2u;
#endif
          assert(step < 4u && req == requests[step]);
          assert(type == (step & 1u ? 0xa1u : 0x21u) && len == (step & 1u));
          bh.controls++;
        }
      else { assert(0); }
    }
  /* Configuration replies are supplied above independently for each slot. */
  fake.configuration = NULL;
  fake_write32(&fake, mapped, value);
  if (destination) { memcpy(destination, reply, reply_length); }
  fake.command_fail_type = old_command_fail;
  fake.command_omit_type = old_command_omit;
  fake.omit_control_status = old_omit;
  fake.short_transfer = old_short;
}

static struct raspi4b_xhci_hid_plan_s plan;
static uint8_t input_bytes[32][8];
static unsigned int input_lengths[32];
static unsigned int input_count;
static unsigned int input_next;
static uint64_t input_start;
static unsigned int input_delay_ms;

static void diagnostic_deliver(void)
{
  if (!bh.held || diagnostic_fault == INPUT_NAK || input_next == input_count ||
      fake.elapsed_us - input_start < input_delay_ms * 1000u)
    { return; }
  unsigned int code = diagnostic_fault == INPUT_STALL ? 6u :
                       input_lengths[input_next] == 8u ? 1u : 13u;
  bh_send(input_bytes[input_next], input_lengths[input_next], code);
  input_next++;
}

static bool diagnostic_normal(unsigned int slot, unsigned int id,
  struct xhci_trb_s *trb)
{
  assert(raspi4b_xhci_owner_held() && watchdog && bh.device &&
         slot == bh.device->slot_id && id == 3u && !bh.held);
  struct raspi4b_xhci_hid_result_s nested;
  struct raspi4b_xhci_result_s broad;
  unsigned int writes = fake.mmio_writes, locks = owner_fixture.locks;
  assert(raspi4b_xhci_hid_selftest(&plan, &nested) == -EDEADLK);
  assert(raspi4b_xhci_selftest(&broad) == -EDEADLK);
  assert(fake.mmio_writes == writes && owner_fixture.locks == locks);
  bh.endpoint = bh.device->bulk[id]->interrupt;
  assert(bh.endpoint && bh.endpoint->pending && trb->status == 8u);
  bh.report_dma = (void *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
  fake.devices[slot].output[id * 8u] =
    (fake.devices[slot].output[id * 8u] & ~7u) | 1u;
  fake.devices[slot].bulk[id].stopped = false;
  bh.held = trb; bh.normal++; input_start = fake.elapsed_us;
  diagnostic_deliver();
  return true;
}

static void diagnostic_context(unsigned int slot, unsigned int id, const uint32_t *ep)
{
  assert(raspi4b_xhci_owner_held() && watchdog && id == 3u);
  unsigned int exponent = xhci.devices[slot]->speed == 3u ? 9u : 6u;
  assert(ep[0] == exponent << 16 && ep[1] == (8u << 16 | 0x3eu) &&
         ep[4] == (8u << 16 | 8u));
}

static void diagnostic_prepare(bool child, unsigned int speed, bool power,
  unsigned int protocol)
{
  assert(!raspi4b_usb_hid_retained() && !watchdog && !xhci.running);
#ifdef TEST_REAL_PM_GUARD
  pm_epoch += fake.elapsed_us;
#endif
  fake_reset(); memset(&bh, 0, sizeof(bh));
  memset(g_xhci_children, 0, sizeof(g_xhci_children));
  g_xhci_target_fault = false; /* New simulated board, no recovery API. */
  hub_target = child; initially_powered = power;
  bh_selector = (struct raspi4b_usb_hid_selector_s)
    { 1, child ? 3u : 0u, 0x1234, 0x5678, 4, 9, protocol, 100 };
  plan = (struct raspi4b_xhci_hid_plan_s)
    { bh_selector, 2, protocol == 1u ? 0x6d457a5cu : 0xdc7f823cu, 20 };
  bh_resources = (struct raspi4b_pcie_resources_s)
    { .cpu_address = RASPI4B_PCIE_CPU_WINDOW_BASE,
      .window_size = RASPI4B_PCIE_CPU_WINDOW_SIZE,
      .dma_address = FAKE_BUS_OFFSET, .dma_size = UINT64_MAX - FAKE_BUS_OFFSET + 1 };
  fake_write_reg(FAKE_SP_OFFSET, (power ? 1u << 9 : 0) | 1u |
                                 ((child ? 3u : speed) << 10));
  if (diagnostic_fault == ROOT_EMPTY) { fake.regs[FAKE_SP_OFFSET / 4] &= ~1u; }
  if (diagnostic_fault == ROOT_SS) { fake_write_reg(FAKE_SP_OFFSET, 1u | (4u << 10)); }
  if (diagnostic_fault == ROOT_OC) { fake.regs[FAKE_SP_OFFSET / 4] |= 8; }
  fake.consume_rings = true;
  uint8_t descriptor[] =
    { 18, 1, 0, 2, 0, 0, 0, speed == 2u ? 8 : 64,
      0x34, 0x12, 0x78, 0x56, 0, 1, 0, 0, 0, 5 };
  memcpy(bh.identity, descriptor, sizeof(descriptor));
  uint8_t descriptors[] =
    { 9, 2, 41, 0, 1, 1, 0, 0x80, 50, 9, 4, 9, 0, 2, 3, 1, protocol, 0,
      9, 0x21, 0x11, 1, 0, 1, 0x22, 63, 0,
      7, 5, 0x81, 3, 8, 0, 10, 7, 5, 1, 3, 1, 0, 10 };
  memcpy(config, descriptors, sizeof(config));
  hub_status = 1u | (speed == 3u ? 0x400u : speed == 2u ? 0x200u : 0) |
                    (power ? 0x100u : 0);
  hub_change = 0;
  setups = command_count = root_writes = child_writes = root_read8 = target_read8 = 0;
  memset(setup_has_data, 0, sizeof(setup_has_data));
  memset(input_bytes, 0, sizeof(input_bytes));
  for (unsigned int n = 0; n < 32u; n++) { input_lengths[n] = protocol == 1u ? 8u : 3u; }
  if (protocol == 1u) { input_bytes[0][2] = 4; }
  else { input_bytes[0][0] = 1; input_bytes[0][1] = 255; input_bytes[0][2] = 2; }
  input_count = 2; input_next = 0; input_start = 0; input_delay_ms = 1;
  if (diagnostic_fault == CRC_MISMATCH) { plan.expected_crc ^= 1; }
  if (diagnostic_fault == INPUT_EMPTY)
    {
      memset(input_bytes, 0, sizeof(input_bytes));
      input_count = 32;
      input_delay_ms = 0; /* Ready at submit: exercise the empty-report delay. */
    }
  if (diagnostic_fault == INPUT_BAD) { input_lengths[0] = 2; }
  if (diagnostic_fault == INPUT_ERROR) { input_bytes[0][2] = 1; }
  if (diagnostic_fault == INPUT_EXTRA)
    { input_bytes[0][0] = 2; plan.expected_events = 1; }
  if (diagnostic_fault == INPUT_DEADLINE)
    { plan.timeout_ms = input_delay_ms; }
  fake.normal_trb_hook = diagnostic_normal;
  fake.endpoint_context_hook = diagnostic_context;
}

static struct raspi4b_xhci_hid_result_s diagnostic_run(int expected)
{
  uint32_t other[4];
  for (unsigned int p = 1; p < 5u; p++)
    {
      other[p - 1] = 0x120000u | (p << 10) | 1u;
      fake_write_reg(FAKE_SP_OFFSET + p * 16u, other[p - 1]);
    }
  struct raspi4b_xhci_hid_result_s result;
  int ret = raspi4b_xhci_hid_selftest(&plan, &result);
  assert(!owner_fixture.sched_depth && !raspi4b_xhci_owner_held());
  if (expected == 0)
    {
      if (ret) { fprintf(stderr, "HID diagnostic fault%d ret%d stage%u/%u cleanup%d\n",
                         diagnostic_fault, ret, result.host.stage, result.hid.stage,
                         result.host.cleanup_error); }
      assert(!ret && !result.host.error && !result.host.operation_error &&
             !result.host.cleanup_error && !result.host.owner_error &&
             result.host.stage == 10u && result.hid.stage == 7u);
      assert(result.host.stopped && result.host.watchdog_stopped &&
             result.host.root_power_restored && !result.host.session_retained && !watchdog);
      assert(result.host.slots_closed == (hub_target ? 2u : 1u));
      assert(result.events == plan.expected_events && result.crc == plan.expected_crc);
      for (unsigned int n = 0; n < result.events; n++)
        {
          const struct usb_hid_boot_event_s *e = &result.input[n];
          if (plan.selector.protocol == 1u)
            { assert(e->type == 1u && e->usage == 4u && e->value == !(n & 1u)); }
          else
            { assert(e->type == 2u && e->buttons == (n == 0) &&
                     e->dx == (n == 0 ? -1 : 0) && e->dy == (n == 0 ? 2 : 0)); }
        }
      assert(result.reports == input_count && input_next == input_count);
      assert(result.host.target.vendor == bh_selector.vendor &&
             result.host.target.product == bh_selector.product);
      assert(target_read8 == 1u && root_read8 == (unsigned int)hub_target);
      if (hub_target)
        { assert(result.host.hub_port_restored && result.host.target.route == 3u && !(hub_status & 2u)); }
      assert(((fake_read_reg(FAKE_SP_OFFSET) >> 9) & 1u) == initially_powered);
    }
  else
    {
      if (!ret) { fprintf(stderr, "HID diagnostic fault%d at%u unexpectedly passed\n",
                          diagnostic_fault, inject_at); }
      assert(ret < 0 && result.host.error == ret);
      if (expected != -1) { assert(ret == expected); }
      if (diagnostic_fault == INPUT_EMPTY) { assert(result.reports < 32u); }
      if (diagnostic_fault == INPUT_DEADLINE) { assert(result.released == 0u); }
      if (diagnostic_fault == INPUT_LATE_POLL)
        { assert(!result.reports && !result.events && result.released == 1u); }
      if (result.host.cleanup_error)
        {
          assert(ret == -EUCLEAN && g_xhci_target_fault &&
                 !result.host.watchdog_stopped && watchdog);
          unsigned int writes = fake.mmio_writes, starts = watchdog_starts;
          struct raspi4b_xhci_hid_result_s retry;
          struct raspi4b_xhci_result_s broad;
          assert(raspi4b_xhci_hid_selftest(&plan, &retry) == -EUCLEAN);
          assert(raspi4b_xhci_selftest(&broad) == -EUCLEAN);
          assert(fake.mmio_writes == writes && watchdog_starts == starts);
        }
      else { assert(!watchdog && !g_xhci_target_fault); }
    }
  for (unsigned int p = 1; p < 5u; p++)
    { assert(other[p - 1] == fake_read_reg(FAKE_SP_OFFSET + p * 16u)); }
  assert(!fake.class_reset_requests && !fake.clear_halt_requests);
  /* Observe quarantine first; then stop/drain the old model before creating
   * another simulated board. This is not a production recovery path.
   */
  if (watchdog || xhci.running || raspi4b_usb_hid_retained())
    {
      const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
      assert(owner->lock(owner->context) == 0);
      enum diagnostic_fault_e saved = diagnostic_fault;
      diagnostic_fault = NONE; fake.halt_stuck = false;
      assert(xhci_stop(&xhci) == 0);
      struct raspi4b_hid_request_s request = { &plan, &result };
      assert(raspi4b_hid_finish(&request) == 0);
      diagnostic_fault = saved; watchdog = false;
      assert(owner->unlock(owner->context) == 0);
    }
  assert(!raspi4b_usb_hid_retained());
  diagnostic_cases++;
  return result;
}

static void diagnostic_admission(void)
{
  diagnostic_fault = NONE;
  diagnostic_prepare(false, 3, false, 1);
  struct raspi4b_xhci_hid_plan_s good = plan;
  struct raspi4b_xhci_hid_result_s result;
  unsigned int writes = fake.mmio_writes, starts = watchdog_starts;
  assert(raspi4b_xhci_hid_selftest(&plan, NULL) == -EINVAL);
  assert(raspi4b_xhci_hid_selftest(NULL, &result) == -EINVAL);
  for (unsigned int n = 0; n < 12u; n++)
    {
      plan = good;
      if (n == 0) { plan.selector.root_port = 0; }
      if (n == 1) { plan.selector.hub_port = 5; }
      if (n == 2) { plan.selector.vendor = 0; }
      if (n == 3) { plan.selector.product = 65536; }
      if (n == 4) { plan.selector.configuration_index = 256; }
      if (n == 5) { plan.selector.interface_number = 256; }
      if (n == 6) { plan.selector.protocol = 3; }
      if (n == 7) { plan.selector.power_budget_ma = 501; }
      if (n == 8) { plan.expected_events = 0; }
      if (n == 9) { plan.expected_events = 33; }
      if (n == 10) { plan.timeout_ms = 0; }
      if (n == 11) { plan.timeout_ms = 5001; }
      assert(raspi4b_xhci_hid_selftest(&plan, &result) == -EINVAL &&
             !result.host.stage && result.host.operation_error == -EINVAL);
    }
  plan = good;
  xhci.running = true;
  assert(raspi4b_xhci_hid_selftest(&plan, &result) == -EBUSY && !result.host.stage);
  xhci.running = false; owner_fixture.irq = true;
  assert(raspi4b_xhci_hid_selftest(&plan, &result) == -EPERM);
  owner_fixture.irq = false; owner_fixture.lock_error = -ETIMEDOUT;
  assert(raspi4b_xhci_hid_selftest(&plan, &result) == -ETIMEDOUT);
  owner_fixture.lock_error = 0;
  assert(writes == fake.mmio_writes && starts == watchdog_starts && !setups);
  diagnostic_cases += 17;
}

static void diagnostic_retained_guard(void)
{
  /* A fully Halted controller still cannot be reinitialized while a class
   * retains old objects/input. No sticky diagnostic fault is involved here.
   */
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  assert(owner->lock(owner->context) == 0);
  bh_start(1, 0, 1, false);
  struct raspi4b_usb_hid_result_s bound;
  assert(bh_open(&bound) == 0 && xhci_stop(&xhci) == 0);
  assert(owner->unlock(owner->context) == 0);
  g_xhci_target_fault = false;
  plan = (struct raspi4b_xhci_hid_plan_s){ bh_selector, 2, 0x6d457a5cu, 20 };
  unsigned int writes = fake.mmio_writes, starts = watchdog_starts;
  struct raspi4b_xhci_hid_result_s result;
  struct raspi4b_xhci_result_s broad;
  assert(raspi4b_xhci_hid_selftest(&plan, &result) == -EBUSY &&
         !result.host.stage && result.host.session_retained);
  assert(raspi4b_xhci_selftest(&broad) == -EBUSY);
  assert(fake.mmio_writes == writes && watchdog_starts == starts);
  assert(owner->lock(owner->context) == 0);
  assert(raspi4b_usb_hid_release() == 0 && raspi4b_usb_hid_retire() == 0);
  assert(owner->unlock(owner->context) == 0);
  diagnostic_cases++;
}

#ifndef RASPI4B_HID_DIAGNOSTIC_TEST_MAIN
#define RASPI4B_HID_DIAGNOSTIC_TEST_MAIN main
#endif
int RASPI4B_HID_DIAGNOSTIC_TEST_MAIN(void)
{
  unsigned int setup_counts[2] = { 0 }, command_counts[2] = { 0 };
  bool data[2][128] = { { 0 } };
  diagnostic_retained_guard(); diagnostic_admission();
  for (unsigned int child = 0; child < 2u; child++)
    for (unsigned int speed = 1; speed <= 3u; speed++)
      for (unsigned int power = 0; power < 2u; power++)
        for (unsigned int protocol = 1; protocol <= 2u; protocol++)
          {
            diagnostic_fault = NONE; inject_at = 0;
            diagnostic_prepare(child, speed, power, protocol);
            struct raspi4b_xhci_hid_result_s r = diagnostic_run(0);
            assert(r.released == 0 && r.events == 2u);
            if (speed == 3u && !power && protocol == 1u)
              {
                setup_counts[child] = setups; command_counts[child] = command_count;
                memcpy(data[child], setup_has_data, sizeof(setup_has_data));
              }
          }
  /* Expected CRCs were independently generated using Python zlib over
   * struct.pack('<BBBBhh', ...), never by the production CRC helper.
   */
  diagnostic_fault = NONE;
  diagnostic_prepare(true, 2, false, 1);
  input_count = 1; plan.expected_events = 1; plan.expected_crc = 0x969b2841u;
  assert(diagnostic_run(0).released == 1u);
  diagnostic_prepare(false, 1, true, 2);
  input_count = 1; plan.expected_events = 1; plan.expected_crc = 0x48cca13au;
  assert(diagnostic_run(0).released == 1u);
  diagnostic_prepare(true, 3, true, 1);
  for (unsigned int n = 0; n < 32u; n++) { input_bytes[n][2] = n & 1u ? 0 : 4; }
  input_count = 32; plan.expected_events = 32; plan.expected_crc = 0xbd09823du;
  plan.timeout_ms = 100;
  assert(diagnostic_run(0).events == 32u);
  for (unsigned int child = 0; child < 2u; child++)
    {
      for (unsigned int fault = RESOURCE; fault <= CRC_MISMATCH; fault++)
        {
          if (!child && fault >= HUB_MULTITT && fault <= HUB_RESERVED) { continue; }
          diagnostic_fault = fault; inject_at = 0;
          diagnostic_prepare(child, 3, false, 1); diagnostic_run(-1);
        }
      for (unsigned int point = 1; point <= setup_counts[child]; point++)
        for (unsigned int short_data = 0; short_data < 2u; short_data++)
          {
            if (short_data && !data[child][point]) { continue; }
            diagnostic_fault = short_data ? CONTROL_SHORT : CONTROL_OMIT; inject_at = point;
            diagnostic_prepare(child, 3, false, 1); diagnostic_run(-1);
          }
      for (unsigned int point = 1; point <= command_counts[child]; point++)
        for (unsigned int omit = 0; omit < 2u; omit++)
          {
            diagnostic_fault = omit ? COMMAND_OMIT : COMMAND_FAIL; inject_at = point;
            diagnostic_prepare(child, 3, false, 1); diagnostic_run(-1);
          }
    }
  for (unsigned int fault = HUB_GANGED; fault <= HUB_NO_SWITCH; fault++)
    {
      diagnostic_fault = fault; inject_at = 0;
      diagnostic_prepare(true, 3, true, 1); diagnostic_run(0);
    }
  static const struct { enum diagnostic_fault_e fault; int error; } faults[] =
    {
      { INPUT_NAK, -ETIMEDOUT }, { INPUT_EMPTY, -ETIMEDOUT },
      { INPUT_BAD, -EPROTO }, { INPUT_ERROR, -EPROTO }, { INPUT_STALL, -EPIPE },
      { INPUT_EXTRA, -EOVERFLOW }, { INPUT_DEADLINE, -ETIMEDOUT },
      { INPUT_CLOCK, -EIO }, { INPUT_BACKWARD, -EIO }, { CRC_MISMATCH, -EILSEQ },
      { INPUT_LATE_POLL, -ETIMEDOUT }, { HUB_ID, -ENODEV },
    };
  for (unsigned int n = 0; n < sizeof(faults) / sizeof(faults[0]); n++)
    {
      diagnostic_fault = faults[n].fault; inject_at = 0;
      diagnostic_prepare(true, 2, false, 1); diagnostic_run(faults[n].error);
    }
  printf("Pi 4B actual HID diagnostic passed: %u BSP/wire cases; selected root/Hub, LS/FS/HS, exact independent event count/CRC/deadline, watchdog, close/Halt/drain/release/retire and quarantine verified.\n",
           diagnostic_cases);
  return 0;
}
