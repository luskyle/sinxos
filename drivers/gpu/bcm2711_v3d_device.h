/****************************************************************************
 * drivers/gpu/bcm2711_v3d_device.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "bcm2711_v3d.h"

/* Explicit V3D device transaction. Initialization is read-only: it snapshots
 * the firmware domain and clock state. start may power the domain and clock
 * on, then opens and executes the reset/ASB owner and reads the V3D 4.2
 * identity. Every completion point is rechecked. Reset/ASB is restored before
 * clock, and clock before the original domain state; recover_close is the sole
 * fault exit. */
struct bcm2711_v3d_device_ops_s
{
  int (*power_state)(void *context, bool *on, bool *exists);
  int (*power_set)(void *context, bool on);
  int (*clock_state)(void *context, bool *enabled);
  int (*clock_set)(void *context, bool enabled);
  int (*reset_open)(void *context);
  int (*reset_execute)(void *context);
  int (*reset_close)(void *context);
  int (*reset_recover_close)(void *context);
  int (*read_identity)(void *context,
                       struct bcm2711_v3d_identity_s *identity);
};

struct bcm2711_v3d_device_s
{
  struct bcm2711_v3d_device_s *identity;
  const struct bcm2711_v3d_device_ops_s *ops;
  void *context;
  struct bcm2711_v3d_identity_s hardware;
  bool power_original_on;
  bool power_current_on;
  bool power_owned;
  bool clock_original_enabled;
  bool clock_current_enabled;
  bool clock_owned;
  bool reset_owned;
  bool ready;
  bool started;
  bool fault;
};

int bcm2711_v3d_device_initialize(
  struct bcm2711_v3d_device_s *session,
  const struct bcm2711_v3d_device_ops_s *ops, void *context);

/* Bring the domain up if required, open/execute reset, and read identity.
 * Any failure retains the session in FAULT for recover_close. */
int bcm2711_v3d_device_start(struct bcm2711_v3d_device_s *session);

/* Restore reset/ASB and original firmware domain state while retaining the
 * initialized session. Healthy restore rejects external drift. */
int bcm2711_v3d_device_restore(struct bcm2711_v3d_device_s *session);

/* Healthy restore then clear. Faults and external drift retain the session. */
int bcm2711_v3d_device_close(struct bcm2711_v3d_device_s *session);

/* Recover reset/ASB first, then restore the original firmware domain state.
 * Clock and power are restored only after reset/ASB is safe. */
int bcm2711_v3d_device_recover_close(struct bcm2711_v3d_device_s *session);
