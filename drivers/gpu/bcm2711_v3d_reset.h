/****************************************************************************
 * drivers/gpu/bcm2711_v3d_reset.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define BCM2711_V3D_ASB_BRIDGE_ID UINT32_C(0x62726467)

/* BCM2711 V3D reset and AXI bridge ownership. The firmware power domain and
 * V3D clock must already be active before initialize; this layer never changes
 * either and never touches the power-domain switch. It snapshots the GRAFX
 * reset bit and both V3D ASB controls, performs an explicit disable/reset/
 * enable sequence, and restores the snapshot on healthy close or recovery. */
struct bcm2711_v3d_reset_ops_s
{
  int (*read32)(void *context, uintptr_t address, uint32_t *value);
  int (*write32)(void *context, uintptr_t address, uint32_t value);
  void (*delay_us)(void *context, unsigned int microseconds);
  int (*power_state)(void *context, bool *on, bool *exists);
  int (*clock_state)(void *context, bool *enabled);
};

struct bcm2711_v3d_reset_s
{
  struct bcm2711_v3d_reset_s *identity;
  const struct bcm2711_v3d_reset_ops_s *ops;
  void *context;
  uintptr_t pm_base;
  uintptr_t asb_base;
  uintptr_t rpivid_base;
  uint32_t bridge_id;
  uint32_t pm_original;
  uint32_t slave_original;
  uint32_t master_original;
  uint32_t pm_current;
  uint32_t slave_current;
  uint32_t master_current;
  bool ready;
  bool fault;
};

/* Read-only snapshot. The caller must provide aligned non-overlapping PM,
 * ASB bridge and RPiVid ASB windows, an active firmware power domain, an
 * enabled V3D clock and the exact ASB bridge identity. No register is written
 * during initialization; any failure leaves the session unchanged. */
int bcm2711_v3d_reset_initialize(
  struct bcm2711_v3d_reset_s *session,
  const struct bcm2711_v3d_reset_ops_s *ops, void *context,
  uintptr_t pm_base, uintptr_t asb_base, uintptr_t rpivid_base);

/* Disable the ASB endpoints, assert and release V3D reset, then enable the
 * master and slave bridges in that order. Power and clock are checked before
 * each sequence and after completion. Any error latches fault; only an
 * explicit recover_close can clear it. */
int bcm2711_v3d_reset_execute(struct bcm2711_v3d_reset_s *session);

/* Return to the initialization snapshot after confirming that the session's
 * last expected register state has not changed externally. */
int bcm2711_v3d_reset_restore(struct bcm2711_v3d_reset_s *session);

/* Healthy restore-or-close. A fault or external drift retains the session. */
int bcm2711_v3d_reset_close(struct bcm2711_v3d_reset_s *session);

/* Owner recovery after fixing the cause. It requires power and clock active,
 * restores the original registers without replaying a reset request, verifies
 * the bridge controls, and clears the session only on full success. */
int bcm2711_v3d_reset_recover_close(struct bcm2711_v3d_reset_s *session);
