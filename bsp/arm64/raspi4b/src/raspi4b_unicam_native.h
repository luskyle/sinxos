/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_unicam_native.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2835_unicam.h"
#include "raspi4b_csi_dsi_resources.h"

struct raspi4b_unicam_native_s
{
  struct raspi4b_unicam_native_s *identity;
  uintptr_t base;
  size_t size;
  uintptr_t control_base;
  size_t control_size;
  unsigned int maximum_lanes;
  bool ready;
};

/* Bind one active, already validated CSI0/CSI1 resource description to
 * allowlisted direct Pi 4B register access. Initialization performs no MMIO,
 * cache operation or clock/power transition. */
int raspi4b_unicam_native_initialize(
  struct raspi4b_unicam_native_s *native,
  const struct raspi4b_csi_dsi_resources_s *resources, unsigned int index);

const struct bcm2835_unicam_ops_s *raspi4b_unicam_native_core_ops(void);
int raspi4b_unicam_native_before_dma(void *context, uintptr_t cpu,
                                     uint32_t dma, size_t size);
int raspi4b_unicam_native_after_dma(void *context, uintptr_t cpu,
                                    uint32_t dma, size_t size);
