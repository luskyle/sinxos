/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

#define RASPI4B_V3D_HUB_ADDRESS   UINT32_C(0xfec00000)
#define RASPI4B_V3D_CORE0_ADDRESS UINT32_C(0xfec04000)
#define RASPI4B_V3D_WINDOW_SIZE   UINT32_C(0x00004000)
#define RASPI4B_V3D_IRQ           106u
#define RASPI4B_V3D_CLOCK_ID      5u
#define RASPI4B_V3D_POWER_DOMAIN  1u
#define RASPI4B_V3D_RESET_ID      0u

struct raspi4b_v3d_resources_s
{
  int node;
  uintptr_t hub_base;
  uintptr_t core_base;
  uint32_t hub_size;
  uint32_t core_size;
  unsigned int irq;
  unsigned int clock_id;
  unsigned int power_domain;
  unsigned int reset_id;
};

/* The stock Pi DTB leaves /v3dbus/v3d@7ec04000 disabled, yielding ENODEV.
 * An explicit overlay is required. Validation accepts only the exact hub and
 * core0 windows, GIC SPI input74 (IRQ106 level-high), V3D clock5, PM power
 * domain1 and reset0. It performs no MMIO or firmware access. */
int raspi4b_v3d_resources_discover(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_v3d_resources_s *resources);
