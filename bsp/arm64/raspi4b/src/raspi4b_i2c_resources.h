/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_resources.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

struct raspi4b_i2c_pin_s
{
  uint8_t pin;
  uint8_t function; /* BCM2711 raw FSEL encoding. */
  uint8_t pull;     /* BCM2711 raw PUP_PDN encoding, not brcm,pull. */
  bool pull_present;
};

struct raspi4b_i2c_resources_s
{
  uintptr_t base;
  size_t size;
  uintptr_t gpio_base;
  size_t gpio_size; /* DTB range only; never silently extended for pull MMIO. */
  uint32_t frequency;
  unsigned int bus;
  unsigned int irq;
  unsigned int clock_id;
  int node;
  int clock_node;
  int gpio_node;
  struct raspi4b_i2c_pin_s pins[2]; /* SDA, SCL, in that order. */
};

/* Read-only DTB resource validation for direct BSC0/1/3/4/5/6 nodes.
 * The blob must remain unchanged during the call. Outputs change only on
 * success. Disabled nodes/ancestors are rejected; nothing is enabled.
 *
 * Checks numeric /soc MMIO and direct sibling overlaps, GIC IRQ, CPRMAN VPU
 * clock binding, legal pin pairs, enabled nodes' pinctrl/GPIO declarations
 * and GPIO hogs. Inherited/unknown pin electrical settings are rejected.
 * This performs no MMIO and grants NO clock/pin/controller ownership.
 * The caller still needs resident resource leases, a continuously guaranteed
 * fixed parent rate or upper bound, and verified wiring/electrical/firmware
 * ownership before any transfer.
 * Muxed firmware/camera buses and HDMI DDC need their own board integration.
 */
int raspi4b_i2c_resources(const void *fdt, unsigned int fdt_size,
                           unsigned int bus,
                           struct raspi4b_i2c_resources_s *resources);
