/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_vec_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_VEC_CPU_BASE      UINT32_C(0xfec13000)
#define RASPI4B_VEC_WINDOW_SIZE   UINT32_C(0x1000)
#define RASPI4B_VEC_IRQ           155u
#define RASPI4B_VEC_CLOCK_ID      15u
#define RASPI4B_VEC_POWER_DOMAIN  7u
#define RASPI4B_VEC_CLOCK_HZ      UINT32_C(108000000)

struct raspi4b_vec_resources_s
{
  bool present;
  bool active;
  int node;
  uintptr_t base;
  size_t size;
  unsigned int irq;
  uint32_t clock_id;
  unsigned int power_domain;
};

/* Read the current Pi 4B DTB and validate the single /soc/vec@7ec13000 node.
 * Disabled nodes are reported as present but inactive without validating
 * their resources. An active node must have the exact translated
 * 0xfec13000/0x1000 window, GIC SPI 123 high-level interrupt, firmware clock
 * 15 and power domain 7 from the exact /soc/power provider. No MMIO, clock,
 * power or IRQ operation is performed and output is published atomically. */
int raspi4b_vec_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_vec_resources_s *resources);
