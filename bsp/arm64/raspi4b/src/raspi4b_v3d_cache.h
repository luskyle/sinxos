/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_cache.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_v3d_cache.h"

struct raspi4b_v3d_cache_s
{
  struct bcm2711_v3d_cache_s cache;
};

int raspi4b_v3d_cache_initialize(struct raspi4b_v3d_cache_s *session);
int raspi4b_v3d_cache_start(struct raspi4b_v3d_cache_s *session);
int raspi4b_v3d_cache_invalidate(struct raspi4b_v3d_cache_s *session);
int raspi4b_v3d_cache_clean(struct raspi4b_v3d_cache_s *session);
int raspi4b_v3d_cache_close(struct raspi4b_v3d_cache_s *session);
int raspi4b_v3d_cache_recover_close(struct raspi4b_v3d_cache_s *session);
