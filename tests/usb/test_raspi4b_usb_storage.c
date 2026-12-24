/****************************************************************************
 * tests/usb/test_raspi4b_usb_storage.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual BSP session/owner + configuration/SCSI/MSC/BOT/xHCI. Only OS and
 * target DMA/events are modeled. Commands are scripted before execution.
 ****************************************************************************/

#define USB_BOT_TEST_MAIN usb_bot_base_tests_main
#include "test_usb_bot.c"
#include "../storage/scsi_model.h"
#include "bsp/arm64/raspi4b/src/raspi4b_usb_storage.h"
#include "bsp/arm64/raspi4b/src/raspi4b_xhci_owner.h"
#include "owner_fixture.h"

static struct raspi4b_pcie_resources_s resources;
static struct raspi4b_usb_storage_selector_s selector;
static struct xhci_device_s *storage_device;
static struct target_step_s *step;
static uint8_t identity[18];
static unsigned int controls;
static unsigned int configure_commands;
static unsigned int fail_control;
static unsigned int fail_configure;
static unsigned int control_fault;
static size_t fail_step;
static unsigned int wire_fault;
static unsigned int phase;
static uint32_t tag;
static uint32_t previous_tag;
static unsigned int sessions;
static unsigned int commands;
static unsigned int cache_sequence;
static unsigned int last_launch;
static struct
{
  const void *address;
  size_t size;
  bool invalidate;
  unsigned int sequence;
} cache_ops[64];

static void storage_cache(void *arg, const void *address, size_t size, bool invalidate)
{
  assert(raspi4b_xhci_owner_held());
  unsigned int index = cache_sequence++ % 64u;
  cache_ops[index].address = address;
  cache_ops[index].size = size;
  cache_ops[index].invalidate = invalidate;
  cache_ops[index].sequence = cache_sequence;
  if (invalidate)
    {
      fake.payload_invalidates++;
      fake_invalidate(arg, address, size);
    }
  else
    {
      fake.payload_flushes++;
      fake_flush(arg, address, size);
    }
}

static void storage_flush(void *arg, const void *address, size_t size)
{
  storage_cache(arg, address, size, false);
}

static void storage_invalidate(void *arg, const void *address, size_t size)
{
  storage_cache(arg, address, size, true);
}

static void storage_write32(void *arg, uintptr_t address, uint32_t value)
{
  assert(raspi4b_xhci_owner_held());
  uintptr_t offset = address - FAKE_MMIO_BASE;
  uint8_t *reply = NULL;
  bool descriptor = false;
  unsigned int old_fail = fake.command_fail_type;
  bool old_short = fake.short_transfer;
  bool old_omit = fake.omit_control_status;
  if (offset == FAKE_DB0_OFFSET)
    {
      unsigned int c = fake.command_consumer, cycle = fake.command_cycle;
      struct xhci_trb_s *cmd =
        consume_trb(command_ring, XHCI_DEFAULT_COMMAND_TRBS, &c, &cycle);
      if ((cmd->control >> 10 & 63u) == 12u)
        {
          configure_commands++;
          if (fail_configure == configure_commands) { fake.command_fail_type = 12u; }
        }
    }
  if (offset == FAKE_DB_OFFSET + storage_device->slot_id * 4u && value == 1u)
    {
      /* An invalid aperture/offset must be refused before the first Setup. */
      assert(resources.dma_address - resources.dma_cpu_address == FAKE_BUS_OFFSET);
      struct fake_device_s *dev = &fake.devices[storage_device->slot_id];
      unsigned int c = dev->consumer, cycle = dev->cycle;
      struct xhci_trb_s *setup = consume_trb(dev->ring, XHCI_DEFAULT_EP0_TRBS, &c, &cycle);
      unsigned int type = setup->parameter & 255u;
      unsigned int req = setup->parameter >> 8 & 255u;
      unsigned int val = setup->parameter >> 16 & 65535u;
      unsigned int len = setup->parameter >> 48;
      controls++;
      descriptor = type == 0x80 && req == 6 && val == 0x100;
      if (descriptor)
        {
          assert(len == sizeof(identity));
          struct xhci_trb_s *data =
            consume_trb(dev->ring, XHCI_DEFAULT_EP0_TRBS, &c, &cycle);
          reply = (uint8_t *)(uintptr_t)(data->parameter - FAKE_BUS_OFFSET);
        }
      if (type == 0 && req == 9)
        {
          assert(configure_commands == 2 && val == 17 && len == 0);
          assert(storage_device->bulk[31] && storage_device->bulk[2]);
          assert(target.next == 0); /* No SCSI before configured/max-LUN. */
        }
      if (type == 0xa1 && req == 0xfe)
        {
          assert(storage_device->configuration == 17 && target.next == 0);
        }
      if (fail_control == controls)
        {
          fake.short_transfer = control_fault == 1;
          fake.omit_control_status = control_fault == 2;
        }
    }
  wire_write32(arg, address, value);
  if (descriptor) { memcpy(reply, identity, sizeof(identity)); }
  fake.command_fail_type = old_fail;
  fake.short_transfer = old_short;
  fake.omit_control_status = old_omit;
}

static void storage_payload(unsigned int slot, unsigned int id,
                              struct xhci_trb_s *trb)
{
  assert(raspi4b_xhci_owner_held() && slot == storage_device->slot_id);
  uint8_t *bytes = (uint8_t *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
  size_t length = trb->status & 0x1ffffu;
  bool cache_seen = false;
  for (size_t i = 0; i < sizeof(cache_ops) / sizeof(cache_ops[0]); i++)
    {
      if (cache_ops[i].address == bytes && cache_ops[i].size == length &&
          cache_ops[i].invalidate == (bool)(id & 1u) &&
          cache_ops[i].sequence > last_launch)
        { cache_seen = true; }
    }
  assert(cache_seen); /* This exact private payload, since the last TD. */
  last_launch = cache_sequence;
  clear_bulk_fault();
  if (phase == 0)
    {
      struct raspi4b_usb_storage_result_s nested;
      unsigned int writes = fake.mmio_writes;
      assert(raspi4b_usb_storage_test(storage_device, &resources, &selector, &nested) == -EBUSY);
      assert(raspi4b_usb_storage_retire() == -EBUSY && writes == fake.mmio_writes);
      assert(id == 2 && length == 31 && read_le(bytes) == 0x43425355);
      tag = read_le(bytes + 4);
      assert(tag && tag != previous_tag);
      previous_tag = tag;
      assert(bytes[13] == selector.lun);
      step = target_accept(bytes + 15, bytes[14], read_le(bytes + 8));
      assert(bytes[12] == (step->allocation ? 128u : 0));
      for (unsigned int i = 15u + step->cdb_length; i < 31u; i++)
        { assert(bytes[i] == 0); }
      phase = step->allocation ? 1 : 2;
      commands++;
      if (target.next - 1 == fail_step && wire_fault == 1)
        { fake.omit_control_status = true; }
    }
  else if (phase == 1)
    {
      assert(id == 31 && length == step->allocation && step->relevant <= length);
      target_reply(step, bytes, step->relevant);
      if (step->relevant < length)
        {
          fake.bulk_completion = 13;
          fake.bulk_residual = length - step->relevant;
        }
      if (target.next - 1 == fail_step && wire_fault == 2)
        { bytes[length - 1] ^= 0x80; }
      phase = 2;
    }
  else
    {
      assert(phase == 2 && id == 31 && length == 13);
      write_le(bytes, 0x53425355);
      write_le(bytes + 4, tag);
      write_le(bytes + 8, step->allocation - step->relevant);
      bytes[12] = step->status;
      if (target.next - 1 == fail_step && wire_fault == 3) { bytes[0] ^= 1; }
      phase = 0;
    }
}

static void storage_start(unsigned int topology)
{
  assert(!raspi4b_usb_storage_retained());
  if (topology < 2)
    {
      start_bulk_root(topology == 0 ? 1u : 3u);
      storage_device = &xhci.default_device;
    }
  else
    {
      open_root_hub(3, topology == 3, 4, 2);
      select_configuration(&xhci.default_device);
      storage_device = open_child(0, &xhci.default_device, 3, 1);
    }
  memset(&wire, 0, sizeof(wire));
  wire.device = storage_device;
  wire.max_lun = 15;
  selector = (struct raspi4b_usb_storage_selector_s)
    { .root_port = 1, .hub_port = topology < 2 ? 0 : 3,
      .vendor = 0x1234, .product = 0x5678, .configuration_index = 4,
      .interface_number = 9, .lun = 7, .power_budget_ma = 100 };
  resources = (struct raspi4b_pcie_resources_s)
    { .dma_address = FAKE_BUS_OFFSET, .dma_cpu_address = 0,
      .dma_size = UINT64_MAX - FAKE_BUS_OFFSET + 1 };
  memset(identity, 0, sizeof(identity));
  identity[0] = 18; identity[1] = 1;
  identity[7] = storage_device->max_packet;
  identity[8] = 0x34; identity[9] = 0x12;
  identity[10] = 0x78; identity[11] = 0x56;
  identity[17] = 5;
  controls = configure_commands = fail_control = control_fault = fail_configure = 0;
  phase = previous_tag = wire_fault = 0;
  fail_step = SIZE_MAX;
  config[22] = config[29] = storage_device->speed == 3u ? 0 : 64;
  config[23] = config[30] = storage_device->speed == 3u ? 2 : 0;
  config[14] = 8; /* Class may have been changed by a negative case. */
  fake.configuration = config;
  fake.configuration_length = sizeof(config);
  fake.configuration_index = 4;
  target_start();
  xhci.io.write32 = storage_write32;
  xhci.io.flush_dcache = storage_flush;
  xhci.io.invalidate_dcache = storage_invalidate;
  cache_sequence = last_launch = 0;
  memset(cache_ops, 0, sizeof(cache_ops));
  fake.bulk_payload_hook = storage_payload;
}

static void script_reads(uint64_t last, uint32_t size)
{
  target_probe(last, size, false);
  target_read(false, 0, 1, size);
  target_read(false, 0, 1, size);
  target_read(last > UINT32_MAX, last, 1, size);
  target_read(last > UINT32_MAX, last, 1, size);
}

static void storage_end(bool failed_retirement)
{
  target_done();
  if (raspi4b_usb_storage_retained())
    {
      struct raspi4b_usb_storage_result_s r;
      unsigned int writes = fake.mmio_writes, setups = controls;
      assert(raspi4b_usb_storage_retire() == -EBUSY);
      assert(raspi4b_usb_storage_test(storage_device, &resources, &selector, &r) == -EBUSY);
      assert(writes == fake.mmio_writes && setups == controls);
      if (failed_retirement)
        {
          struct xhci_device_s before = *storage_device;
          fake.command_fail_type = 10;
          assert(xhci_device_close(storage_device) < 0);
          before.ep0_running = false; /* close quarantines admission before its command. */
          fake.halt_stuck = true;
          assert(xhci_stop(&xhci) == -ETIMEDOUT);
          assert(raspi4b_usb_storage_retire() == -EBUSY &&
                 raspi4b_usb_storage_retained());
          assert(!memcmp(&before, storage_device, sizeof(before)));
          fake.halt_stuck = false;
        }
      else if (!storage_device->controller->command_fault)
        {
          assert(xhci_device_close(storage_device) == 0);
          assert(raspi4b_usb_storage_retire() == 0);
        }
    }
  assert(xhci_stop(&xhci) == 0);
  assert(raspi4b_usb_storage_retire() == 0 && !raspi4b_usb_storage_retained());
  sessions++;
}

static void storage_success(void)
{
  /* CRC fixtures generated independently with Python zlib over target bytes.
   * last=999999 or 0x112345677; no production CRC helper is called here.
   */
  static const struct
  {
    uint32_t size;
    uint32_t first;
    uint32_t last[2];
  } fixtures[] =
    {
      { 1, 0x9ab0d9c6u, { 0xbc69e96au, 0x0262f97au } },
      { 512, 0x0552f411u, { 0x3808af46u, 0x823a4a14u } },
      { 520, 0x60c976f5u, { 0x4f7634abu, 0x7f136874u } },
      { 4096, 0x0fead87au, { 0xb1724770u, 0xeb6fc633u } },
      { 65536, 0x20b9570au, { 0x9f6788eau, 0x5c48329fu } }
    };
  for (unsigned int topo = 0; topo < 4; topo++)
    for (unsigned int large = 0; large < 2; large++)
      for (unsigned int known = 0; known < 2; known++)
        for (size_t n = 0; n < sizeof(fixtures) / sizeof(fixtures[0]); n++)
          {
            storage_start(topo);
            uint64_t last = large ? 0x112345677ull : 999999;
            script_reads(last, fixtures[n].size);
            selector.verify_crc = known;
            selector.first_crc = fixtures[n].first;
            selector.last_crc = fixtures[n].last[large];
            struct raspi4b_usb_storage_result_s r;
            assert(raspi4b_usb_storage_test(storage_device, &resources, &selector, &r) == 0);
            assert(r.error == 0 && r.stage == 9 && r.configuration_value == 17 &&
                   r.max_lun == 15 && r.reads_completed == 4 && r.repeat_equal &&
                   r.expected_crc_match == (bool)known);
            assert(r.info.blocks == last + 1 && r.info.block_size == fixtures[n].size &&
                   r.first_crc == fixtures[n].first && r.last_crc == fixtures[n].last[large]);
            assert(controls == 5 && configure_commands == 2);
            storage_end(false);
          }
}

static void storage_preflight(void)
{
  struct raspi4b_usb_storage_result_s r;
  storage_start(1);
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  assert(owner->unlock(owner->context) == 0);
  unsigned int writes = fake.mmio_writes;
  assert(raspi4b_usb_storage_test(storage_device, &resources, &selector, &r) == -EPERM);
  assert(raspi4b_usb_storage_retire() == -EPERM);
  assert(owner->lock(owner->context) == 0);
  assert(r.stage == 0 && writes == fake.mmio_writes);
  storage_end(false);
  for (unsigned int mode = 0; mode < 16; mode++)
    {
      storage_start(1);
      int expected = -EINVAL;
      switch (mode)
        {
          case 0: selector.root_port = 0; break;
          case 1: selector.root_port = 2; expected = -ENODEV; break;
          case 2: selector.hub_port = 5; break;
          case 3: selector.hub_port = 1; expected = -ENODEV; break;
          case 4: selector.vendor = 0; break;
          case 5: selector.product = 65536; break;
          case 6: selector.configuration_index = 256; break;
          case 7: selector.interface_number = 256; break;
          case 8: selector.lun = 16; break;
          case 9: resources.dma_size = 0; break;
          case 10: resources.dma_address = UINT64_MAX - 1; resources.dma_size = 8; break;
          case 11: resources.dma_size = 1; expected = -ERANGE; break;
          case 12: resources.dma_address += 65536; resources.dma_size -= 65536; break;
          case 13: storage_device->configuration = 1; expected = -EBUSY; break;
          case 14: storage_device->speed = 4; expected = -ENOTSUP; break;
          case 15: selector.power_budget_ma = 501; break;
        }
      writes = fake.mmio_writes;
      assert(raspi4b_usb_storage_test(storage_device, &resources, &selector, &r) == expected);
      assert(writes == fake.mmio_writes && !controls && !raspi4b_usb_storage_retained());
      storage_end(false);
    }
}

static void storage_control_failures(void)
{
  for (unsigned int mode = 0; mode < 15; mode++)
    {
      storage_start(mode % 4);
      int expected = -EPROTO;
      switch (mode)
        {
          case 0: identity[8] ^= 1; expected = -ENODEV; break;
          case 1: identity[10] ^= 1; expected = -ENODEV; break;
          case 2: identity[17] = 4; expected = -EINVAL; break;
          case 3: identity[7] ^= 1; break;
          case 4: fail_control = 1; control_fault = 1; break;
          case 5: fail_control = 1; control_fault = 2; expected = -ETIMEDOUT; break;
          case 6: fail_control = 2; control_fault = 1; break;
          case 7: fail_control = 3; control_fault = 1; break;
          case 8: config[14] = 3; expected = -ENODEV; break;
          case 9: fail_configure = 1; expected = -EIO; break;
          case 10: fail_configure = 2; expected = -EIO; break;
          case 11: fail_control = 4; control_fault = 2; expected = -ETIMEDOUT; break;
          case 12: wire.lun_fault = 2; expected = -ETIMEDOUT; break;
          case 13: wire.max_lun = 0; expected = -EINVAL; break;
          case 14: selector.power_budget_ma = 99; expected = -EACCES; break;
        }
      struct raspi4b_usb_storage_result_s r;
      int ret = raspi4b_usb_storage_test(storage_device, &resources, &selector, &r);
      if (ret != expected) { fprintf(stderr, "control mode=%u got=%d want=%d\n", mode, ret, expected); }
      assert(ret == expected && r.error == expected && !r.reads_completed &&
             !r.repeat_equal && !r.expected_crc_match && raspi4b_usb_storage_retained());
      storage_end(true);
    }
  storage_start(2);
  selector.lun = 0;
  wire.lun_fault = 1; /* Matched GET_MAX_LUN STALL uses actual EP0 recovery. */
  wire.max_lun = 0;
  script_reads(999, 512);
  struct raspi4b_usb_storage_result_s r;
  assert(raspi4b_usb_storage_test(storage_device, &resources, &selector, &r) == 0);
  assert(r.max_lun == 0 && r.repeat_equal && fake.ep0_reset_commands == 1);
  storage_end(false);
}

static void storage_data_failures(void)
{
  for (unsigned int at = 0; at < 7; at++)
    for (unsigned int mode = 0; mode < 4; mode++)
      {
        if (mode == 2 && at == 1) { continue; } /* TUR has no data. */
        storage_start(at % 4);
        script_reads(999, 512);
        fail_step = at;
        int expected = -EPROTO;
        if (mode == 0) { wire_fault = 1; expected = -ETIMEDOUT; }
        if (mode == 1) { wire_fault = 3; }
        if (mode == 2) { target.steps[at].relevant--; }
        target.count = at + 1;
        if (mode == 3)
          {
            target.steps[at].status = 1;
            memset(&target.steps[target.count], 0, sizeof(target.steps[0]));
            target_sense(0x70, 2, 0x3a, 0);
            expected = -ENOMEDIUM;
          }
        struct raspi4b_usb_storage_result_s r;
        int ret = raspi4b_usb_storage_test(storage_device, &resources, &selector, &r);
        if (ret != expected) { fprintf(stderr, "data fault step=%u mode=%u got=%d want=%d\n", at, mode, ret, expected); }
        assert(ret == expected);
        assert(r.reads_completed == (at > 3 ? at - 3 : 0) &&
               !r.repeat_equal && !r.expected_crc_match);
        assert(fake.class_reset_requests == 0); /* No automatic reset/replay. */
        storage_end(true);
      }
  for (unsigned int mode = 0; mode < 4; mode++)
    {
      storage_start(mode);
      script_reads(999, 512);
      fail_step = mode < 2 ? (mode == 0 ? 4 : 6) : SIZE_MAX;
      wire_fault = 2; /* Change only the last byte of a repeat read. */
      if (mode < 2) { target.count = fail_step + 1; }
      selector.verify_crc = mode >= 2;
      selector.first_crc = mode == 2 ? 0x0552f411u : 0;
      selector.last_crc = mode == 3 ? 0xf996ec7du : 0; /* Mismatch each CRC independently. */
      struct raspi4b_usb_storage_result_s r;
      assert(raspi4b_usb_storage_test(storage_device, &resources, &selector, &r) == -EILSEQ);
      assert(r.reads_completed == (mode == 0 ? 2u : 4u) &&
             r.repeat_equal == (mode >= 2) && !r.expected_crc_match);
      storage_end(true);
    }
}

static void storage_reset_recovery(void)
{
  static uint8_t buffer[SCSI_READ_MAX];
  storage_start(2);
  script_reads(999, 512);
  /* Corrupt the CSW signature on the data phase of the repeated LBA0 read.
   * BOT must put the session into NEEDS_RESET without replaying the command.
   */
  fail_step = 4;
  wire_fault = 3;
  struct raspi4b_usb_storage_result_s r;
  int recovery_fault = raspi4b_usb_storage_test(storage_device, &resources,
                                                &selector, &r);
  if (recovery_fault != -EPROTO)
    { fprintf(stderr, "reset recovery fault got=%d stage=%u reads=%u\n",
              recovery_fault, r.stage, r.reads_completed); }
  assert(recovery_fault == -EPROTO);
  assert(r.stage == 8 && r.reads_completed == 1);
  struct scsi_device_s *scsi = raspi4b_usb_storage_scsi();
  assert(scsi != NULL && !scsi->ready);
  assert(fake.class_reset_requests == 0);
  assert(raspi4b_usb_storage_reset() == 0);
  assert(fake.class_reset_requests == 1 && fake.class_clear_requests == 2 &&
         fake.endpoint_status_requests == 2);
  assert(!scsi->ready);
  /* Recovery itself issues no SCSI command and does not replay a data TD. */
  assert(target.next == fail_step + 1);
  /* An explicit probe is required before this cached geometry can be used. */
  size_t completed = 0;
  assert(scsi_read(scsi, 0, 1, buffer, sizeof(buffer), &completed) == -ENODEV);
  target.count = 0;
  target.next = 0;
  target_probe(999, 512, false);
  int reprobe = scsi_probe(scsi);
  if (reprobe != 0)
    { fprintf(stderr, "reset recovery reprobe=%d next=%zu count=%zu phase=%u controls=%u resets=%u clears=%u status=%u\n",
              reprobe, target.next, target.count, phase, controls,
              fake.class_reset_requests, fake.class_clear_requests,
              fake.endpoint_status_requests); }
  assert(reprobe == 0);
  target_read(false, 0, 1, 512);
  assert(scsi_read(scsi, 0, 1, buffer, sizeof(buffer), &completed) == 0 &&
         completed == 1);
  storage_end(false);
}

static void storage_reset_rejections(void)
{
  struct raspi4b_usb_storage_result_s r;
  /* No retained session: reject without touching controller state. */
  storage_start(1);
  unsigned int writes = fake.mmio_writes;
  assert(raspi4b_usb_storage_reset() == -ENODEV);
  assert(fake.mmio_writes == writes && !fake.class_reset_requests);
  storage_end(false);

  /* Missing owner: reject before issuing any BOT request. */
  storage_start(1);
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  assert(owner->unlock(owner->context) == 0);
  writes = fake.mmio_writes;
  assert(raspi4b_usb_storage_reset() == -EPERM);
  assert(fake.mmio_writes == writes && !fake.class_reset_requests);
  assert(owner->lock(owner->context) == 0);
  storage_end(false);

  /* Failed setup never reaches a bound BOT object. */
  storage_start(1);
  selector.vendor ^= 1;
  assert(raspi4b_usb_storage_test(storage_device, &resources, &selector,
                                  &r) == -ENODEV);
  writes = fake.mmio_writes;
  assert(raspi4b_usb_storage_reset() == -ENODEV);
  assert(fake.mmio_writes == writes && !fake.class_reset_requests);
  storage_end(true);
}

#ifndef RASPI4B_STORAGE_TEST_MAIN
#define RASPI4B_STORAGE_TEST_MAIN main
#endif
int RASPI4B_STORAGE_TEST_MAIN(void)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  assert(owner->lock(owner->context) == 0);
  storage_preflight();
  storage_success();
  storage_control_failures();
  storage_data_failures();
  storage_reset_recovery();
  storage_reset_rejections();
  assert(owner->unlock(owner->context) == 0);
  printf("Pi 4B USB storage session/SCSI/MSC/BOT/xHCI passed: %u sessions, "
         "%u wire commands; explicit identity/selection, RAM comparison/CRC, "
         "actual owner and close/Halt retention verified.\n", sessions, commands);
  return 0;
}
