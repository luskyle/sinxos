/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_flip_board.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/kmalloc.h"

#include "raspi4b_framebuffer_resources.h"
#include "raspi4b_hdmi_flip.h"

static void *board_allocate(void *context, size_t alignment, size_t size)
{
  (void)context;
  return kmm_memalign(alignment, size);
}

static void board_free(void *context, void *memory)
{
  (void)context;
  kmm_free(memory);
}

static uint32_t board_dma_address(void *context, const void *memory,
                                  size_t size)
{
  uintptr_t physical = (uintptr_t)memory;
  uint64_t dma;
  uint64_t end;

  (void)context;
  if (memory == NULL || size == 0u || physical > UINTPTR_MAX - size ||
      physical < CONFIG_RAM_START || physical >= CONFIG_RAM_END ||
      size > CONFIG_RAM_END - physical)
    {
      return 0u;
    }
  dma = (uint64_t)RASPI4B_FRAMEBUFFER_DMA_BASE + physical;
  end = dma + size;
  if (end > UINT64_C(0x100000000))
    {
      return 0u;
    }
  return (uint32_t)dma;
}

static void board_flush(void *context, uintptr_t start, size_t length)
{
  (void)context;
  if (length != 0u && start <= UINTPTR_MAX - length)
    {
      up_clean_dcache(start, start + length);
    }
}

const struct raspi4b_hdmi_flip_ops_s g_raspi4b_hdmi_flip_ops =
{
  board_allocate,
  board_free,
  board_dma_address,
  board_flush,
  NULL
};
