/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_irq_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

struct raspi4b_gpio_irq_resources_s
{
  uintptr_t base;
  size_t declared_size;
  size_t access_size;
  unsigned int irq[2]; /* Normalized GICv2 software IDs 145 and 146. */
  unsigned int flags[2]; /* Raw DTB binding flags; both must be level-high 4. */
  int node;
};

/* Validate the active Pi 4B GPIO interrupt-controller/provider from a runtime
 * DTB.  Require the unique /soc/gpio@7e200000 brcm,bcm2711-gpio node, its
 * complete GPIO window policy, empty interrupt-controller, #interrupt-cells
 * of two, and exactly the two level-high SPIs 113/114 normalized by the
 * common helper to GIC IRQ145/146.  Outputs change only on success.  This is
 * pure validation: it does not write MMIO, install handlers, enable GIC lines,
 * acquire pins or modify the blob. */
int raspi4b_gpio_irq_resources(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_gpio_irq_resources_s *resources);
