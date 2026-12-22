/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pixelvalve_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_PIXELVALVE_COUNT 5u

enum raspi4b_pixelvalve_port_e
{
  RASPI4B_PIXELVALVE_PORT0 = 0,
  RASPI4B_PIXELVALVE_PORT1,
  RASPI4B_PIXELVALVE_PORT2,
  RASPI4B_PIXELVALVE_PORT3,
  RASPI4B_PIXELVALVE_PORT4
};

struct raspi4b_pixelvalve_resource_s
{
  bool present;
  bool active;
  int node;
  uintptr_t base;
  size_t size;
  unsigned int irq;
  uint8_t hvs_output;
  uint8_t hvs_channels;
  uint16_t fifo_depth;
  uint8_t pixels_per_clock;
};

struct raspi4b_pixelvalve_resources_s
{
  struct raspi4b_pixelvalve_resource_s port[RASPI4B_PIXELVALVE_COUNT];
  unsigned int active_count;
};

/* Validate the five Pi 4B PixelValve nodes. Disabled nodes are reported and
 * left untouched. Active nodes require their exact translated register
 * window, GIC high-level interrupt and absence of clock/reset/power ownership
 * properties. Static HVS output/channel, FIFO and pixels-per-clock parameters
 * come from the pinned Linux v6.6 vc4_crtc.c tables. No MMIO or boot action is
 * performed. */
int raspi4b_pixelvalve_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_pixelvalve_resources_s *resources);
