/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "drivers/gpu/bcm2711_v3d.h"
#include "raspi4b_v3d_resources.h"

struct raspi4b_v3d_ops_s
{
  int (*power_state)(void *context, unsigned int domain, bool *on,
                     bool *exists);
  int (*clock_state)(void *context, unsigned int clock_id, bool *enabled);
  int (*read32)(void *context, uintptr_t base, uint32_t offset,
                uint32_t *value);
};

struct raspi4b_v3d_probe_result_s
{
  struct bcm2711_v3d_identity_s identity;
  bool power_on_before;
  bool power_on_after;
  bool clock_enabled_before;
  bool clock_enabled_after;
};

/* Read-only V3D identification under stable firmware power ownership. The
 * caller must provide an explicitly enabled resource node. Domain1 and
 * clock5 must already be on; this function never changes them. A state
 * change during the seven register reads returns EUCLEAN without publishing
 * identity. */
int raspi4b_v3d_probe(const struct raspi4b_v3d_resources_s *resources,
                      const struct raspi4b_v3d_ops_s *ops, void *context,
                      struct raspi4b_v3d_probe_result_s *result);

/* Native probe using the initialized firmware PM power and clock providers
 * and the statically mapped BCM2711 device window. Config-gated late init
 * invokes this after an explicit overlay enables the V3D node. */
int raspi4b_v3d_probe_native(struct raspi4b_v3d_probe_result_s *result);

/* Config-gated late-init entry. A disabled/absent V3D node is recorded as
 * absent and returns success without touching firmware or MMIO. Enabled
 * hardware follows probe_native's read-only/stable-state checks. */
int raspi4b_v3d_initialize(void);

/* Return the cached late-init identity, or its cached probe error. A disabled
 * or absent stock DTB node produces -ENODEV. This function performs no MMIO
 * or firmware access. */
int raspi4b_v3d_get_identity(struct raspi4b_v3d_probe_result_s *result);
