/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_window.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

struct raspi4b_gpio_window_s
{
  uintptr_t base;
  size_t declared_size;
  size_t access_size;
  bool bcm2711_pull_tail;
  bool gpiomem_alias;
};

/* Pure resource policy, no MMIO or DTB mutation; output changes only on
 * success. Require a Pi 4B / BCM2711, unique GPIO provider, enabled, and the
 * complete physical span inside one unambiguous numeric /soc range and
 * the BSP's device mapping. Reject unknown direct sibling overlaps.
 *
 * An exact legacy reg size of 0xb4 may use the BCM2711 register layout
 * through 0xf4; preserve the declared length and explicitly report this
 * policy. Other short sizes are rejected. The known gpiomem page alias is
 * metadata for the same GPIO block, not a second GPIO controller; SinxOS
 * does not register a gpiomem driver. All GPIO clients must share the BSP
 * GPIO object. This description grants no pin ownership or write access.
 */
int raspi4b_gpio_window(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_gpio_window_s *window);
