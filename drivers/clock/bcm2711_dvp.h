/****************************************************************************
 * drivers/clock/bcm2711_dvp.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_DVP_PORT_COUNT 2u
#define BCM2711_DVP_MISC_CONFIG 0x08u

struct bcm2711_dvp_ops_s
{
  /* Serialized access to the 16-byte DVP block. Only MISC_CONFIG is used. */
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_dvp_s;

struct bcm2711_dvp_lease_s
{
  struct bcm2711_dvp_s *controller;
  struct bcm2711_dvp_lease_s *next;
  unsigned int port;
  bool active;
  bool enabled;
};

struct bcm2711_dvp_s
{
  struct bcm2711_dvp_s *identity;
  struct bcm2711_dvp_ops_s ops;
  struct bcm2711_dvp_lease_s *leases;
  struct bcm2711_dvp_lease_s *fault_lease;
  uint32_t original;
  uint32_t current;
  bool fault;
};

/* The original MISC_CONFIG value is read once; no write is performed. Each
 * activated HDMI port is a separate, active-low gate lease (bit 3/4). */
int bcm2711_dvp_initialize(struct bcm2711_dvp_s *dvp,
                           const struct bcm2711_dvp_ops_s *ops);
int bcm2711_dvp_acquire(struct bcm2711_dvp_s *dvp,
                        struct bcm2711_dvp_lease_s *lease,
                        unsigned int port);
int bcm2711_dvp_enable(struct bcm2711_dvp_lease_s *lease);
int bcm2711_dvp_disable(struct bcm2711_dvp_lease_s *lease);
/* Restore this port's original gate bit without changing other leases. */
int bcm2711_dvp_restore(struct bcm2711_dvp_lease_s *lease);
/* Release only after the bit is restored and the full RMW check passes. */
int bcm2711_dvp_release(struct bcm2711_dvp_lease_s *lease);
/* Owner-only recovery restores exactly this lease and verifies that no other
 * bit drifted. A failed write or readback keeps the lease for retry. */
int bcm2711_dvp_recover_release(struct bcm2711_dvp_lease_s *lease);
int bcm2711_dvp_uninitialize(struct bcm2711_dvp_s *dvp);

/* The v6.6 reset-simple provider has no reset_us value, so its pulse reset
 * operation returns -ENOTSUP. Do not fabricate a pulse or ignore that result. */
int bcm2711_dvp_reset_unavailable(struct bcm2711_dvp_s *dvp,
                                  unsigned int port);
