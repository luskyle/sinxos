/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_native.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_dsi.h"
#include "raspi4b_csi_dsi_resources.h"

struct raspi4b_dsi_native_s
{
  struct raspi4b_dsi_native_s *identity;
  struct bcm2711_dsi_s controller;
  uintptr_t base;
  size_t size;
  unsigned int irq;
  uint32_t phy_clock;
  uint32_t escape_clock;
  uint32_t pixel_clock;
  uint8_t power_domain;
  unsigned int lanes;
  bool clock_noncontinuous;
  bool ready;
};

/* Bind one active, already validated DSI0/1 resource to allowlisted direct
 * MMIO and the generic DSI video controller. Initialization performs no MMIO,
 * interrupt, clock, power, GPIO or panel access. */
int raspi4b_dsi_native_initialize(
  struct raspi4b_dsi_native_s *native,
  const struct raspi4b_csi_dsi_resources_s *resources, unsigned int index,
  enum bcm2711_dsi_format_e format);

const struct bcm2711_dsi_ops_s *raspi4b_dsi_native_ops(void);
