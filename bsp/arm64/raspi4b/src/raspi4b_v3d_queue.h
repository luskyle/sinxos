/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_queue.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_v3d_queue.h"
#include "raspi4b_v3d_cache.h"
#include "raspi4b_v3d_irq.h"
#include "raspi4b_v3d_mmu.h"

struct raspi4b_v3d_queue_s
{
  struct bcm2711_v3d_queue_s queue;
  struct raspi4b_v3d_cache_s *cache;
};

struct raspi4b_v3d_queue_test_result_s
{
  uint32_t start;
  uint32_t end;
  uint32_t completion_observed;
  uint64_t submitted;
  uint64_t completed;
  uint64_t timeouts;
  uint64_t irq_dispatches;
  uint64_t cache_invalidations;
  uint64_t cache_cleans;
  uint32_t tfu_words;
  bool tfu_verified;
  bool csd_verified;
  bool restored;
  int recovery_error;
};

int raspi4b_v3d_queue_initialize(struct raspi4b_v3d_queue_s *session,
                                 struct raspi4b_v3d_mmu_s *mmu,
                                 struct raspi4b_v3d_irq_s *irq,
                                 struct raspi4b_v3d_cache_s *cache);
int raspi4b_v3d_queue_submit(
  struct raspi4b_v3d_queue_s *session,
  const struct bcm2711_v3d_queue_submit_s *submit);
int raspi4b_v3d_queue_wait(struct raspi4b_v3d_queue_s *session,
                           unsigned int timeout_us);
int raspi4b_v3d_queue_acknowledge_reset(
  struct raspi4b_v3d_queue_s *session);
int raspi4b_v3d_queue_close(struct raspi4b_v3d_queue_s *session);
int raspi4b_v3d_queue_recover_close(struct raspi4b_v3d_queue_s *session);

/* Explicit real-hardware diagnostic. Disabled stock DTB returns -ENODEV before
 * firmware, MMIO or static-buffer changes. With an enabled node, start the V3D
 * device, IRQ106 and active MMU, submit a read-only render list containing
 * three NOP packets and End of Rendering, execute a verified 4x4 TFU copy
 * and a no-op CSD QPU program with cached-write drain, then restore queue,
 * MMU, IRQ, cache and device state. A failed wait stops IRQ,
 * executes a verified V3D reset before acknowledging the queue, then uses the
 * explicit MMU/IRQ/device recovery paths. */
int raspi4b_v3d_queue_selftest(
  struct raspi4b_v3d_queue_test_result_s *result);
