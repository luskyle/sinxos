/****************************************************************************
 * tests/usb/test_usb_bot.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual BOT/config/xHCI implementation, independently decoded USB wire.
 ****************************************************************************/

#define main xhci_base_tests_main
#include "test_xhci.c"
#undef main
#include "drivers/usb/usb_bot.h"

static uint8_t cbw_dma[64] __attribute__((aligned(64)));
static uint8_t csw_dma[64] __attribute__((aligned(64)));
static uint8_t data_dma[65536] __attribute__((aligned(65536)));
static uint8_t scratch_dma[64] __attribute__((aligned(64)));
static uint8_t caller_data[65536];
static struct usb_bot_s bot;
static struct xhci_bulk_endpoint_s *active_recovery;
static unsigned int passed;
static unsigned int faulted;
static unsigned int rejected;
static struct
{
  struct xhci_device_s *device;
  unsigned int phase; /* CBW, data, CSW. */
  unsigned int cbws;
  unsigned int data_tds;
  unsigned int csws;
  unsigned int csw_attempts;
  unsigned int max_lun;
  unsigned int lun_queries;
  unsigned int lun_fault;
  unsigned int reset_fault;
  unsigned int fault_stage; /* CBW, data, first CSW, second CSW. */
  unsigned int fault_mode;  /* STALL, timeout, pointer, slot, DCI, ED, residual. */
  unsigned int csw_fault;   /* signature, tag, length, status, residue, phase. */
  unsigned int csw_status;
  unsigned int csw_residue;
  unsigned int wire_bytes;
  unsigned int data_stall;
  unsigned int csw_stalls;
  unsigned int expected_length;
  unsigned int expected_lun;
  unsigned int expected_cdb_length;
  bool expected_in;
  uint8_t expected_cdb[16];
  uint32_t tag;
  uint32_t previous_tag;
  unsigned int recovery_operations;
  unsigned int fail_operation;
  unsigned int fail_point;
  unsigned int fail_mode;
  unsigned int late_before_reset;
} wire;

static unsigned int read_le(const uint8_t *p)
{
  return p[0] + 256u * p[1] + 65536u * p[2] + 16777216u * p[3];
}

static void write_le(uint8_t *p, unsigned int value)
{
  for (unsigned int i = 0; i < 4u; i++) { p[i] = value >> (i * 8u); }
}

static void clear_bulk_fault(void)
{
  fake.bulk_completion = fake.bulk_residual = 0;
  fake.data_slot_override = fake.data_endpoint_override = 0;
  fake.bulk_event_data = fake.bad_completion = fake.omit_control_status = false;
}

static void wire_payload(unsigned int slot, unsigned int id,
                           struct xhci_trb_s *trb)
{
  assert(slot == wire.device->slot_id);
  unsigned int length = trb->status & 0x1ffffu;
  uint8_t *bytes = (uint8_t *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
  clear_bulk_fault();
  unsigned int stage;
  if (wire.phase == 0)
    {
      assert(id == 2u && length == 31u);
      assert(bytes[0] == 0x55u && bytes[1] == 0x53u &&
             bytes[2] == 0x42u && bytes[3] == 0x43u);
      wire.tag = read_le(bytes + 4);
      assert(wire.tag != 0 && wire.tag != wire.previous_tag);
      wire.previous_tag = wire.tag;
      assert(read_le(bytes + 8) == wire.expected_length);
      assert(bytes[12] == (wire.expected_in && wire.expected_length ? 128u : 0));
      assert(bytes[13] == wire.expected_lun && bytes[14] == wire.expected_cdb_length);
      assert(!memcmp(bytes + 15, wire.expected_cdb, wire.expected_cdb_length));
      for (unsigned int i = 15u + wire.expected_cdb_length; i < 31u; i++)
        { assert(bytes[i] == 0); }
      wire.phase = wire.expected_length ? 1u : 2u;
      unsigned int writes = fake.mmio_writes;
      struct usb_bot_result_s nested;
      assert(usb_bot_command(&bot, 0, wire.expected_cdb, 6u, true,
                              caller_data, 1u, &nested) == -EBUSY);
      assert(usb_bot_reset(&bot) == -EBUSY && fake.mmio_writes == writes);
      wire.cbws++;
      wire.csw_attempts = 0;
      stage = 1u;
    }
  else if (wire.phase == 1u)
    {
      assert(id == (wire.expected_in ? 31u : 2u) && length == wire.expected_length);
      assert(wire.wire_bytes <= length);
      for (unsigned int i = 0; i < wire.wire_bytes; i++)
        {
          if (wire.expected_in) { bytes[i] = (uint8_t)(i ^ 0x5au); }
          else { assert(bytes[i] == (uint8_t)(i ^ 0x5au)); }
        }
      if (wire.wire_bytes != length)
        {
          fake.bulk_completion = 13u;
          fake.bulk_residual = length - wire.wire_bytes;
        }
      if (wire.data_stall) { fake.bulk_completion = 6u; }
      wire.phase = 2u;
      wire.data_tds++;
      stage = 2u;
    }
  else
    {
      assert(wire.phase == 2u && id == 31u && length == 13u);
      /* Deliberately encode independently of production endian helpers. */
      bytes[0] = 0x55u; bytes[1] = 0x53u; bytes[2] = 0x42u; bytes[3] = 0x53u;
      write_le(bytes + 4, wire.tag);
      write_le(bytes + 8, wire.csw_residue);
      bytes[12] = wire.csw_status;
      wire.csws++;
      wire.csw_attempts++;
      stage = 2u + wire.csw_attempts;
      if (wire.csw_attempts <= wire.csw_stalls)
        { fake.bulk_completion = 6u; }
      else
        {
          if (wire.csw_fault == 1u) { bytes[0] ^= 0x80u; }
          if (wire.csw_fault == 2u) { bytes[4] ^= 1u; }
          if (wire.csw_fault == 3u)
            { fake.bulk_completion = 13u; fake.bulk_residual = 1u; }
          if (wire.csw_fault == 4u) { bytes[12] = 3u; }
          if (wire.csw_fault == 5u) { write_le(bytes + 8, wire.expected_length + 1u); }
          if (wire.csw_fault == 6u) { bytes[12] = 2u; write_le(bytes + 8, UINT32_MAX); }
          wire.phase = 0;
        }
    }
  if (wire.fault_stage == stage)
    {
      if (wire.fault_mode == 1u) { fake.bulk_completion = 6u; }
      if (wire.fault_mode == 2u) { fake.omit_control_status = true; }
      if (wire.fault_mode == 3u) { fake.bad_completion = true; }
      if (wire.fault_mode == 4u) { fake.data_slot_override = slot + 1u; }
      if (wire.fault_mode == 5u) { fake.data_endpoint_override = id == 31u ? 2u : 31u; }
      if (wire.fault_mode == 6u) { fake.bulk_event_data = true; }
      if (wire.fault_mode == 7u) { fake.bulk_residual = length + 1u; }
      if (wire.fault_mode == 8u) { fake.defer_bulk = true; }
    }
}

static void observe_recovery(struct xhci_bulk_endpoint_s *ep)
{
  if (active_recovery == ep) { return; }
  active_recovery = ep;
  wire.recovery_operations++;
  fake.recovery_target = ep;
  fake.recovery_retained = ep->retained_data.size;
  fake.recovery_steps = 0;
  fake.recovery_ring_initialized = false;
  memcpy(fake.recovery_ring_before, ep->ring.cpu, sizeof(fake.recovery_ring_before));
  fake.recovery_fail_at = wire.fail_operation == wire.recovery_operations ? wire.fail_point : 0;
  fake.recovery_fail_mode = wire.fail_mode;
}

static void wire_invalidate(void *arg, const void *address, size_t size)
{
  if (active_recovery && !active_recovery->recovering) { active_recovery = NULL; }
  if (address == data_dma || address == csw_dma) { fake.payload_invalidates++; }
  fake_invalidate(arg, address, size);
}

static void wire_flush(void *arg, const void *address, size_t size)
{
  if (address == cbw_dma || address == data_dma) { fake.payload_flushes++; }
  fake_flush(arg, address, size);
}

static void wire_write32(void *arg, uintptr_t address, uint32_t value)
{
  unsigned int offset = address - FAKE_MMIO_BASE;
  if (offset == FAKE_DB_OFFSET)
    {
      unsigned int c = fake.command_consumer, cycle = fake.command_cycle;
      struct xhci_trb_s *cmd = consume_trb(command_ring, XHCI_DEFAULT_COMMAND_TRBS, &c, &cycle);
      unsigned int type = cmd->control >> 10 & 63u;
      unsigned int slot = cmd->control >> 24;
      unsigned int id = cmd->control >> 16 & 31u;
      if (type == 12u)
        {
          uint32_t *input = (uint32_t *)(uintptr_t)(cmd->parameter - FAKE_BUS_OFFSET);
          for (unsigned int i = 2u; i < 32u; i++)
            if ((input[0] | input[1]) & (1u << i)) { id = i; }
        }
      if ((type == 14u || type == 15u || type == 12u) && id >= 2u &&
          xhci.devices[slot]->bulk[id]->recovering)
        { observe_recovery(xhci.devices[slot]->bulk[id]); }
      fake_write32(arg, address, value);
      if (type == 12u && id == 2u && fake.class_clear_requests == 2u * fake.class_reset_requests)
        { fake.bot_target = NULL; }
      return;
    }
  if (offset > FAKE_DB_OFFSET && offset < FAKE_DB_OFFSET + 33u * 4u && value == 1u)
    {
      unsigned int slot = (offset - FAKE_DB_OFFSET) / 4u;
      struct fake_device_s *device = &fake.devices[slot];
      unsigned int c = device->consumer, cycle = device->cycle;
      struct xhci_trb_s *setup = consume_trb(device->ring, XHCI_DEFAULT_EP0_TRBS, &c, &cycle);
      unsigned int type = setup->parameter & 255u;
      unsigned int request = setup->parameter >> 8 & 255u;
      bool get_lun = type == 0xa1u && request == 0xfeu;
      bool reset = type == 0x21u && request == 0xffu;
      bool stall = fake.transfer_stall;
      bool omit = fake.omit_control_status;
      bool bad = fake.bad_completion;
      bool short_read = fake.short_transfer;
      if (get_lun || reset)
        {
          assert(slot == wire.device->slot_id && (setup->parameter >> 16 & 65535u) == 0 &&
                 (setup->parameter >> 32 & 65535u) == 9u &&
                 (setup->parameter >> 48) == (get_lun ? 1u : 0));
          unsigned int fault = get_lun ? wire.lun_fault : wire.reset_fault;
          fake.transfer_stall = fault == 1u;
          fake.omit_control_status = fault == 2u;
          fake.bad_completion = fault == 3u;
          fake.short_transfer = get_lun && fault == 4u;
          if (get_lun) { wire.lun_queries++; }
          if (reset)
            {
              fake.bot_target = wire.device;
              wire.phase = 0;
              wire.late_before_reset = fake.late_bulk_bytes;
            }
        }
      fake_write32(arg, address, value);
      if (get_lun)
        {
          struct xhci_trb_s *data = consume_trb(device->ring, XHCI_DEFAULT_EP0_TRBS, &c, &cycle);
          uint8_t *bytes = (uint8_t *)(uintptr_t)(data->parameter - FAKE_BUS_OFFSET);
          bytes[0] = wire.max_lun;
          if (wire.lun_fault == 1u)
            {
              fake.ep0_target = wire.device;
              fake.ep0_retained = wire.device->retained_data.size;
              memcpy(fake.ep0_ring_before, wire.device->workspace.ep0_ring.cpu,
                     sizeof(fake.ep0_ring_before));
            }
        }
      fake.transfer_stall = stall;
      fake.omit_control_status = omit;
      fake.bad_completion = bad;
      fake.short_transfer = short_read;
      return;
    }
  fake_write32(arg, address, value);
}

static struct usb_bot_workspace_s workspace(void)
{
  struct usb_bot_workspace_s w =
    {
      { cbw_dma, fake_bus(cbw_dma), sizeof(cbw_dma) },
      { csw_dma, fake_bus(csw_dma), sizeof(csw_dma) },
      { data_dma, fake_bus(data_dma), sizeof(data_dma) },
      { scratch_dma, fake_bus(scratch_dma), sizeof(scratch_dma) }
    };
  return w;
}

static uint8_t config[] =
{
  9, 2, 32, 0, 1, 17, 0, 128, 50,
  9, 4, 9, 0, 2, 8, 6, 0x50, 0,
  7, 5, 0x8f, 2, 0, 2, 0,
  7, 5, 1, 2, 0, 2, 0
};

static void prepare(unsigned int topology, unsigned int lun_fault, bool fs)
{
  memset(&wire, 0, sizeof(wire));
  memset(&bot, 0, sizeof(bot));
  active_recovery = NULL;
  struct xhci_device_s *device;
  if (!topology)
    {
      start_bulk_root(fs ? 1u : 3u);
      device = &xhci.default_device;
    }
  else
    {
      open_root_hub(3u, topology == 2u || topology == 4u, 31u, 2u);
      memset(bulk_endpoints, 0, sizeof(bulk_endpoints));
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
  struct xhci_setup_s select = { .request = 9u, .value = 17u };
  size_t done;
  assert(xhci_device_control(device, &select, NULL, &done) == 0);
  wire.device = device;
  wire.max_lun = 15u;
  wire.lun_fault = lun_fault;
  xhci.io.write32 = wire_write32;
  xhci.io.invalidate_dcache = wire_invalidate;
  xhci.io.flush_dcache = wire_flush;
  fake.bulk_payload_hook = wire_payload;
  config[22] = config[29] = device->speed == 3u ? 0 : 64u;
  config[23] = config[30] = device->speed == 3u ? 2u : 0;
}

static int bind(void)
{
  struct usb_bot_workspace_s w = workspace();
  return usb_bot_bind(&bot, wire.device, &bulk_endpoints[0], &bulk_endpoints[1],
                      &w, config, sizeof(config), USB_CONFIG_ANY_INTERFACE);
}

static void expect_command(size_t length, bool in, unsigned int lun, size_t cdb)
{
  wire.expected_length = length;
  wire.expected_in = in;
  wire.expected_lun = lun;
  wire.expected_cdb_length = cdb;
  wire.wire_bytes = length;
  wire.csw_residue = wire.csw_status = 0;
  wire.csw_stalls = wire.data_stall = wire.csw_fault = 0;
  wire.fault_stage = wire.fault_mode = 0;
  for (unsigned int i = 0; i < cdb; i++) { wire.expected_cdb[i] = (uint8_t)(0x12u ^ i); }
  for (unsigned int i = 0; i < sizeof(caller_data); i++)
    { caller_data[i] = in ? 0xccu : (uint8_t)(i ^ 0x5au); }
}

static int command(struct usb_bot_result_s *result)
{
  return usb_bot_command(&bot, wire.expected_lun, wire.expected_cdb,
                          wire.expected_cdb_length, wire.expected_in,
                          wire.expected_length ? caller_data : NULL,
                          wire.expected_length, result);
}

static void check_success(unsigned int topology, bool fs, unsigned int get_fault)
{
  prepare(topology, get_fault, fs);
  assert(bind() == 0 && bot.state == USB_BOT_READY &&
         bot.max_lun == (get_fault ? 0 : 15u) && wire.lun_queries == 1u);
  for (unsigned int i = 0; i < 70u; i++)
    {
      bool in = i % 2u;
      size_t length = i % 3u == 0 ? 0 : i % 3u == 1u ? 65536u : 512u;
      expect_command(length, in, get_fault ? 0 : i % 16u, i % 16u + 1u);
      if (in && length != 0)
        {
          wire.csw_residue = i % 11u;
          if (i % 5u == 0) { wire.wire_bytes -= wire.csw_residue; }
        }
      wire.csw_status = i % 7u == 0 ? 1u : 0;
      if (i % 9u == 0) { wire.csw_stalls = 1u; }
      struct usb_bot_result_s result;
      assert(command(&result) == 0 && bot.state == USB_BOT_READY);
      assert(result.status == wire.csw_status && result.residue == wire.csw_residue &&
             result.relevant == length - wire.csw_residue && result.transferred == wire.wire_bytes);
      if (in)
        for (unsigned int j = 0; j < sizeof(caller_data); j++)
          { assert(caller_data[j] == (j < result.relevant ? (uint8_t)(j ^ 0x5au) : 0xccu)); }
      passed++;
    }
  assert(wire.cbws == 70u && wire.phase == 0 && fake.class_reset_requests == 0);
  assert(xhci_device_close(wire.device) == 0 && xhci_stop(&xhci) == 0);
}

static void reset_and_resume(void)
{
  unsigned int cbws = wire.cbws;
  uint32_t tag = bot.next_tag;
  unsigned int max_lun = bot.max_lun;
  clear_bulk_fault();
  fake.defer_bulk = false;
  assert(usb_bot_reset(&bot) == 0 && bot.state == USB_BOT_READY);
  assert(bot.next_tag == tag && bot.max_lun == max_lun && wire.cbws == cbws);
  assert(fake.class_clear_requests == fake.class_reset_requests * 2u);
  assert(!bot.in->retained_data.size && !bot.out->retained_data.size &&
         fake.late_bulk_bytes == wire.late_before_reset);
  expect_command(64u, true, 0, 6u);
  struct usb_bot_result_s result;
  assert(command(&result) == 0 && wire.cbws == cbws + 1u && result.relevant == 64u);
}

static void check_transaction_fault(unsigned int topology, unsigned int stage,
                                      unsigned int mode)
{
  prepare(topology, 0, false);
  assert(bind() == 0);
  expect_command(128u, true, 15u, 16u);
  wire.fault_stage = stage;
  wire.fault_mode = mode;
  if (stage == 4u) { wire.csw_stalls = 1u; }
  struct usb_bot_result_s result;
  memset(&result, 0xcc, sizeof(result));
  struct usb_bot_result_s saved = result;
  int expected = mode == 2u || mode == 4u || mode == 5u || mode == 8u ?
                   -ETIMEDOUT : mode == 1u ? -EPIPE : -EIO;
  assert(command(&result) == expected && bot.state == USB_BOT_NEEDS_RESET);
  assert(!memcmp(&result, &saved, sizeof(result)) && wire.cbws == 1u &&
         fake.class_reset_requests == 0);
  for (unsigned int i = 0; i < sizeof(caller_data); i++) { assert(caller_data[i] == 0xccu); }
  unsigned int writes = fake.mmio_writes;
  assert(command(&result) == -EUCLEAN && fake.mmio_writes == writes);
  reset_and_resume();
  assert(xhci_stop(&xhci) == 0);
  faulted++;
}

static void check_csw_fault(unsigned int topology, unsigned int mode, bool in)
{
  prepare(topology, 0, false);
  assert(bind() == 0);
  expect_command(128u, in, 0, 10u);
  wire.csw_fault = mode;
  struct usb_bot_result_s result;
  memset(&result, 0xcc, sizeof(result));
  struct usb_bot_result_s saved = result;
  assert(command(&result) == -EPROTO && bot.state == USB_BOT_NEEDS_RESET);
  assert(!memcmp(&result, &saved, sizeof(result)) && wire.cbws == 1u);
  for (unsigned int i = 0; i < sizeof(caller_data); i++)
    { assert(caller_data[i] == (in ? 0xccu : (uint8_t)(i ^ 0x5au))); }
  reset_and_resume();
  assert(xhci_stop(&xhci) == 0);
  faulted++;
}

static void check_thirteen(unsigned int topology, unsigned int scenario,
                             unsigned int variant)
{
  prepare(topology, 0, false);
  assert(bind() == 0);
  bool in = scenario >= 4u && scenario <= 8u;
  unsigned int length = scenario <= 3u ? 0 : 128u;
  expect_command(length, in, 0, 10u);
  bool phase = scenario == 2u || scenario == 3u || scenario == 7u ||
               scenario == 8u || scenario == 10u || scenario == 13u;
  wire.csw_status = phase ? 2u : variant % 2u;
  if (phase) { wire.csw_residue = variant == 0 ? 0 : UINT32_MAX; }
  if (scenario == 4u || scenario == 9u)
    { wire.wire_bytes = 0; wire.data_stall = 1u; wire.csw_residue = 128u; }
  if (scenario == 5u)
    {
      wire.csw_residue = 96u;
      if (variant == 1u) { wire.wire_bytes = 32u; }
      if (variant == 2u) { wire.wire_bytes = 32u; wire.data_stall = 1u; }
    }
  if (scenario == 11u)
    { wire.wire_bytes = 32u; wire.data_stall = 1u; wire.csw_residue = 96u; }
  if ((scenario == 7u || scenario == 8u) && variant != 0)
    { wire.wire_bytes = 32u; wire.data_stall = 1u; }
  if ((scenario == 10u || scenario == 13u) && variant != 0)
    { wire.data_stall = 1u; }
  if (variant == 2u) { wire.csw_stalls = 1u; }
  struct usb_bot_result_s result;
  memset(&result, 0xcc, sizeof(result));
  struct usb_bot_result_s saved = result;
  int expected = phase ? -EPROTO : scenario == 5u && variant == 2u ? -ENODATA : 0;
  assert(command(&result) == expected);
  assert(wire.cbws == 1u && fake.class_reset_requests == 0);
  if (phase)
    {
      assert(bot.state == USB_BOT_NEEDS_RESET && !memcmp(&saved, &result, sizeof(result)));
      reset_and_resume();
    }
  else
    {
      assert(bot.state == USB_BOT_READY && result.relevant == length - wire.csw_residue &&
             result.residue == wire.csw_residue && result.status == wire.csw_status);
      if (in)
        for (unsigned int i = 0; i < sizeof(caller_data); i++)
          { assert(caller_data[i] == (expected == 0 && i < result.relevant ?
                                      (uint8_t)(i ^ 0x5au) : 0xccu)); }
    }
  assert(xhci_stop(&xhci) == 0);
  passed++;
}

static void check_bind_fault(unsigned int topology, unsigned int mode)
{
  prepare(topology, mode, true);
  if (mode == 5u) { wire.lun_fault = 0; wire.max_lun = 16u; }
  int expected = mode == 2u ? -ETIMEDOUT : mode == 3u ? -EIO : -EPROTO;
  assert(bind() == expected && bot.state == USB_BOT_FAILED && !wire.cbws);
  struct usb_bot_result_s result;
  expect_command(0, false, 0, 6u);
  assert(command(&result) == -EUCLEAN && usb_bot_reset(&bot) == -EUCLEAN);
  assert(xhci_stop(&xhci) == 0);
  faulted++;
}

static void check_reset_fault(unsigned int topology, unsigned int operation,
                                unsigned int point, unsigned int mode)
{
  prepare(topology, 0, true);
  assert(bind() == 0);
  expect_command(128u, true, 0, 6u);
  wire.csw_fault = 2u;
  struct usb_bot_result_s result;
  assert(command(&result) == -EPROTO);
  clear_bulk_fault();
  wire.fail_operation = operation;
  wire.fail_point = point;
  wire.fail_mode = mode;
  if (operation >= 3u && mode == 4u && point == (topology ? 3u : 2u))
    {
      struct xhci_bulk_endpoint_s *ep = operation == 3u ? bot.in : bot.out;
      struct fake_device_s *d = &fake.devices[wire.device->slot_id];
      d->bulk[ep->id].halted = true;
      d->bulk[ep->id].tt_dirty = topology != 0;
      d->output[ep->id * 8u] = 2u;
    }
  unsigned int cbws = wire.cbws;
  int ret = usb_bot_reset(&bot);
  assert(ret < 0 && bot.state == USB_BOT_FAILED && wire.cbws == cbws);
  assert(wire.recovery_operations == operation);
  unsigned int writes = fake.mmio_writes;
  assert(usb_bot_reset(&bot) == -EUCLEAN && command(&result) == -EUCLEAN);
  assert(writes == fake.mmio_writes);
  fake.command_fail_type = 10u;
  assert(xhci_device_close(wire.device) == -EIO && bot.in->device == wire.device);
  fake.halt_stuck = true;
  assert(xhci_stop(&xhci) == -ETIMEDOUT && bot.in->device == wire.device);
  fake.halt_stuck = false;
  assert(xhci_stop(&xhci) == 0 && !bot.in->device && !bot.out->device);
  faulted++;
}

static void check_reset_request_fault(unsigned int topology, unsigned int mode)
{
  prepare(topology, 0, true);
  assert(bind() == 0);
  wire.reset_fault = mode;
  assert(usb_bot_reset(&bot) < 0 && bot.state == USB_BOT_FAILED);
  assert(fake.class_reset_requests == 1u && !fake.class_clear_requests && !wire.cbws);
  assert(!bot.in->running && !bot.out->running);
  assert(usb_bot_reset(&bot) == -EUCLEAN);
  assert(xhci_stop(&xhci) == 0);
  faulted++;
}

static void check_workspace_rejections(void)
{
  for (unsigned int mode = 0; mode < 24u; mode++)
    {
      prepare(0, 0, false);
      struct usb_bot_workspace_s w = workspace();
      int expected = -EINVAL;
      if (mode == 0) { w.cbw.size = 30u; }
      if (mode == 1u) { w.csw.size = 12u; }
      if (mode == 2u) { w.scratch.size = 1u; }
      if (mode == 3u) { w.data.size = 0; }
      if (mode == 4u) { w.data.size = 65537u; expected = -ENOTSUP; }
      if (mode == 5u) { w.cbw.cpu = NULL; }
      if (mode == 6u) { w.cbw.cpu = (void *)UINTPTR_MAX; }
      if (mode == 7u) { w.cbw.bus = UINT64_MAX; }
      if (mode == 8u) { w.cbw.bus = 0xffffu; expected = -ENOTSUP; }
      if (mode == 9u) { xhci.hccparams1 &= ~1u; expected = -ENOTSUP; }
      if (mode == 10u) { w.csw.cpu = w.cbw.cpu; }
      if (mode == 11u) { w.csw.bus = w.cbw.bus; }
      if (mode == 12u) { w.data.cpu = w.cbw.cpu; }
      if (mode == 13u) { w.data.bus = w.cbw.bus & ~65535ull; }
      if (mode == 14u) { w.scratch.cpu = w.data.cpu; }
      if (mode == 15u) { w.scratch.bus = w.data.bus; }
      if (mode == 16u) { w.cbw.cpu = command_ring; }
      if (mode == 17u) { w.cbw.bus = fake_bus(command_ring); }
      if (mode == 18u) { w.cbw.cpu = wire.device->workspace.ep0_ring.cpu; }
      if (mode == 19u) { w.cbw.bus = wire.device->workspace.ep0_ring.bus; }
      if (mode == 20u) { w.cbw.cpu = bulk_endpoints[0].ring.cpu; }
      if (mode == 21u) { w.cbw.bus = bulk_endpoints[0].ring.bus; }
      if (mode == 22u) { w.scratch.cpu = w.csw.cpu; }
      if (mode == 23u) { w.scratch.bus = w.csw.bus; }
      unsigned int writes = fake.mmio_writes;
      struct usb_bot_s saved = bot;
      memset(cbw_dma, 0xacu, sizeof(cbw_dma));
      assert(usb_bot_bind(&bot, wire.device, &bulk_endpoints[0], &bulk_endpoints[1],
                           &w, config, sizeof(config), 9u) == expected);
      assert(!memcmp(&saved, &bot, sizeof(bot)) && fake.mmio_writes == writes &&
             wire.lun_queries == 0);
      for (unsigned int i = 0; i < sizeof(cbw_dma); i++) { assert(cbw_dma[i] == 0xacu); }
      assert(xhci_stop(&xhci) == 0);
      rejected++;
    }
}

static void check_command_rejections(void)
{
  prepare(0, 0, false);
  assert(bind() == 0);
  expect_command(64u, true, 0, 6u);
  struct usb_bot_result_s result;
  struct usb_bot_s copy = bot;
  unsigned int writes = fake.mmio_writes;
  assert(usb_bot_command(&copy, 0, wire.expected_cdb, 6u, true, caller_data, 64u, &result) == -ENODEV);
  assert(usb_bot_reset(&copy) == -ENODEV);
  assert(usb_bot_reset(NULL) == -EINVAL);
  assert(usb_bot_command(NULL, 0, wire.expected_cdb, 6u, true, caller_data, 64u, &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, NULL, 6u, true, caller_data, 64u, &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 0, true, caller_data, 64u, &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 17u, true, caller_data, 64u, &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 6u, true, NULL, 64u, &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 6u, true, caller_data, 64u, NULL) == -EINVAL);
  assert(usb_bot_command(&bot, 16u, wire.expected_cdb, 6u, true, caller_data, 64u, &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 6u, true, caller_data, 65537u, &result) == -ENOTSUP);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 6u, true, data_dma, 64u, &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 6u, true, cbw_dma, 31u, &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 6u, true, &bot, 1u, &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 6u, true, (void *)UINTPTR_MAX, 64u, &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 6u, true, &result, sizeof(result), &result) == -EINVAL);
  assert(usb_bot_command(&bot, 0, wire.expected_cdb, 6u, true, caller_data, 64u,
                          (struct usb_bot_result_s *)csw_dma) == -EINVAL);
  bot.state = USB_BOT_BUSY;
  assert(command(&result) == -EBUSY && usb_bot_reset(&bot) == -EBUSY);
  bot.state = USB_BOT_READY;
  struct usb_bot_workspace_s w = workspace();
  assert(usb_bot_bind(&bot, wire.device, bot.in, bot.out, &w, config, sizeof(config), 9u) == -EBUSY);
  assert(fake.mmio_writes == writes && !wire.cbws && bot.next_tag == 1u);
  /* Preflight is repeated before any CBW memory is touched. */
  bot.workspace.cbw.cpu = bot.in->ring.cpu;
  assert(command(&result) == -EINVAL && fake.mmio_writes == writes);
  bot.workspace.cbw = w.cbw;
  wire.device->configuration = 0;
  assert(command(&result) == -ENODEV && usb_bot_reset(&bot) == -ENODEV);
  wire.device->configuration = 17u;
  bot.next_tag = UINT32_MAX;
  assert(command(&result) == 0 && bot.next_tag == 1u);
  assert(command(&result) == 0 && bot.next_tag == 2u);
  assert(xhci_stop(&xhci) == 0);
  rejected += 24u;
}

static void check_bind_rejections(void)
{
  for (unsigned int mode = 0; mode < 13u; mode++)
    {
      prepare(0, 0, false);
      uint8_t saved_config[sizeof(config)];
      memcpy(saved_config, config, sizeof(config));
      struct usb_bot_workspace_s w = workspace();
      struct xhci_bulk_endpoint_s copied = bulk_endpoints[0];
      struct xhci_bulk_endpoint_s *in = &bulk_endpoints[0];
      if (mode == 0) { config[14] = 3u; }
      if (mode == 1u) { config[15] = 5u; }
      if (mode == 2u) { config[16] = 0x62u; }
      if (mode == 3u) { config[5] = 1u; }
      if (mode == 4u) { config[20] = 0x81u; }
      if (mode == 5u) { config[0] = 0; }
      if (mode == 6u) { in = &copied; }
      if (mode == 7u) { in = &bulk_endpoints[1]; }
      if (mode == 8u) { bulk_endpoints[0].running = false; }
      if (mode == 9u) { wire.device->speed = 4u; }
      if (mode == 10u) { xhci.command_fault = true; }
      if (mode == 11u) { w.cbw.cpu = &bot; }
      if (mode == 12u) { wire.device->configuration = 0; }
      unsigned int writes = fake.mmio_writes;
      struct usb_bot_s saved = bot;
      assert(usb_bot_bind(&bot, wire.device, in, &bulk_endpoints[1], &w,
                           config, sizeof(config), 9u) < 0);
      assert(!memcmp(&saved, &bot, sizeof(bot)) && !wire.lun_queries &&
             fake.mmio_writes == writes);
      memcpy(config, saved_config, sizeof(config));
      assert(xhci_stop(&xhci) == 0);
      rejected++;
    }
}

static void check_inconsistent_data(unsigned int topology)
{
  prepare(topology, 0, true);
  assert(bind() == 0);
  expect_command(128u, true, 0, 6u);
  wire.wire_bytes = 12u;
  wire.csw_residue = 115u; /* Claims 13 relevant bytes after only 12 arrived. */
  struct usb_bot_result_s result;
  memset(&result, 0xcc, sizeof(result));
  struct usb_bot_result_s saved = result;
  assert(command(&result) == -EPROTO && bot.state == USB_BOT_NEEDS_RESET);
  assert(!memcmp(&result, &saved, sizeof(result)));
  for (unsigned int i = 0; i < sizeof(caller_data); i++) { assert(caller_data[i] == 0xccu); }
  reset_and_resume();
  assert(xhci_stop(&xhci) == 0);
  faulted++;
}

#ifndef USB_BOT_TEST_MAIN
#define USB_BOT_TEST_MAIN main
#endif

int USB_BOT_TEST_MAIN(void)
{
  for (unsigned int topology = 0; topology <= 4u; topology++)
    for (unsigned int fs = 0; fs < (topology ? 1u : 2u); fs++)
      for (unsigned int fault = 0; fault <= 1u; fault++)
        { check_success(topology, fs, fault); }
  for (unsigned int topology = 0; topology <= 4u; topology++)
    {
      for (unsigned int scenario = 1u; scenario <= 13u; scenario++)
        for (unsigned int variant = 0; variant < 3u; variant++)
          { check_thirteen(topology, scenario, variant); }
      for (unsigned int mode = 2u; mode <= 5u; mode++)
        { check_bind_fault(topology, mode); }
      for (unsigned int mode = 1u; mode <= 6u; mode++)
        {
          check_csw_fault(topology, mode, true);
          check_csw_fault(topology, mode, false);
        }
      check_inconsistent_data(topology);
      for (unsigned int stage = 1u; stage <= 4u; stage++)
        for (unsigned int mode = 1u; mode <= 8u; mode++)
          {
            if (mode == 1u && (stage == 2u || stage == 3u)) { continue; }
            check_transaction_fault(topology, stage, mode);
          }
      for (unsigned int mode = 1u; mode <= 3u; mode++)
        { check_reset_request_fault(topology, mode); }
      for (unsigned int operation = 1u; operation <= 4u; operation++)
        for (unsigned int point = 1u; point <= (operation <= 2u ? 1u : topology ? 5u : 4u); point++)
          for (unsigned int mode = 0; mode < 5u; mode++)
            {
              if (topology && operation >= 3u && point == 2u && mode == 4u) { continue; }
              check_reset_fault(topology, operation, point, mode);
            }
    }
  check_workspace_rejections();
  check_command_rejections();
  check_bind_rejections();
  printf("USB BOT/xHCI passed: %u normal/13-case scenarios, %u faults, "
         "%u rejections; actual CBW/data/CSW, EP0 recovery and paired reset verified.\n",
         passed, faulted, rejected);
  return 0;
}
