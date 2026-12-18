/****************************************************************************
 * tests/usb/test_raspi4b_usb_storage_diagnostic.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual BSP lifecycle/session/owner/Hub/SCSI/MSC/BOT/xHCI. OS, watchdog,
 * register/DMA/events and target replies are modeled. No driver API stubs.
 ****************************************************************************/

#define RASPI4B_STORAGE_TEST_MAIN storage_session_base_tests_main
#include "test_raspi4b_usb_storage.c"

uint64_t test_read_cntfrq_el0(void);
uint64_t test_read_cntvct_el0(void);
#define CONFIG_RASPI4B_USB_STORAGE_SESSION 1
#define CONFIG_RASPI4B_USB_STORAGE_SELFTEST 1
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
};

static enum diagnostic_fault_e diagnostic_fault;
static unsigned int inject_at;
static unsigned int setups;
static unsigned int command_count;
static unsigned int watchdog_starts;
static unsigned int watchdog_stops;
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
static const uint8_t hub_config[] =
{
  9, 2, 25, 0, 1, 1, 0, 0xe0, 0,
  9, 4, 0, 0, 1, 9, 0, 0, 0,
  7, 5, 0x81, 3, 1, 0, 12,
};
static const uint8_t hub_descriptor[] = { 9, 0x29, 4, 0x29, 0, 1, 0, 0, 255 };

uint64_t test_read_cntfrq_el0(void) { return 1000000; }
uint64_t test_read_cntvct_el0(void) { return fake.elapsed_us; }
const char *fdt_get(void) { return "model"; }
uint32_t fdt_get_size(void) { return 6; }

int raspi4b_pcie_resources(const void *fdt, unsigned int size,
                            struct raspi4b_pcie_resources_s *r)
{
  assert(raspi4b_xhci_owner_held() && fdt != NULL && size == 6);
  if (diagnostic_fault == RESOURCE) { return -ENODEV; }
  *r = resources;
  if (diagnostic_fault == APERTURE) { r->dma_size = 1; }
  return 0;
}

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
  assert(!raspi4b_usb_storage_retained());
  if (diagnostic_fault == WDT_STOP) { return -EIO; }
  watchdog_stops++;
  watchdog = false;
  return 0;
}

void up_udelay(unsigned int us)
{
  assert(raspi4b_xhci_owner_held() && watchdog);
  fake_delay_us(&fake, us);
}
void up_flush_dcache(uintptr_t begin, uintptr_t end)
{ assert(watchdog && end >= begin); storage_flush(&fake, (void *)begin, end - begin); }
void up_invalidate_dcache(uintptr_t begin, uintptr_t end)
{ assert(watchdog && end >= begin); storage_invalidate(&fake, (void *)begin, end - begin); }

uint32_t getreg32(unsigned long address)
{
  assert(raspi4b_xhci_owner_held() && watchdog);
  assert(address >= RASPI4B_PCIE_CPU_WINDOW_BASE);
  return fake_read32(&fake, address - RASPI4B_PCIE_CPU_WINDOW_BASE + FAKE_MMIO_BASE);
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(raspi4b_xhci_owner_held() && watchdog);
  assert(address >= RASPI4B_PCIE_CPU_WINDOW_BASE);
  uintptr_t offset = address - RASPI4B_PCIE_CPU_WINDOW_BASE;
  uintptr_t mapped = FAKE_MMIO_BASE + offset;
  uint8_t reply[32] = { 0 };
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
          memcpy(reply, identity, sizeof(identity));
          if (parent)
            {
              reply[4] = 9; reply[6] = diagnostic_fault == HUB_MULTITT ? 2 : 1;
              reply[7] = 64;
              reply[8] = 9; reply[9] = 0x21; reply[10] = 0x31; reply[11] = 0x34;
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
          assert(index == 0 && !len && val == (parent ? 1u : 17u));
          if (!parent)
            {
              storage_device = xhci.devices[slot];
              assert(storage_device->bulk[31] && storage_device->bulk[2]);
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
          assert(parent && index == selector.hub_port && !val && len == 4);
          reply[0] = hub_status; reply[1] = hub_status >> 8;
          reply[2] = hub_change; reply[3] = hub_change >> 8;
        }
      else if (type == 0x23 && (req == 3 || req == 1))
        {
          assert(parent && index == selector.hub_port && !len);
          child_writes++;
          if (val == 8) { assert(diagnostic_fault < HUB_GANGED || diagnostic_fault > HUB_RESERVED); }
          if (val == 8 && req == 3) { hub_status |= 0x100; }
          else if (val == 8 && req == 1)
            { if (diagnostic_fault != HUB_POWER_DROP) { hub_status &= ~0x100u; } }
          else if (val == 4 && req == 3)
            { hub_status |= 2; hub_change |= 16; }
          else if (val == 1 && req == 1)
            {
              assert(!g_xhci_children[selector.hub_port - 1].controller);
              if (diagnostic_fault != HUB_DISABLE_DROP) { hub_status &= ~2u; }
            }
          else if (val == 20 && req == 1) { hub_change &= ~16u; }
          else { assert(0); }
        }
      else if (type == 0xa1 && req == 0xfe)
        {
          assert(!parent && index == 9 && !val && len == 1);
          assert(storage_device->configuration == 17);
          reply[0] = 15;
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

static void diagnostic_payload(unsigned int slot, unsigned int id, struct xhci_trb_s *trb)
{
  unsigned int writes = fake.mmio_writes, locks = owner_fixture.locks;
  struct raspi4b_xhci_storage_result_s nested;
  struct raspi4b_xhci_result_s original;
  assert(watchdog && raspi4b_xhci_storage_selftest(&selector, &nested) == -EDEADLK);
  assert(raspi4b_xhci_selftest(&original) == -EDEADLK);
  assert(writes == fake.mmio_writes && locks == owner_fixture.locks);
  storage_payload(slot, id, trb);
}

static void diagnostic_prepare(bool child, unsigned int speed, bool power)
{
  assert(!raspi4b_usb_storage_retained() && !watchdog && !xhci.running);
  fake_reset();
  memset(g_xhci_children, 0, sizeof(g_xhci_children));
  g_xhci_storage_fault = false; /* A fresh simulated board, never a recovery API. */
  hub_target = child;
  initially_powered = power;
  selector = (struct raspi4b_usb_storage_selector_s)
    { .root_port = 1, .hub_port = child ? 3 : 0, .vendor = 0x1234,
      .product = 0x5678, .configuration_index = 4, .interface_number = 9,
      .lun = 7, .power_budget_ma = 100, .verify_crc = true,
      .first_crc = 0x0552f411, .last_crc = 0x3808af46 };
  resources = (struct raspi4b_pcie_resources_s)
    { .cpu_address = RASPI4B_PCIE_CPU_WINDOW_BASE,
      .window_size = RASPI4B_PCIE_CPU_WINDOW_SIZE,
      .dma_address = FAKE_BUS_OFFSET, .dma_size = UINT64_MAX - FAKE_BUS_OFFSET + 1 };
  fake_write_reg(FAKE_SP_OFFSET, (power ? 1u << 9 : 0) | 1u |
                   ((child ? 3u : speed) << 10));
  if (diagnostic_fault == ROOT_EMPTY) { fake.regs[FAKE_SP_OFFSET / 4] &= ~1u; }
  if (diagnostic_fault == ROOT_SS) { fake_write_reg(FAKE_SP_OFFSET, 1u | (4u << 10)); }
  if (diagnostic_fault == ROOT_OC) { fake.regs[FAKE_SP_OFFSET / 4] |= 8; }
  fake.consume_rings = true;
  memset(identity, 0, sizeof(identity));
  identity[0] = 18; identity[1] = 1; identity[3] = 2; identity[7] = 64;
  identity[8] = 0x34; identity[9] = 0x12; identity[10] = 0x78; identity[11] = 0x56;
  identity[17] = 5;
  config[22] = config[29] = speed == 3 ? 0 : 64;
  config[23] = config[30] = speed == 3 ? 2 : 0;
  hub_status = 1u | (speed == 3 ? 0x400u : 0) | (power ? 0x100u : 0);
  hub_change = 0;
  setups = command_count = root_writes = child_writes = root_read8 = target_read8 = 0;
  cache_sequence = last_launch = previous_tag = phase = 0;
  memset(cache_ops, 0, sizeof(cache_ops));
  fail_step = diagnostic_fault == REPEAT_CHANGED ? 6 : SIZE_MAX;
  wire_fault = diagnostic_fault == REPEAT_CHANGED ? 2 : 0;
  if (diagnostic_fault == CRC_MISMATCH) { selector.last_crc ^= 1; }
  storage_device = NULL;
  target_start();
  script_reads(999999, 512);
  fake.bulk_payload_hook = diagnostic_payload;
}

static void diagnostic_run(bool success)
{
  uint32_t other[4];
  for (unsigned int p = 1; p < 5; p++)
    {
      other[p - 1] = 0x120000u | (p << 10) | 1;
      fake_write_reg(FAKE_SP_OFFSET + p * 16, other[p - 1]);
    }
  struct raspi4b_xhci_storage_result_s r;
  int ret = raspi4b_xhci_storage_selftest(&selector, &r);
  assert(!owner_fixture.sched_depth && !raspi4b_xhci_owner_held());
  if (success)
    {
      assert(ret == 0 && r.error == 0 && !r.operation_error && !r.cleanup_error &&
             !r.owner_error && r.stage == 10 && r.storage.stage == 9);
      assert(r.stopped && r.watchdog_stopped && r.root_power_restored &&
             !r.session_retained && !watchdog);
      assert(r.slots_closed == (hub_target ? 2u : 1u));
      assert(r.storage.reads_completed == 4 && r.storage.repeat_equal &&
             r.storage.expected_crc_match == selector.verify_crc &&
             r.storage.info.blocks == 1000000);
      assert(r.storage.first_crc == 0x0552f411 && r.storage.last_crc == 0x3808af46);
      assert(r.target.vendor == selector.vendor && r.target.product == selector.product);
      assert(target_read8 == 1 && root_read8 == (unsigned int)hub_target);
      if (hub_target)
        { assert(r.hub_port_restored && r.target.route == 3 && !(hub_status & 2)); }
      assert(((fake_read_reg(FAKE_SP_OFFSET) >> 9) & 1u) == initially_powered);
      target_done();
    }
  else
    {
      if (!ret) { fprintf(stderr, "fault=%d at=%u unexpectedly passed\n", diagnostic_fault, inject_at); }
      assert(ret < 0 && r.error == ret);
      if (r.cleanup_error)
        {
          assert(ret == -EUCLEAN && g_xhci_storage_fault && !r.watchdog_stopped && watchdog);
          unsigned int writes = fake.mmio_writes, starts = watchdog_starts;
          struct raspi4b_xhci_storage_result_s retry;
          struct raspi4b_xhci_result_s old;
          assert(raspi4b_xhci_storage_selftest(&selector, &retry) == -EUCLEAN);
          assert(raspi4b_xhci_selftest(&old) == -EUCLEAN);
          assert(fake.mmio_writes == writes && watchdog_starts == starts);
        }
      else { assert(!watchdog && !g_xhci_storage_fault); }
      assert(target.next <= target.count);
      if (diagnostic_fault >= HUB_GANGED && diagnostic_fault <= HUB_RESERVED)
        { assert(!child_writes && !storage_device && !target.next); }
    }
  for (unsigned int p = 1; p < 5; p++)
    { assert(other[p - 1] == fake_read_reg(FAKE_SP_OFFSET + p * 16)); }
  assert(!fake.class_reset_requests && !fake.clear_halt_requests);
  /* Test-only teardown after observing quarantine: simulate a subsequent board
   * reset by first stopping the old model and retiring its actual DMA session.
   */
  if (watchdog || xhci.running || raspi4b_usb_storage_retained())
    {
      const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
      assert(owner->lock(owner->context) == 0);
      enum diagnostic_fault_e saved = diagnostic_fault;
      diagnostic_fault = NONE;
      fake.halt_stuck = false;
      assert(xhci_stop(&xhci) == 0);
      assert(raspi4b_usb_storage_retire() == 0);
      diagnostic_fault = saved;
      watchdog = false;
      assert(owner->unlock(owner->context) == 0);
    }
  assert(!raspi4b_usb_storage_retained());
  diagnostic_cases++;
}

static void diagnostic_admission(void)
{
  diagnostic_fault = NONE;
  diagnostic_prepare(false, 3, false);
  const struct raspi4b_usb_storage_selector_s saved = selector;
  struct raspi4b_xhci_storage_result_s r;
  unsigned int writes = fake.mmio_writes, starts = watchdog_starts;
  assert(raspi4b_xhci_storage_selftest(&selector, NULL) == -EINVAL);
  assert(raspi4b_xhci_storage_selftest(NULL, &r) == -EINVAL);
  for (unsigned int invalid = 0; invalid < 8; invalid++)
    {
      selector = saved;
      switch (invalid)
        {
          case 0: selector.root_port = 0; break;
          case 1: selector.hub_port = 5; break;
          case 2: selector.vendor = 0; break;
          case 3: selector.product = 65536; break;
          case 4: selector.configuration_index = 256; break;
          case 5: selector.interface_number = 256; break;
          case 6: selector.lun = 16; break;
          case 7: selector.power_budget_ma = 501; break;
        }
      assert(raspi4b_xhci_storage_selftest(&selector, &r) == -EINVAL && r.stage == 0);
    }
  selector = saved;
  xhci.running = true;
  assert(raspi4b_xhci_storage_selftest(&selector, &r) == -EBUSY && r.stage == 0);
  xhci.running = false;
  owner_fixture.irq = true;
  assert(raspi4b_xhci_storage_selftest(&selector, &r) == -EPERM);
  owner_fixture.irq = false;
  owner_fixture.lock_error = -ETIMEDOUT;
  assert(raspi4b_xhci_storage_selftest(&selector, &r) == -ETIMEDOUT);
  owner_fixture.lock_error = 0;
  assert(writes == fake.mmio_writes && starts == watchdog_starts && !setups);
  assert(!watchdog && !raspi4b_usb_storage_retained());
  diagnostic_cases += 13;
}

int main(void)
{
  unsigned int setup_counts[2], command_counts[2];
  bool data_stages[2][128];
  diagnostic_admission();
  for (unsigned int child = 0; child < 2; child++)
    for (unsigned int speed = 1; speed <= 3; speed += 2)
      for (unsigned int power = 0; power < 2; power++)
        for (unsigned int known = 0; known < 2; known++)
          {
            diagnostic_fault = NONE;
            diagnostic_prepare(child, speed, power);
            selector.verify_crc = known;
            diagnostic_run(true);
            if (!power)
              {
                setup_counts[child] = setups;
                command_counts[child] = command_count;
                memcpy(data_stages[child], setup_has_data, sizeof(setup_has_data));
              }
          }
  for (diagnostic_fault = RESOURCE; diagnostic_fault <= REPEAT_CHANGED; diagnostic_fault++)
    for (unsigned int child = 0; child < 2; child++)
      {
        if (!child && diagnostic_fault >= HUB_MULTITT && diagnostic_fault <= HUB_RESERVED)
          { continue; }
        unsigned int count = (diagnostic_fault == CONTROL_OMIT ||
                              diagnostic_fault == CONTROL_SHORT) ? setup_counts[child] :
          (diagnostic_fault == COMMAND_FAIL || diagnostic_fault == COMMAND_OMIT ?
            command_counts[child] : 1);
        for (inject_at = 1; inject_at <= count; inject_at++)
          {
            if (diagnostic_fault == CONTROL_SHORT && !data_stages[child][inject_at])
              { continue; }
            diagnostic_prepare(child, 3, false);
            diagnostic_run(false);
          }
      }
  for (diagnostic_fault = HUB_GANGED; diagnostic_fault <= HUB_NO_SWITCH; diagnostic_fault++)
    {
      diagnostic_prepare(true, 3, true);
      diagnostic_run(true);
    }
  diagnostic_fault = HUB_RESERVED;
  diagnostic_prepare(true, 3, true);
  diagnostic_run(false);
  assert(watchdog_starts > 0 && watchdog_stops > 0);
  printf("Pi 4B actual USB storage diagnostic passed: %u BSP/wire scenarios, "
         "%u SCSI commands; selected-port, watchdog, close/Halt/retire, "
         "cleanup quarantine and shared-owner reentry verified.\n", diagnostic_cases, commands);
  return 0;
}
