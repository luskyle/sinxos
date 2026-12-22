/****************************************************************************
 * drivers/gpu/bcm2711_v3d_cache.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct bcm2711_v3d_cache_ops_s
{
  int (*read32)(void *context, uintptr_t address, uint32_t *value);
  int (*write32)(void *context, uintptr_t address, uint32_t value);
  void (*delay_us)(void *context, unsigned int microseconds);
};

/* V3D 4.2 cache invalidation is an action, not persistent configuration.
 * initialize is read-only and requires an idle L2T flush unit. start only
 * marks ownership. invalidate waits for any prior flush/write-combiner
 * activity, triggers an L2T flush, then invalidates the texture, data,
 * uniform and instruction slice caches. Accesses are stalled by hardware
 * while the triggered L2T flush completes. close and recover_close drain
 * that bounded activity before releasing ownership. clean separately writes
 * back the TMU combiner and L2T for compute result visibility. There are no
 * persistent cache configuration values to restore. */
struct bcm2711_v3d_cache_s
{
  struct bcm2711_v3d_cache_s *identity;
  const struct bcm2711_v3d_cache_ops_s *ops;
  void *context;
  uintptr_t core_base;
  uint64_t invalidations;
  uint64_t cleans;
  int last_error;
  bool ready;
  bool active;
  bool fault;
};

int bcm2711_v3d_cache_initialize(struct bcm2711_v3d_cache_s *session,
                                 const struct bcm2711_v3d_cache_ops_s *ops,
                                 void *context, uintptr_t core_base);
int bcm2711_v3d_cache_start(struct bcm2711_v3d_cache_s *session);
int bcm2711_v3d_cache_invalidate(struct bcm2711_v3d_cache_s *session);
int bcm2711_v3d_cache_clean(struct bcm2711_v3d_cache_s *session);
int bcm2711_v3d_cache_close(struct bcm2711_v3d_cache_s *session);
int bcm2711_v3d_cache_recover_close(struct bcm2711_v3d_cache_s *session);
