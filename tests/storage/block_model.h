/****************************************************************************
 * tests/storage/block_model.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/fs/fs.h"
#include "drivers/storage/scsi_block.h"

static struct
{
  bool held;
  bool quarantined;
  unsigned int locks;
  unsigned int unlocks;
  unsigned int quarantines;
  int lock_error;
  int unlock_error;
  int fault_error;
  void (*lock_hook)(void);
} owner_model;

static struct
{
  struct inode inodes[8];
  const struct block_operations *ops;
  struct inode *node;
  unsigned int count;
  bool visible;
  unsigned int refs;
  unsigned int registrations;
  unsigned int removals;
  int register_error;
  int remove_error;
  char path[64];
} namespace_model;

static int owner_lock(void *context)
{
  assert(context == &owner_model);
  owner_model.locks++;
  if (owner_model.quarantined) { return -EUCLEAN; }
  if (owner_model.lock_error) { return owner_model.lock_error; }
  if (owner_model.held) { return -EBUSY; }
  owner_model.held = true;
  if (owner_model.lock_hook != NULL) { owner_model.lock_hook(); }
  return 0;
}

static int owner_unlock(void *context)
{
  assert(context == &owner_model && owner_model.held && !owner_model.quarantined);
  owner_model.unlocks++;
  if (owner_model.unlock_error) { return owner_model.unlock_error; }
  owner_model.held = false;
  return 0;
}

static void owner_quarantine(void *context, int error)
{
  assert(context == &owner_model && owner_model.held && error < 0);
  owner_model.quarantines++;
  owner_model.quarantined = true;
  owner_model.fault_error = error;
}

static struct scsi_block_owner_s owner_ops =
  { owner_lock, owner_unlock, owner_quarantine, &owner_model };

int register_blockdriver(const char *path, const struct block_operations *ops,
                            mode_t mode, void *priv)
{
  assert(owner_model.held && !owner_model.quarantined);
  namespace_model.registrations++;
  assert(ops->open && ops->close && ops->read && !ops->write &&
         ops->geometry && ops->ioctl && mode == 0444);
  if (namespace_model.register_error) { return namespace_model.register_error; }
  if (namespace_model.visible) { return -EEXIST; }
  assert(namespace_model.count < 8);
  namespace_model.node = &namespace_model.inodes[namespace_model.count++];
  namespace_model.node->i_private = priv;
  namespace_model.ops = ops;
  strcpy(namespace_model.path, path);
  namespace_model.visible = true;
  return 0;
}

int unregister_blockdriver(const char *path)
{
  assert(owner_model.held && !owner_model.quarantined);
  namespace_model.removals++;
  assert(!strcmp(path, namespace_model.path));
  if (namespace_model.remove_error)
    {
      if (namespace_model.remove_error == -ENOENT) { namespace_model.visible = false; }
      return namespace_model.remove_error;
    }
  assert(namespace_model.visible);
  /* Actual fs_inoderemove.c unlinks BEFORE checking references. */
  namespace_model.visible = false;
  return namespace_model.refs ? -EBUSY : 0;
}

static void block_model_start(void)
{
  memset(&owner_model, 0, sizeof(owner_model));
  memset(&namespace_model, 0, sizeof(namespace_model));
}
