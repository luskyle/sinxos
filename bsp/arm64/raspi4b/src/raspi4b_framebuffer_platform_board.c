/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_framebuffer_platform_board.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/libs/fdt.h"

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "raspi4b_framebuffer_platform.h"

extern uint8_t g_idle_topstack[];

int raspi4b_framebuffer_provider_initialize_board(
  struct raspi4b_framebuffer_provider_s *platform)
{
  struct raspi4b_framebuffer_platform_config_s config =
  {
    .fdt = fdt_get(),
    .fdt_size = fdt_get_size(),
    .mailbox_buffer = bcm2835_mailbox_buffer_address(),
    .heap_start = (uintptr_t)g_idle_topstack,
    .ram_start = CONFIG_RAM_START,
    .ram_end = CONFIG_RAM_END
  };

  return raspi4b_framebuffer_provider_initialize(platform, &config);
}
