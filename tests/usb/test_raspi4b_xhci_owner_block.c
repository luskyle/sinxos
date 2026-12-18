/****************************************************************************
 * tests/usb/test_raspi4b_xhci_owner_block.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual BSP owner callbacks + block operations + SCSI. VFS and OS scheduling
 * are modeled; the independent target scripts are shared with core tests.
 ****************************************************************************/

#define main scsi_base_tests_main
#include "../storage/test_scsi.c"
#undef main
#include "sinxos/fs/fs.h"
#include "bsp/arm64/raspi4b/src/raspi4b_xhci_owner.h"
#include "owner_fixture.h"

static const struct block_operations *bops;
static struct inode node;
static unsigned int removals;

int register_blockdriver(const char *path, const struct block_operations *ops,
                            mode_t mode, void *priv)
{
  assert(raspi4b_xhci_owner_held() && !strcmp(path, "/dev/usb0") &&
         mode == 0444 && ops->read && !ops->write);
  bops = ops;
  node.i_private = priv;
  return 0;
}

int unregister_blockdriver(const char *path)
{
  assert(raspi4b_xhci_owner_held() && !strcmp(path, "/dev/usb0"));
  removals++;
  return -EBUSY; /* Namespace unlinked, late inode references remain. */
}

static int owned_transport(void *context, const uint8_t *cdb, size_t cdb_length,
                              void *data, size_t length, struct scsi_command_result_s *result)
{
  assert(raspi4b_xhci_owner_held());
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  assert(owner->lock(owner->context) == -EDEADLK);
  return transport(context, cdb, cdb_length, data, length, result);
}

static void competing_after_unlock(void)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  owner_fixture.task = 2;
  assert(raspi4b_xhci_owner_error() == -EIO && owner->lock(owner->context) == -EUCLEAN);
  owner_fixture.task = 1;
}

int main(void)
{
  const struct scsi_block_owner_s *owner = raspi4b_xhci_owner();
  struct scsi_block_s blocks[2] = { 0 };
  start(1024);
  probe(999, 512, false);
  disk.io.command = owned_transport;
  assert(scsi_block_register(&blocks[0], &disk, owner, "/dev/usb0") == 0);
  struct inode old = node;
  assert(bops->open(&node) == 0);
  target_read(false, 1, 2, 512);
  target_read(false, 3, 1, 512);
  assert(bops->read(&node, output, 1, 3) == 3);
  check_bytes(1, 512, 1536);
  assert(scsi_block_offline(&blocks[0]) == 0);
  assert(bops->close(&old) == 0);
  assert(scsi_block_detach(&blocks[0]) == -EBUSY && removals == 1);
  assert(scsi_block_register(&blocks[1], &disk, owner, "/dev/usb0") == 0);
  assert(bops->open(&old) == -ENODEV && scsi_block_detach(&blocks[0]) == -EALREADY &&
         removals == 1);
  assert(bops->open(&node) == 0);
  target_read(false, 4, 1, 512);
  owner_fixture.unlock_error = -EIO;
  owner_fixture.release_on_error = true;
  owner_fixture.after_release = competing_after_unlock;
  assert(bops->read(&node, output, 4, 1) == -EUCLEAN);
  assert(blocks[1].last_completed == 1 && blocks[1].sync_error == -EUCLEAN);
  assert(raspi4b_xhci_owner_error() == -EIO);
  unsigned int locks = owner_fixture.locks, unlocks = owner_fixture.unlocks;
  assert(bops->read(&node, output, 4, 1) == -EUCLEAN);
  assert(scsi_block_offline(&blocks[1]) == -EUCLEAN);
  assert(scsi_block_detach(&blocks[1]) == -EUCLEAN);
  assert(owner_fixture.locks == locks && owner_fixture.unlocks == unlocks);
  assert(owner->lock(owner->context) == -EUCLEAN); /* All controller users. */
  target_done();
  puts("Pi 4B actual owner/block/SCSI composition passed: real callback identity, "
       "shared locking, retired namespace and global unlock quarantine.");
  return 0;
}
