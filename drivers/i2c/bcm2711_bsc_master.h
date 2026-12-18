/****************************************************************************
 * drivers/i2c/bcm2711_bsc_master.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/i2c/i2c_master.h"
#include "sinxos/libs/mutex.h"
#include "bcm2711_bsc.h"

struct bcm2711_bsc_master_config_s
{
  struct bcm2711_bsc_ops_s ops;
  uint32_t parent_hz;
  unsigned int poll_limit;
  unsigned int timeout_us;
  unsigned int mutex_timeout_ms;
};

struct bcm2711_bsc_master_s
{
  struct i2c_master_s device; /* Must be first. */
  struct bcm2711_bsc_master_s *identity;
  struct bcm2711_bsc_s core;
  mutex_t mutex;
  struct bcm2711_bsc_result_s last;
  unsigned int timeout_us;
  unsigned int mutex_timeout_ms;
  unsigned int completed_messages;
  int error;
  int sync_error;
  bool mutex_ready;
  bool ready;
  bool lock_fault;
};

/* Zero-initialize a resident object; the BSP owns mapping/clock/pin admission.
 * Register/unregister while all clients are quiesced. This does not register
 * a device node. On initialization failure, retain the object if identity is
 * still non-NULL and explicitly uninitialize it before reuse.
 *
 * transfer honors STOP, NOSTOP and compatible NOSTART continuations. All
 * descriptors, groups and timing are validated before any bus operation.
 * Merged fragments allocate at most 65535 bytes per hardware message; failure
 * precedes all MMIO. Partial RX is scattered back only for bytes received.
 * Last result fields may be inspected only after clients are quiesced.
 */
int bcm2711_bsc_master_initialize(struct bcm2711_bsc_master_s *master,
                                  const struct bcm2711_bsc_master_config_s *config);
/* Same OS/lifetime contract, with config.parent_hz interpreted as a
 * guaranteed parent ceiling. See the core's initialize_ceiling contract.
 */
int bcm2711_bsc_master_initialize_ceiling(
  struct bcm2711_bsc_master_s *master,
  const struct bcm2711_bsc_master_config_s *config);
int bcm2711_bsc_master_uninitialize(struct bcm2711_bsc_master_s *master);

/* Controller recovery only, after the BSP confirms continued ownership.
 * Does not prove SDA/SCL idle or generate GPIO bus-clear pulses.
 * Generic I2C_RESET returns ENOTSUP until a board bus-clear path is validated.
 * Mutex unlock failure quarantines the entire object; external OS recovery
 * is required instead of retrying an uncertain unlock from another task.
 */
int bcm2711_bsc_master_recover(struct bcm2711_bsc_master_s *master);
