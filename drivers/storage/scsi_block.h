/****************************************************************************
 * drivers/storage/scsi_block.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "scsi.h"

#define SCSI_BLOCK_PATH_MAX 64u

/* These callbacks MUST use the same controller-wide lock as every transport,
 * hub/class operation, recovery and stop. All callbacks are bounded and
 * non-reentrant. A failed lock did not acquire it. An unsuccessful unlock
 * must not admit another controller user before quarantine takes effect.
 * quarantine cannot fail:
 * it must prevent ALL controller users after an uncertain unlock.
 * The owner and lock context outlive every possible inode callback.
 */
struct scsi_block_owner_s
{
  int (*lock)(void *context);
  int (*unlock)(void *context);
  void (*quarantine)(void *context, int error);
  void *context;
};

enum scsi_block_state_e
{
  SCSI_BLOCK_NEW = 0,
  SCSI_BLOCK_LIVE,
  SCSI_BLOCK_OFFLINE,
  SCSI_BLOCK_RETIRED
};

struct scsi_block_s
{
  struct scsi_block_s *self;
  struct scsi_block_owner_s owner;
  struct scsi_device_s *device;
  uint64_t generation;
  uint64_t blocks;
  uint32_t block_size;
  unsigned int opens;
  enum scsi_block_state_e state;
  bool registered;
  int sync_error;
  int namespace_error;
  int last_read_error;
  size_t last_completed;
  char model[41];
  char path[SCSI_BLOCK_PATH_MAX];
};

/* Zero-initialize a resident CPU object (never a DMA workspace); this
 * publishes a 0444 block node only
 * for an already probed medium whose blocks, block size AND total bytes fit
 * the current VFS ABI. No probe, write, reset, mount or clipping of capacity.
 * Failures after self is set retain the exact object: no automatic reuse.
 * The caller exclusively owns this /dev/<leaf> namespace entry.
 * These three APIs acquire owner.lock: do not call with that lock held.
 */
int scsi_block_register(struct scsi_block_s *block, struct scsi_device_s *device,
                          const struct scsi_block_owner_s *owner, const char *path);

/* Wait for current controller operations and reject future opens/reads.
 * Existing opens can still close. Only success permits owner to retire the
 * transport; this does NOT stop DMA, reset hardware or release mappings.
 * The block object and synchronization owner remain resident tombstones.
 */
int scsi_block_offline(struct scsi_block_s *block);

/* Require OFFLINE and zero successful opens. Attempt namespace removal ONCE.
 * In this VFS, -EBUSY means already unlinked but inode references remain.
 * All attempted removals retire the object, including other errors. Retain
 * object/owner for delayed inode callbacks; never retry the path or bind a
 * new medium to this object. External namespace recovery handles other errors.
 * No resource is freed, even after a successful detach.
 */
int scsi_block_detach(struct scsi_block_s *block);
