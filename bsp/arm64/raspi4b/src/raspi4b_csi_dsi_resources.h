/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_csi_dsi_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_VIDEO_MAX_LANES 4u

struct raspi4b_dsi_resources_s
{
  bool present;
  bool active;
  int node;
  int endpoint;
  int remote_endpoint;
  uintptr_t base;
  size_t size;
  unsigned int irq;
  uint32_t phy_clock;
  uint32_t escape_clock;
  uint32_t pixel_clock;
  uint8_t power_domain;
  uint8_t data_lanes[RASPI4B_VIDEO_MAX_LANES];
  unsigned int lane_count;
  bool clock_noncontinuous;
};

struct raspi4b_csi_resources_s
{
  bool present;
  bool active;
  int node;
  int endpoint;
  int remote_endpoint;
  uintptr_t base;
  size_t size;
  uintptr_t control_base;
  size_t control_size;
  unsigned int irq;
  uint32_t lp_clock;
  uint32_t vpu_clock;
  uint8_t power_domain;
  uint8_t data_lanes[RASPI4B_VIDEO_MAX_LANES];
  unsigned int lane_count;
  bool clock_noncontinuous;
};

struct raspi4b_csi_dsi_resources_s
{
  struct raspi4b_csi_resources_s csi[2];
  struct raspi4b_dsi_resources_s dsi[2];
  unsigned int active_count;
};

/* Read the current runtime DTB and validate every enabled UNICAM CSI0/CSI1 or
 * DSI0/DSI1 node and its one-hop display/camera endpoint graph. Disabled nodes
 * are reported as present but never selectively validated or enabled. The
 * parser performs no MMIO, clock, power, GPIO or interrupt acquisition and
 * publishes output only after every active node passes. */
int raspi4b_csi_dsi_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_csi_dsi_resources_s *resources);
