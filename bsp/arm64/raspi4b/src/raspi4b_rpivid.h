/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2711_rpivid.h"
#include "raspi4b_rpivid_resources.h"

struct raspi4b_rpivid_ops_s
{
  int (*clock_state)(void *context, unsigned int clock_id, bool *enabled);
  int (*read32)(void *context, uintptr_t base, uint32_t offset,
                uint32_t *value);
};

struct raspi4b_rpivid_probe_result_s
{
  struct bcm2711_rpivid_identity_s identity;
  bool clock_enabled_before;
  bool clock_enabled_after;
};

/* Read-only probe under an already enabled HEVC clock. The callback never
 * changes clock state; a missing/disabled clock returns -EAGAIN and clock
 * drift across the two reads returns -EUCLEAN without publishing results. */
int raspi4b_rpivid_probe(
  const struct raspi4b_rpivid_resources_s *resources,
  const struct raspi4b_rpivid_ops_s *ops, void *context,
  struct raspi4b_rpivid_probe_result_s *result);

int raspi4b_rpivid_probe_native(
  struct raspi4b_rpivid_probe_result_s *result);
int raspi4b_rpivid_selftest(
  struct raspi4b_rpivid_probe_result_s *result);
