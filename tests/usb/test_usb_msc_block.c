/****************************************************************************
 * tests/usb/test_usb_msc_block.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * VFS operations use the real SCSI/MSC/BOT/xHCI chain and independent target.
 ****************************************************************************/

#define USB_MSC_TEST_MAIN usb_msc_base_tests_main
#include "test_usb_msc.c"
#include "../storage/block_model.h"

static unsigned int block_chains;
static unsigned int block_commands;

static void shared_guard(void)
{
  assert(owner_model.held && !owner_model.quarantined);
  /* Another controller user cannot acquire the shared owner during any
   * CBW. No controller operation is substituted by this synchronization.
   */
  assert(owner_lock(&owner_model) == -EBUSY);
}

int main(void)
{
  for (unsigned int topo = 0; topo <= 4; topo++)
    for (unsigned int large = 0; large < 2; large++)
      for (unsigned int fault = 0; fault < 3; fault++)
        {
          msc_command_guard = NULL;
          msc_start(topo, topo != 0, 7, 1024);
          block_model_start();
          struct scsi_block_s block = { 0 };
          uint64_t last = large ? UINT32_MAX + 4096ull : 999999;
          uint64_t lba = large ? UINT32_MAX - 1ull : 0x1234;
          target_probe(last, 512, false);
          /* Probe/recovery and block operations share the same owner. */
          assert(owner_lock(&owner_model) == 0);
          msc_command_guard = shared_guard;
          assert(scsi_probe(&msc.scsi) == 0);
          assert(owner_unlock(&owner_model) == 0);
          unsigned int calls = target.commands;
          int ret = scsi_block_register(&block, &msc.scsi, &owner_ops, "/dev/usb0");
#ifndef TEST_FS_LARGEFILE
          if (large)
            {
              assert(ret == -EOVERFLOW && !namespace_model.registrations &&
                     !block.self && target.commands == calls);
              block_commands += target.commands;
              msc_stop();
              block_chains++;
              continue;
            }
#endif
          assert(ret == 0 && target.commands == calls);
          const struct block_operations *ops = namespace_model.ops;
          struct inode *inode = namespace_model.node;
          assert(ops->open(inode) == 0);
          struct geometry geo;
          assert(ops->geometry(inode, &geo) == 0 && geo.geo_available &&
                 (uint64_t)geo.geo_nsectors == last + 1 && geo.geo_sectorsize == 512 &&
                 !geo.geo_writeenabled && !ops->write);
          target_read(false, lba, 2, 512);
          struct target_step_s *s = target_read(large, lba + 2, 2, 512);
          int expected = 0;
          if (fault == 1) { s->relevant--; expected = -EPROTO; }
          if (fault == 2)
            {
              s->status = 1;
              target_sense(0x70, 2, 0x3a, 0);
              expected = -ENOMEDIUM;
            }
          if (fault == 0) { target_read(large, lba + 4, 1, 512); }
          assert(ops->read(inode, read_output, (blkcnt_t)lba, 5) == (fault ? 2 : 5));
          assert(block.last_completed == (fault ? 2u : 5u) &&
                 block.last_read_error == expected);
          msc_check_output(lba, 512, block.last_completed * 512);
          assert(ops->geometry(inode, &geo) == 0 && geo.geo_available == !fault &&
                 geo.geo_mediachanged == (bool)fault);
          if (fault) { assert(ops->read(inode, read_output, 0, 1) == -ENODEV); }
          assert(scsi_block_offline(&block) == 0);
          /* Closing the actual controller is now allowed. Old VFS callbacks
           * are still valid, but cannot access the retired transport.
           */
          assert(owner_lock(&owner_model) == 0);
          assert(xhci_stop(&xhci) == 0);
          memset(&msc, 0xe7, sizeof(msc));
          memset(&bot, 0xe7, sizeof(bot));
          assert(owner_unlock(&owner_model) == 0);
          assert(ops->read(inode, read_output, 0, 1) == -ENODEV);
          assert(ops->close(inode) == 0);
          namespace_model.refs = 1; /* A delayed stat/open reference. */
          assert(scsi_block_detach(&block) == -EBUSY && !namespace_model.visible);
          assert(ops->open(inode) == -ENODEV);
          assert(ops->geometry(inode, &geo) == 0 && !geo.geo_available);
          assert(scsi_block_detach(&block) == -EALREADY && namespace_model.removals == 1);
          target_done();
          block_commands += target.commands;
          block_chains++;
        }
  printf("USB block/SCSI/MSC/BOT/xHCI passed: %u sessions, %u wire commands, "
         "blkcnt=%zu off=%zu; shared owner, prefix reads and retired callbacks verified.\n",
         block_chains, block_commands, sizeof(blkcnt_t), sizeof(off_t));
  return 0;
}
