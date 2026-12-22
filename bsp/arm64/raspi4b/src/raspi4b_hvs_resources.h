/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hvs_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_HVS_CORE_CLOCK 4u

struct raspi4b_hvs_resources_s
{
  bool present;
  bool active;
  int node;
  uintptr_t base;
  size_t size;
  unsigned int irq;
  uint32_t core_clock;
};

/* Read the current Pi 4B DTB and validate the single /soc/hvs@7e400000 node.
 * Disabled nodes are reported as present but inactive without validating or
 * enabling their resources. An active node must have the exact translated
 * 0xfe400000/0x8000 window, GIC SPI 97 high-level interrupt, and one firmware
 * core-clock id 4. Power-domain ownership is deliberately rejected until a
 * provider owns that state. This parser performs no MMIO, clock or IRQ op and
 * publishes output only after the complete node passes. */
int raspi4b_hvs_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_hvs_resources_s *resources);
