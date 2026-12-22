/****************************************************************************
 * drivers/gpu/bcm2711_vec.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

enum bcm2711_vec_mode_e
{
  BCM2711_VEC_NTSC = 0,
  BCM2711_VEC_NTSC_443,
  BCM2711_VEC_NTSC_J,
  BCM2711_VEC_PAL,
  BCM2711_VEC_PAL_60,
  BCM2711_VEC_PAL_M,
  BCM2711_VEC_PAL_N,
  BCM2711_VEC_SECAM
};

struct bcm2711_vec_timing_s
{
  uint32_t hdisplay;
  uint32_t hsync_start;
  uint32_t hsync_end;
  uint32_t htotal;
  uint32_t vdisplay;
  uint32_t vsync_start;
  uint32_t vsync_end;
  uint32_t vtotal;
  bool interlaced;
};

struct bcm2711_vec_ops_s
{
  int (*read32)(void *context, uintptr_t base, uint32_t offset,
                uint32_t *value);
  int (*write32)(void *context, uintptr_t base, uint32_t offset,
                 uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_vec_status_s
{
  enum bcm2711_vec_mode_e mode;
  uint32_t htotal;
  uint32_t vtotal;
  int last_error;
  bool configured;
  bool interlaced;
  bool ready;
  bool active;
  bool fault;
};

struct bcm2711_vec_s
{
  struct bcm2711_vec_s *identity;
  struct bcm2711_vec_ops_s ops;
  struct bcm2711_vec_timing_s timing;
  enum bcm2711_vec_mode_e mode;
  uintptr_t base;
  uint32_t saved_wse_control;
  uint32_t saved_schph;
  uint32_t saved_clmp0_start;
  uint32_t saved_clmp0_end;
  uint32_t saved_freq3_2;
  uint32_t saved_freq1_0;
  uint32_t saved_config0;
  uint32_t saved_config1;
  uint32_t saved_config2;
  uint32_t saved_config3;
  uint32_t saved_mask0;
  uint32_t saved_dac_config;
  uint32_t saved_dac_misc;
  uint32_t saved_cfg;
  int last_error;
  bool ready;
  bool configured;
  bool active;
  bool fault;
};

/* Bind the injected BCM2711 VEC register window. Initialization performs no
 * MMIO. Clock 15 and power domain 7 remain caller-owned. */
int bcm2711_vec_initialize(struct bcm2711_vec_s *vec,
                           const struct bcm2711_vec_ops_s *ops,
                           uintptr_t base);

/* Validate the upstream TV-mode/htotal pair and 858/864-line constraints. */
int bcm2711_vec_validate_timing(
  enum bcm2711_vec_mode_e mode,
  const struct bcm2711_vec_timing_s *timing);

/* Snapshot all modified registers, issue WSE/soft reset commands, program
 * the selected BCM2711 composite mode, DAC and optional subdivision words,
 * then write VEC_CFG.VEC_EN last. Persistent writes are read back. */
int bcm2711_vec_start(struct bcm2711_vec_s *vec,
                      enum bcm2711_vec_mode_e mode,
                      const struct bcm2711_vec_timing_s *timing);

/* Healthy stop writes CFG=0, powers down the DAC, verifies both and restores
 * the captured persistent register state. */
int bcm2711_vec_stop(struct bcm2711_vec_s *vec);
int bcm2711_vec_recover_close(struct bcm2711_vec_s *vec);
int bcm2711_vec_uninitialize(struct bcm2711_vec_s *vec);
int bcm2711_vec_get_status(const struct bcm2711_vec_s *vec,
                           struct bcm2711_vec_status_s *status);
