/****************************************************************************
 * drivers/gpu/bcm2711_v3d_queue.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "bcm2711_v3d_irq.h"
#include "bcm2711_v3d_mmu.h"

#define BCM2711_V3D_QUEUE_MAX_LIST_BYTES UINT32_C(16 * 1024 * 1024)
#define BCM2711_V3D_CLE_READAHEAD_BYTES  256u
#define BCM2711_V3D_TFU_MAX_DIM          16384u
#define BCM2711_V3D_TFU_COEF0_USECOEF    (UINT32_C(1) << 31)
#define BCM2711_V3D_CSD_MAX_WG_COUNT     65535u
#define BCM2711_V3D_CSD_MAX_WG_SIZE      256u
#define BCM2711_V3D_CSD_SHADER_MASK      UINT32_C(0xfffffff8)

enum bcm2711_v3d_queue_kind_e
{
  BCM2711_V3D_QUEUE_BIN = 0,
  BCM2711_V3D_QUEUE_RENDER = 1,
  BCM2711_V3D_QUEUE_TFU = 2,
  BCM2711_V3D_QUEUE_CSD = 3
};

struct bcm2711_v3d_queue_ops_s
{
  int (*write32)(void *context, uintptr_t address, uint32_t value);
  void (*delay_us)(void *context, unsigned int microseconds);
  int (*invalidate_caches)(void *context);
  int (*clean_caches)(void *context);
};

struct bcm2711_v3d_tfu_submit_s
{
  uint32_t icfg;
  uint32_t iia;
  uint32_t iia_bytes;
  uint32_t iis;
  uint32_t ica;
  uint32_t ica_bytes;
  uint32_t iua;
  uint32_t iua_bytes;
  uint32_t ioa;
  uint32_t ioa_bytes;
  uint32_t ios;
  uint32_t coef[4];
};

struct bcm2711_v3d_csd_submit_s
{
  uint32_t cfg[7];
  uint32_t shader_bytes;
  uint32_t uniforms_bytes;
};

union bcm2711_v3d_queue_args_u
{
  struct bcm2711_v3d_tfu_submit_s tfu;
  struct bcm2711_v3d_csd_submit_s csd;
};

struct bcm2711_v3d_queue_submit_s
{
  enum bcm2711_v3d_queue_kind_e kind;
  uint32_t start;
  uint32_t end;
  uint32_t qma;
  uint32_t qms;
  uint32_t qts;
  uint32_t qts_bytes;
  union bcm2711_v3d_queue_args_u args;
};

/* One-job-at-a-time BIN/RENDER/TFU/CSD queue. The caller owns all encoding
 * and buffers; this layer validates mapped GPU virtual ranges, requires an
 * active MMU and IRQ controller with no unconsumed events, invalidates owned
 * GPU caches, requires the CLE 256-byte readahead tail to be mapped for BIN
 * and RENDER, validates TFU input/output or CSD shader/uniform ranges. CSD
 * CFG5 uses its high 29 bits as an 8-byte-aligned address and low 3 bits as
 * propagate-NaN/single-segment/threading flags. It writes
 * the public engine registers, and waits for completion through the owned
 * IRQ observation set. CSD completion drains the L2T/write-combiner cache.
 * A timeout or unexpected GMP/MMU/OOM event
 * latches FAULT and retains busy because the GPU may still be executing.
 * Hardware-register write failures are conservative for the same reason.
 * After an externally verified V3D reset, acknowledge_reset clears that
 * state. */
struct bcm2711_v3d_queue_s
{
  struct bcm2711_v3d_queue_s *identity;
  const struct bcm2711_v3d_queue_ops_s *ops;
  void *context;
  uintptr_t core_base;
  struct bcm2711_v3d_mmu_s *mmu;
  struct bcm2711_v3d_irq_s *irq;
  uint32_t start;
  uint32_t end;
  uint32_t completion_mask;
  uint32_t completion_observed;
  uint32_t completion_hub_mask;
  uint32_t completion_hub_observed;
  uint64_t submitted;
  uint64_t completed;
  uint64_t timeouts;
  int last_error;
  enum bcm2711_v3d_queue_kind_e active_kind;
  bool ready;
  bool busy;
  bool fault;
};

int bcm2711_v3d_queue_initialize(
  struct bcm2711_v3d_queue_s *session,
  const struct bcm2711_v3d_queue_ops_s *ops, void *context,
  uintptr_t core_base, struct bcm2711_v3d_mmu_s *mmu,
  struct bcm2711_v3d_irq_s *irq);
int bcm2711_v3d_queue_submit(struct bcm2711_v3d_queue_s *session,
                             const struct bcm2711_v3d_queue_submit_s *submit);
int bcm2711_v3d_queue_wait(struct bcm2711_v3d_queue_s *session,
                           unsigned int timeout_us);

/* Explicit owner action after a verified V3D reset/reinitialization. It does
 * not write hardware or restart MMU/IRQ and must not be called while a normal
 * job is still being waited without a reset. */
int bcm2711_v3d_queue_acknowledge_reset(struct bcm2711_v3d_queue_s *session);
int bcm2711_v3d_queue_close(struct bcm2711_v3d_queue_s *session);
int bcm2711_v3d_queue_recover_close(struct bcm2711_v3d_queue_s *session);
