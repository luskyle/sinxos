/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpu/bcm2711_hdmi_audio_dma.h"

#define BCM_DMA_BASE 0x100000u
#define BCM_DMA_SIZE 0x1000u

static uint32_t g_regs[BCM_DMA_SIZE / 4u];
static unsigned int g_delays;
static unsigned int g_cs_reads;

static uint32_t *reg_at(uint32_t offset)
{
  assert(offset < BCM_DMA_SIZE);
  return &g_regs[offset / 4u];
}

uint32_t getreg32(unsigned long address)
{
  uint32_t offset = (uint32_t)address - BCM_DMA_BASE;
  assert(address >= BCM_DMA_BASE && offset < BCM_DMA_SIZE);
  if (offset == 0x20u)
    {
      return 0x04000000u;
    }
  if (offset == 0x00u && g_regs[0] == 1u)
    {
      g_cs_reads++;
      if (g_cs_reads >= 2u)
        {
          g_regs[0] = 0x0eu;
          g_regs[0x04u / 4u] = 0u;
        }
    }
  return *reg_at(offset);
}

void putreg32(uint32_t value, unsigned long address)
{
  uint32_t offset = (uint32_t)address - BCM_DMA_BASE;
  assert(address >= BCM_DMA_BASE && offset < BCM_DMA_SIZE);
  *reg_at(offset) = value;
  if (offset == 0u && (value & (UINT32_C(1) << 31)) != 0u)
    {
      *reg_at(0u) = 0u;
    }
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 10u);
  g_delays++;
}

void up_mdelay(unsigned int microseconds)
{
  (void)microseconds;
}

void up_flush_dcache(uintptr_t start, uintptr_t end)
{
  assert(end > start);
}

void up_invalidate_dcache(uintptr_t start, uintptr_t end)
{
  assert(end > start);
}

int main(void)
{
  struct bcm2835_dma_channel_s channel;
  struct bcm2711_hdmi_audio_dma_context_s dma;
  struct bcm2835_dma_cb_s cb __attribute__((aligned(32)));
  uint8_t source[64] __attribute__((aligned(64)));

  memset(&channel, 0, sizeof(channel));
  memset(&dma, 0, sizeof(dma));
  memset(&cb, 0, sizeof(cb));
  memset(g_regs, 0, sizeof(g_regs));
  assert(bcm2835_dma_channel_initialize(&channel, BCM_DMA_BASE,
                                        BCM_DMA_SIZE, 0u, false) == 0);
  assert(bcm2711_hdmi_audio_dma_initialize(NULL, &channel, &cb,
                                           UINT32_C(0xc0000300), 0u) ==
         -EINVAL);
  assert(bcm2711_hdmi_audio_dma_initialize(&dma, NULL, &cb,
                                           UINT32_C(0xc0000300), 0u) ==
         -EINVAL);
  assert(bcm2711_hdmi_audio_dma_initialize(&dma, &channel, NULL,
                                           UINT32_C(0xc0000300), 0u) ==
         -EINVAL);
  assert(bcm2711_hdmi_audio_dma_initialize(&dma, &channel, &cb, 0u, 0u) ==
         -EINVAL);
  assert(bcm2711_hdmi_audio_dma_initialize(&dma, &channel, &cb,
                                           UINT32_C(0xc0000300), 2u) ==
         -EINVAL);
  assert(bcm2711_hdmi_audio_dma_initialize(&dma, &channel, &cb,
                                           UINT32_C(0xc0000300), 0u) == 0);
  assert(dma.dreq == BCM2711_HDMI_AUDIO_DMA_DREQ_HDMI0);
  assert(bcm2711_hdmi_audio_dma_submit(NULL, source, UINT32_C(0xc0000200),
                                      UINT32_C(0xfef0071c), 64u, 100u) ==
         -EINVAL);
  assert(bcm2711_hdmi_audio_dma_submit(&dma, NULL, UINT32_C(0xc0000200),
                                       UINT32_C(0xfef0071c), 64u, 100u) ==
         -EINVAL);
  assert(bcm2711_hdmi_audio_dma_submit(&dma, source, 0u,
                                       UINT32_C(0xfef0071c), 64u, 100u) ==
         -EINVAL);
  assert(bcm2711_hdmi_audio_dma_submit(&dma, source, UINT32_C(0xc0000200),
                                       UINT32_C(0xfef0071c), 63u, 100u) ==
         -EINVAL);
  assert(bcm2711_hdmi_audio_dma_submit(&dma, source, UINT32_C(0xc0000200),
                                       UINT32_C(0xfef0071c), 64u, 0u) ==
         -EINVAL);
  g_regs[0] = 0u;
  g_regs[0x04u / 4u] = 0u;
  g_cs_reads = 0u;
  assert(bcm2711_hdmi_audio_dma_submit(&dma, source, UINT32_C(0xc0000200),
                                       UINT32_C(0xfef0071c), 64u, 100u) == 0);
  assert((cb.info & UINT32_C(0x001f0000)) == (10u << 16u));
  assert(cb.source == UINT32_C(0xc0000200) &&
         cb.destination == UINT32_C(0xfef0071c) && cb.length == 64u);
  assert(bcm2711_hdmi_audio_dma_recover_close(&dma) == 0);
  assert(bcm2711_hdmi_audio_dma_uninitialize(&dma) == 0);

  memset(&dma, 0, sizeof(dma));
  assert(bcm2711_hdmi_audio_dma_initialize(&dma, &channel, &cb,
                                           UINT32_C(0xc0000300), 1u) == 0);
  assert(dma.dreq == BCM2711_HDMI_AUDIO_DMA_DREQ_HDMI1);
  assert(bcm2711_hdmi_audio_dma_uninitialize(&dma) == 0);

  puts("BCM2711 HDMI audio DMA session tests passed.");
  return 0;
}
