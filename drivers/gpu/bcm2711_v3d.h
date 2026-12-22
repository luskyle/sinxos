/****************************************************************************
 * drivers/gpu/bcm2711_v3d.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define BCM2711_V3D_TECH_VERSION 42u

struct bcm2711_v3d_ops_s
{
  int (*read32)(void *context, uintptr_t base, uint32_t offset,
                uint32_t *value);
};

struct bcm2711_v3d_identity_s
{
  uintptr_t hub_base;
  uintptr_t core_base;
  uint32_t hub_ident0;
  uint32_t hub_ident1;
  uint32_t hub_ident2;
  uint32_t hub_ident3;
  uint32_t core_ident0;
  uint32_t core_ident1;
  uint32_t core_ident2;
  uint8_t technology_version;
  uint8_t revision;
  uint8_t cores;
  uint8_t hosts;
  bool has_mmu;
  bool has_tfu;
  bool has_tsy;
  bool has_mso;
  bool has_l3_cache;
};

/* Read-only V3D 4.2 identification. Both windows must be non-null and
 * word-aligned. The backend performs only read32 operations. Identity is
 * published only after all seven reads and field checks succeed. */
int bcm2711_v3d_read_identity(const struct bcm2711_v3d_ops_s *ops,
                              void *context, uintptr_t hub_base,
                              uintptr_t core_base,
                              struct bcm2711_v3d_identity_s *identity);
