/****************************************************************************
 * tests/usb/test_usb_msc.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Production SCSI -> MSC -> BOT -> xHCI. Only target DMA payloads/events
 * are modeled. CDB expectations are scripted independently before I/O.
 ****************************************************************************/

#define USB_BOT_TEST_MAIN usb_bot_base_tests_main
#include "test_usb_bot.c"
#include "../storage/scsi_model.h"
#include "drivers/usb/usb_msc.h"

static struct usb_msc_s msc;
static uint8_t cpu_staging[65536];
static uint8_t read_output[196608];
static struct target_step_s *current_step;
static size_t inject_index;
static unsigned int inject_kind;
static unsigned int msc_scenarios;
static unsigned int msc_commands;
static void (*msc_command_guard)(void);

static void scsi_wire_payload(unsigned int slot, unsigned int id,
                                struct xhci_trb_s *trb)
{
  unsigned int phase = wire.phase;
  uint8_t *bytes = (uint8_t *)(uintptr_t)(trb->parameter - FAKE_BUS_OFFSET);
  if (phase == 0)
    {
      if (msc_command_guard != NULL) { msc_command_guard(); }
      assert(id == 2 && target.next < target.count);
      current_step = &target.steps[target.next];
      wire.expected_length = current_step->allocation;
      wire.expected_lun = msc.lun;
      wire.expected_in = true;
      wire.expected_cdb_length = current_step->cdb_length;
      memcpy(wire.expected_cdb, current_step->cdb, sizeof(wire.expected_cdb));
      wire.wire_bytes = current_step->relevant;
      wire.csw_residue = current_step->allocation - current_step->relevant;
      wire.csw_status = current_step->status;
      wire.data_stall = wire.csw_stalls = wire.fault_stage = wire.fault_mode = 0;
      if (target.next == inject_index)
        {
          if (inject_kind == 1) { wire.fault_stage = 1; wire.fault_mode = 2; }
          if (inject_kind == 2) { wire.data_stall = 1; }
          if (inject_kind == 3) { wire.csw_stalls = 1; }
        }
      assert(target_accept(bytes + 15, bytes[14], read_le(bytes + 8)) == current_step);
      unsigned int writes = fake.mmio_writes;
      assert(scsi_probe(&msc.scsi) == -EBUSY && fake.mmio_writes == writes);
      msc_commands++;
    }
  wire_payload(slot, id, trb);
  if (phase == 1) { target_reply(current_step, bytes, wire.wire_bytes); }
}

static void msc_start(unsigned int topology, bool fs, unsigned int lun, size_t limit)
{
  prepare(topology, 0, fs);
  assert(bind() == 0);
  memset(&msc, 0, sizeof(msc));
  memset(cpu_staging, 0xdd, sizeof(cpu_staging));
  memset(read_output, 0xcc, sizeof(read_output));
  unsigned int writes = fake.mmio_writes;
  assert(usb_msc_initialize(&msc, &bot, lun, cpu_staging, limit) == 0);
  assert(msc.scsi.self == &msc.scsi && !msc.scsi.ready &&
         fake.mmio_writes == writes);
  target_start();
  inject_index = SIZE_MAX;
  inject_kind = 0;
  current_step = NULL;
  fake.bulk_payload_hook = scsi_wire_payload;
}

static void msc_stop(void)
{
  target_done();
  assert(!msc.scsi.busy);
  assert(xhci_stop(&xhci) == 0);
  msc_scenarios++;
}

static void msc_check_output(uint64_t lba, uint32_t size, size_t bytes)
{
  for (size_t i = 0; i < bytes; i++)
    { assert(read_output[i] == target_byte(lba, size, i)); }
  for (size_t i = bytes; i < sizeof(read_output); i++) { assert(read_output[i] == 0xcc); }
}

static void msc_reads(void)
{
  const uint32_t block_sizes[] = { 1, 512, 520, 4096, 65536 };
  for (unsigned int topo = 0; topo <= 4; topo++)
    for (unsigned int fs = 0; fs < (topo ? 1u : 2u); fs++)
      for (unsigned int large = 0; large < 2; large++)
        for (size_t b = 0; b < sizeof(block_sizes) / sizeof(block_sizes[0]); b++)
          {
            uint32_t bs = block_sizes[b];
            uint64_t last = large ? UINT32_MAX + 0x12345678ull : 999999;
            uint64_t lba = large ? UINT32_MAX - 1ull : 0x1234;
            msc_start(topo, fs, large ? 15 : 0, sizeof(cpu_staging));
            target_probe(last, bs, false);
            assert(scsi_probe(&msc.scsi) == 0 && msc.scsi.ready);
            assert(msc.scsi.info.blocks == last + 1 && msc.scsi.info.block_size == bs &&
                   msc.scsi.info.capacity16 == (bool)large);
            size_t blocks = sizeof(cpu_staging) / bs * 2 + 1;
            uint64_t pos = lba;
            for (size_t left = blocks; left; )
              {
                size_t n = sizeof(cpu_staging) / bs;
                if (n > left) { n = left; }
                if (pos <= UINT32_MAX)
                  {
                    if (n > 65535) { n = 65535; }
                    if (n > UINT32_MAX - pos + 1) { n = UINT32_MAX - pos + 1; }
                  }
                target_read(pos > UINT32_MAX, pos, n, bs);
                left -= n;
                pos += n;
              }
            size_t done = 77;
            assert(scsi_read(&msc.scsi, lba, blocks, read_output, sizeof(read_output), &done) == 0);
            assert(done == blocks && msc.scsi.ready);
            msc_check_output(lba, bs, blocks * bs);
            unsigned int cbws = wire.cbws;
            assert(scsi_read(&msc.scsi, msc.scsi.info.blocks, 0, NULL, 0, &done) == 0 &&
                   done == 0 && wire.cbws == cbws);
            assert(target.commands == wire.cbws && wire.cbws == wire.csws);
            msc_stop();
          }
}

static void msc_failures(void)
{
  for (unsigned int topo = 0; topo <= 4; topo++)
    for (unsigned int mode = 0; mode < 7; mode++)
      {
        msc_start(topo, true, 7, 1024);
        target_probe(999, 512, false);
        assert(scsi_probe(&msc.scsi) == 0);
        target_read(false, 1, 2, 512);
        struct target_step_s *failed = target_read(false, 3, 2, 512);
        size_t failed_index = target.count - 1;
        int expected = -EPROTO;
        if (mode == 0) { failed->relevant = 1023; }
        if (mode == 1 || mode == 2 || mode == 3)
          {
            failed->status = 1;
            target_sense(mode == 2 ? 0x72 : 0x70, 2, mode == 1 ? 0x3a : 4, 0);
            expected = mode == 1 ? -ENOMEDIUM : -EAGAIN;
          }
        if (mode == 3)
          {
            /* Real IN STALL: xHCI cannot report an available prefix.
             * Valid CSW status1 still must reach one REQUEST SENSE.
             */
            inject_index = failed_index;
            inject_kind = 2;
          }
        if (mode == 4)
          {
            inject_index = failed_index;
            inject_kind = 2;
            expected = -ENODATA; /* status0 unknown prefix never published. */
          }
        if (mode == 5)
          {
            inject_index = failed_index;
            inject_kind = 1;
            expected = -ETIMEDOUT;
          }
        if (mode == 6)
          {
            /* A first CSW STALL retries only CSW, no command replay. */
            inject_index = failed_index;
            inject_kind = 3;
            target_read(false, 5, 1, 512);
            expected = 0;
          }
        size_t done = 77;
        assert(scsi_read(&msc.scsi, 1, 5, read_output, sizeof(read_output), &done) == expected);
        assert(done == (mode == 6 ? 5u : 2u) && msc.scsi.ready == (mode == 6));
        msc_check_output(1, 512, done * 512);
        if (mode == 5)
          {
            assert(bot.state == USB_BOT_NEEDS_RESET && !msc.scsi.last_error.sense.valid);
            target_done(); /* No implicit sense or retry after unknown CBW. */
            clear_bulk_fault();
            assert(usb_bot_reset(&bot) == 0 && bot.state == USB_BOT_READY);
            assert(fake.class_reset_requests == 1);
          }
        else { assert(bot.state == USB_BOT_READY); }
        if (mode != 6)
          {
            size_t before = target.next;
            done = 77;
            assert(scsi_read(&msc.scsi, 1, 1, read_output, sizeof(read_output), &done) == -ENODEV &&
                   done == 77 && target.next == before);
            inject_kind = 0;
            target_probe(99, 520, true);
            assert(scsi_probe(&msc.scsi) == 0 && msc.scsi.generation == 2 &&
                   msc.scsi.info.block_size == 520);
          }
        msc_stop();
      }
  /* REQUEST SENSE itself fails: neither recursion nor original replay. */
  for (unsigned int stage = 0; stage < 4; stage++)
    {
      msc_start(0, false, 0, 4096);
      target_inquiry(stage == 3);
      if (stage >= 1) { target_tur(); }
      if (stage >= 2) { target_capacity10(999, 512); }
      if (stage == 3) { target_capacity16(999, 512); }
      target.steps[target.count - 1].status = 1;
      target_sense(0x70, 6, 0x28, 0)->status = 1;
      assert(scsi_probe(&msc.scsi) == -EIO && !msc.scsi.ready &&
             msc.scsi.last_error.sense_error == -EIO);
      msc_stop();
    }
}

static void msc_rejections(void)
{
  prepare(0, 0, false);
  assert(bind() == 0);
  for (unsigned int mode = 0; mode < 14; mode++)
    {
      memset(&msc, 0, sizeof(msc));
      struct usb_msc_s before = msc;
      void *staging_arg = cpu_staging;
      struct usb_msc_s *msc_arg = &msc;
      struct usb_bot_s *bot_arg = &bot;
      size_t size = sizeof(cpu_staging);
      unsigned int lun = 0;
      if (mode == 0) { staging_arg = &msc; }
      if (mode == 1) { staging_arg = &bot; }
      if (mode == 2) { staging_arg = data_dma; }
      if (mode == 3) { staging_arg = cbw_dma; size = sizeof(cbw_dma); }
      if (mode == 4) { staging_arg = csw_dma; size = sizeof(csw_dma); }
      if (mode == 5) { staging_arg = scratch_dma; size = sizeof(scratch_dma); }
      if (mode == 6) { size = 251; }
      if (mode == 7) { staging_arg = (void *)(UINTPTR_MAX - 3); }
      if (mode == 8) { msc_arg = (void *)&bot; }
      if (mode == 9) { msc_arg = NULL; }
      if (mode == 10) { bot_arg = NULL; }
      if (mode == 11) { lun = 16; }
      if (mode == 12) { bot.max_lun = 0; lun = 1; }
      if (mode == 13) { bot.state = USB_BOT_NEEDS_RESET; }
      unsigned int writes = fake.mmio_writes;
      assert(usb_msc_initialize(msc_arg, bot_arg, lun, staging_arg, size) < 0);
      assert(!memcmp(&msc, &before, sizeof(msc)) && fake.mmio_writes == writes);
      bot.max_lun = 15;
      bot.state = USB_BOT_READY;
      msc_scenarios++;
    }
  memset(&msc, 0, sizeof(msc));
  assert(usb_msc_initialize(&msc, &bot, 0, cpu_staging, sizeof(cpu_staging)) == 0);
  assert(usb_msc_initialize(&msc, &bot, 0, cpu_staging, sizeof(cpu_staging)) == -EBUSY);
  struct usb_msc_s copy = msc;
  assert(scsi_probe(&copy.scsi) == -ENODEV);
  /* Even manually copying the embedded SCSI self cannot make its owner
   * into a canonical MSC handle: callback independently validates owner.
   */
  copy.scsi.self = &copy.scsi;
  copy.scsi.io.context = &copy;
  assert(scsi_probe(&copy.scsi) == -ENODEV);
  assert(xhci_stop(&xhci) == 0);
  unsigned int writes = fake.mmio_writes;
  assert(scsi_probe(&msc.scsi) < 0 && !msc.scsi.ready && fake.mmio_writes == writes);
  msc_scenarios += 4;
}

#ifndef USB_MSC_TEST_MAIN
#define USB_MSC_TEST_MAIN main
#endif

int USB_MSC_TEST_MAIN(void)
{
  msc_reads();
  msc_failures();
  msc_rejections();
  printf("USB MSC/SCSI/BOT/xHCI passed: %u scenarios, %u actual command chains; "
         "root/TT paths, bounded reads, sense and explicit recovery verified.\n",
         msc_scenarios, msc_commands);
  return 0;
}
