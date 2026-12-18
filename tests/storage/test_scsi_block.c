/****************************************************************************
 * tests/storage/test_scsi_block.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#define main scsi_base_tests_main
#include "test_scsi.c"
#undef main
#include "block_model.h"

static struct scsi_block_s block;
static unsigned int block_scenarios;

static void competing_registration(void)
{
  assert(owner_model.held);
  block.self = &block;
  block.state = SCSI_BLOCK_LIVE;
  block.opens = 5;
}

static void block_start(void)
{
  start(1024);
  probe(999, 512, false);
  memset(&block, 0, sizeof(block));
  block_model_start();
}

static void publish(void)
{
  assert(scsi_block_register(&block, &disk, &owner_ops, "/dev/usb0") == 0);
  assert(block.registered && block.state == SCSI_BLOCK_LIVE && !owner_model.held);
  assert(block.generation == disk.generation && block.blocks == 1000 && block.block_size == 512);
  assert(namespace_model.visible && !strcmp(namespace_model.path, "/dev/usb0"));
}

static void block_success(void)
{
  block_start();
  owner_model.lock_hook = competing_registration;
  assert(scsi_block_register(&block, &disk, &owner_ops, "/dev/usb0") == -EBUSY &&
         block.self == &block && block.state == SCSI_BLOCK_LIVE && block.opens == 5 &&
         !namespace_model.registrations && !owner_model.held);
  block_scenarios++;
  block_start();
  publish();
  const struct block_operations *ops = namespace_model.ops;
  struct inode *node = namespace_model.node;
  assert(scsi_block_detach(&block) == -EBUSY && !namespace_model.removals);
  assert(ops->open(node) == 0 && ops->open(node) == 0 && block.opens == 2);
  struct geometry geo;
  memset(&geo, 0xcc, sizeof(geo));
  assert(ops->geometry(node, &geo) == 0 && geo.geo_available &&
         !geo.geo_writeenabled && !geo.geo_mediachanged && geo.geo_nsectors == 1000 &&
         geo.geo_sectorsize == 512 && !strcmp(geo.geo_model, "SINX MODEL DISK 1.0"));
  target_read(false, 0x123, 2, 512);
  target_read(false, 0x125, 1, 512);
  assert(ops->read(node, output, 0x123, 3) == 3);
  check_bytes(0x123, 512, 1536);
  assert(block.last_completed == 3 && !block.last_read_error);
  unsigned int calls = target.commands;
  assert(ops->read(node, NULL, 1000, 0) == 0 && target.commands == calls);
  assert(ops->ioctl(node, 0, 0) == -ENOTTY && !ops->write);
#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
  assert(ops->unlink(node) == -EPERM);
#endif
  assert(scsi_block_detach(&block) == -EBUSY && !namespace_model.removals);
  assert(scsi_block_offline(&block) == 0 && block.device == NULL);
  assert(ops->open(node) == -ENODEV && ops->read(node, output, 0, 1) == -ENODEV);
  assert(ops->geometry(node, &geo) == 0 && !geo.geo_available &&
         geo.geo_mediachanged && !geo.geo_nsectors && !geo.geo_sectorsize);
  assert(scsi_block_detach(&block) == -EBUSY && !namespace_model.removals);
  assert(ops->close(node) == 0 && ops->close(node) == 0 && block.opens == 0);
  assert(ops->close(node) == -EINVAL);
  assert(scsi_block_detach(&block) == 0 && block.state == SCSI_BLOCK_RETIRED &&
         !block.registered && !namespace_model.visible && namespace_model.removals == 1);
  assert(scsi_block_detach(&block) == -EALREADY && namespace_model.removals == 1);
  assert(scsi_block_register(&block, &disk, &owner_ops, "/dev/usb0") == -EBUSY);
  target_done();
  block_scenarios++;
}

static void block_geometry_cases(void)
{
  const struct { uint64_t blocks; uint32_t size; } cases[] =
    {
      { 0, 512 }, { 1, 0 },
      { 1, 1 }, { 1, 512 }, { 1000, 520 }, { 1000, 4096 },
      { 1, 32767 }, { 1, 32768 }, { 1, 65536 },
      { UINT32_MAX, 1 }, { UINT32_MAX + 1ull, 1 },
      { UINT32_MAX + 1ull, 512 }, { UINT64_MAX, 1 },
      { INT64_MAX, 1 }, { INT64_MAX + 1ull, 1 },
      { INT64_MAX / 512, 512 }, { INT64_MAX / 512 + 1, 512 },
      { UINT64_MAX / 512 + 1, 512 }, { INT32_MAX / 512, 512 },
      { INT32_MAX / 512 + 1, 512 }
    };
  for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++)
    {
      block_start();
      /* Snapshot ABI admission independently of transport capacity probing. */
      disk.info.blocks = cases[c].blocks;
      disk.info.block_size = cases[c].size;
#ifdef TEST_FS_LARGEFILE
      bool fits = cases[c].blocks != 0 && cases[c].size != 0 && cases[c].size <= 32767 &&
                  cases[c].blocks <= (uint64_t)INT64_MAX / cases[c].size;
#else
      bool fits = cases[c].blocks != 0 && cases[c].size != 0 && cases[c].size <= 32767 &&
                  cases[c].blocks <= (uint64_t)INT32_MAX / cases[c].size;
#endif
      int ret = scsi_block_register(&block, &disk, &owner_ops, "/dev/usb0");
      assert(ret == (fits ? 0 : -EOVERFLOW));
      assert(namespace_model.registrations == (unsigned int)fits && !owner_model.held);
      if (fits)
        {
          struct geometry geo;
          assert(namespace_model.ops->geometry(namespace_model.node, &geo) == 0);
          assert((uint64_t)geo.geo_nsectors == cases[c].blocks &&
                 (uint32_t)geo.geo_sectorsize == cases[c].size);
        }
      else { assert(!block.self); }
      target_done();
      block_scenarios++;
    }
}

static void block_read_failures(void)
{
  for (unsigned int mode = 0; mode < 4; mode++)
    {
      block_start();
      publish();
      const struct block_operations *ops = namespace_model.ops;
      struct inode *node = namespace_model.node;
      assert(ops->open(node) == 0);
      target_read(false, 1, 2, 512);
      struct target_step_s *s = target_read(false, 3, 2, 512);
      int expected = -EPROTO;
      if (mode == 0) { s->relevant--; }
      if (mode == 1) { s->error = -ETIMEDOUT; expected = -ETIMEDOUT; }
      if (mode == 2)
        { s->status = 1; target_sense(0x70, 6, 0x28, 0); expected = -ESTALE; }
      if (mode == 3) { s->error = 1; expected = -EIO; }
      assert(ops->read(node, output, 1, 5) == 2);
      check_bytes(1, 512, 1024);
      assert(block.last_completed == 2 && block.last_read_error == expected && !disk.ready);
      assert(ops->read(node, output, 3, 1) == -ENODEV && block.last_completed == 0);
      struct geometry geo;
      assert(ops->geometry(node, &geo) == 0 && !geo.geo_available && geo.geo_mediachanged);
      /* Reprobe under the SAME owner still does not switch existing clients
       * to a new generation. A different block object is required.
       */
      assert(owner_lock(&owner_model) == 0);
      target_probe(999, 512, false);
      assert(scsi_probe(&disk) == 0);
      assert(owner_unlock(&owner_model) == 0);
      assert(ops->read(node, output, 0, 1) == -ESTALE &&
             ops->open(node) == -ESTALE);
      assert(ops->geometry(node, &geo) == 0 && !geo.geo_available);
      assert(ops->close(node) == 0);
      target_done();
      block_scenarios++;
    }
}

static void block_late_callbacks(void)
{
  const int remove_errors[] = { 0, -ENOENT, -EIO, 1 };
  for (size_t c = 0; c < sizeof(remove_errors) / sizeof(remove_errors[0]) + 1; c++)
    {
      block_start();
      publish();
      struct inode *old = namespace_model.node;
      const struct block_operations *ops = namespace_model.ops;
      assert(scsi_block_offline(&block) == 0);
      int expected;
      if (c == 4) { namespace_model.refs = 1; expected = -EBUSY; }
      else { namespace_model.remove_error = remove_errors[c]; expected = remove_errors[c] > 0 ? -EIO : remove_errors[c]; }
      assert(scsi_block_detach(&block) == expected &&
             block.state == SCSI_BLOCK_RETIRED && block.namespace_error == expected);
      assert(scsi_block_detach(&block) == -EALREADY && namespace_model.removals == 1);
      /* Destroy transport contents: late inode callbacks must not touch it. */
      memset(&disk, 0xe7, sizeof(disk));
      assert(ops->open(old) == -ENODEV && ops->read(old, output, 0, 1) == -ENODEV);
      struct geometry geo;
      assert(ops->geometry(old, &geo) == 0 && !geo.geo_available);
      if (c == 4)
        {
          /* A different medium can occupy the same namespace. The old inode
           * must neither read that medium nor remove its path on a retry.
           */
          start(1024);
          probe(999, 512, false);
          struct scsi_block_s replacement = { 0 };
          assert(scsi_block_register(&replacement, &disk, &owner_ops, "/dev/usb0") == 0);
          assert(ops->open(old) == -ENODEV && scsi_block_detach(&block) == -EALREADY &&
                 namespace_model.visible && namespace_model.removals == 1);
          assert(namespace_model.ops->open(namespace_model.node) == 0);
          assert(namespace_model.ops->close(namespace_model.node) == 0);
          assert(scsi_block_offline(&replacement) == 0);
          namespace_model.refs = 0;
          assert(scsi_block_detach(&replacement) == 0);
        }
      target_done();
      block_scenarios++;
    }
}

static void block_sync_failures(void)
{
  for (unsigned int action = 0; action < 8; action++)
    for (unsigned int positive = 0; positive < 2; positive++)
      {
        block_start();
        if (action < 5 || action == 7) { publish(); }
        struct inode *node = namespace_model.node;
        const struct block_operations *ops = namespace_model.ops;
        if (action == 1) { assert(ops->open(node) == 0); }
        if (action == 4) { assert(scsi_block_offline(&block) == 0); }
        if (action == 6) { disk.ready = false; }
        int fault = positive ? 1 : -EIO;
        owner_model.unlock_error = fault;
        struct geometry geo, saved;
        memset(&geo, 0xcc, sizeof(geo)); saved = geo;
        if (action == 0) { assert(ops->open(node) == -EUCLEAN); }
        if (action == 1) { assert(ops->close(node) == -EUCLEAN); }
        if (action == 2)
          {
            target_read(false, 1, 1, 512);
            assert(ops->read(node, output, 1, 1) == -EUCLEAN && block.last_completed == 1);
          }
        if (action == 3)
          {
            assert(ops->geometry(node, &geo) == -EUCLEAN);
            assert(!memcmp(&geo, &saved, sizeof(geo)));
          }
        if (action == 4) { assert(scsi_block_detach(&block) == -EUCLEAN); }
        if (action == 5 || action == 6)
          { assert(scsi_block_register(&block, &disk, &owner_ops, "/dev/usb0") == -EUCLEAN); }
        if (action == 7) { assert(scsi_block_offline(&block) == -EUCLEAN); }
        assert(owner_model.quarantined && owner_model.quarantines == 1 &&
               owner_model.fault_error == -EIO && owner_model.held);
        unsigned int locks = owner_model.locks;
        if (block.self)
          {
            assert(scsi_block_offline(&block) == -EUCLEAN &&
                   scsi_block_detach(&block) == -EUCLEAN);
            assert(owner_model.locks == locks); /* Never retry uncertain unlock. */
          }
        assert(owner_lock(&owner_model) == -EUCLEAN); /* Whole owner quarantined. */
        target_done();
        block_scenarios++;
      }
}

static void block_rejections(void)
{
  block_start();
  const char *paths[] = { "", "/dev/", "/tmp/a", "/dev/a/b", "/dev/.", "/dev/..",
                          "/dev/abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz1234567" };
  for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++)
    { assert(scsi_block_register(&block, &disk, &owner_ops, paths[i]) == -EINVAL); }
  assert(!owner_model.locks && !block.self);
  for (unsigned int mode = 0; mode < 5; mode++)
    {
      struct scsi_block_owner_s bad = owner_ops;
      struct scsi_device_s *d = &disk;
      if (mode == 0) { bad.lock = NULL; }
      if (mode == 1) { bad.unlock = NULL; }
      if (mode == 2) { bad.quarantine = NULL; }
      if (mode == 3) { d = NULL; }
      int ret = scsi_block_register(&block, d, &bad, mode == 4 ? NULL : "/dev/usb0");
      assert(ret == -EINVAL && !block.self);
    }
  for (unsigned int mode = 0; mode < 4; mode++)
    {
      block_start();
      owner_model.lock_error = mode == 0 ? -ETIMEDOUT : mode == 1 ? 1 : 0;
      if (mode == 2) { disk.ready = false; }
      if (mode == 3) { disk.busy = true; }
      assert(scsi_block_register(&block, &disk, &owner_ops, "/dev/usb0") ==
             (mode == 0 ? -ETIMEDOUT : mode == 1 ? -EIO : -ENODEV));
      assert(!block.self && !namespace_model.registrations && !owner_model.held);
    }
  for (unsigned int mode = 0; mode < 3; mode++)
    {
      block_start();
      namespace_model.register_error = mode == 0 ? -ENOMEM : mode == 1 ? -EEXIST : 1;
      assert(scsi_block_register(&block, &disk, &owner_ops, "/dev/usb0") ==
             (mode == 0 ? -ENOMEM : mode == 1 ? -EEXIST : -EIO));
      assert(block.self == &block && block.state == SCSI_BLOCK_RETIRED && !block.registered);
      assert(scsi_block_register(&block, &disk, &owner_ops, "/dev/usb0") == -EBUSY);
    }
  for (unsigned int fail_unlock = 0; fail_unlock < 2; fail_unlock++)
    {
      static union
      {
        struct scsi_block_s block;
        uint8_t bytes[65536];
      } alias;
      memset(&alias, 0, sizeof(alias));
      block_start();
      disk.staging = alias.bytes;
      disk.staging_size = sizeof(alias.bytes);
      owner_model.unlock_error = fail_unlock ? -EIO : 0;
      assert(scsi_block_register(&alias.block, &disk, &owner_ops, "/dev/usb0") ==
             (fail_unlock ? -EUCLEAN : -EINVAL));
      for (size_t i = 0; i < sizeof(alias.bytes); i++) { assert(alias.bytes[i] == 0); }
      assert(!namespace_model.registrations &&
             owner_model.quarantined == (bool)fail_unlock);
      target_done();
      block_scenarios++;
    }
  block_start();
  publish();
  const struct block_operations *ops = namespace_model.ops;
  struct inode *node = namespace_model.node;
  unsigned int commands = target.commands;
  assert(ops->read(node, output, 999, 2) == -ERANGE);
  assert(ops->read(node, (void *)&block, 0, 1) == -EINVAL);
  assert(ops->read(node, staging, 0, 1) == -EINVAL);
  assert(ops->read(node, NULL, 0, 1) == -EINVAL);
  assert(ops->geometry(node, NULL) == -EINVAL);
  assert(ops->geometry(node, (void *)&block) == -EINVAL);
  assert(ops->geometry(node, (void *)&disk) == -EINVAL);
  assert(ops->geometry(node, (void *)staging) == -EINVAL);
  assert(target.commands == commands && disk.ready);
  struct scsi_block_s copy = block;
  struct inode copied = { &copy };
  assert(ops->open(&copied) == -ENODEV && scsi_block_offline(&copy) == -ENODEV);
  owner_model.lock_error = -ETIMEDOUT;
  assert(ops->read(node, output, 0, 1) == -ETIMEDOUT);
  owner_model.lock_error = 1;
  assert(ops->open(node) == -EIO);
  owner_model.lock_error = 0;
  block.opens = (unsigned int)-1;
  assert(ops->open(node) == -EOVERFLOW);
  target_done();
  block_scenarios += 34;
}

int main(void)
{
  block_success();
  block_geometry_cases();
  block_read_failures();
  block_late_callbacks();
  block_sync_failures();
  block_rejections();
  printf("SCSI block/VFS passed: %u scenarios, blkcnt=%zu off=%zu blksize=%zu; "
         "owner/geometry/partial-read/tombstone/quarantine verified.\n",
         block_scenarios, sizeof(blkcnt_t), sizeof(off_t), sizeof(blksize_t));
  return 0;
}
