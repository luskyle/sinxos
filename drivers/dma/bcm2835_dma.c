/****************************************************************************
 * drivers/dma/bcm2835_dma.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register and control-block definitions cross-checked against Linux v6.12
 * drivers/dma/bcm2835-dma.c (GPL-2.0+). This independent Apache-2.0
 * implementation provides bounded polled memory-to-memory transfers.
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/cache.h"
#include "sinxos/string.h"

#include "bcm2835_dma.h"

#define DMA_CS          0x00u
#define DMA_ADDR        0x04u
#define DMA_DEBUG       0x20u

#define DMA_CS_ACTIVE        (1u << 0)
#define DMA_CS_INT           (1u << 2)
#define DMA_CS_WAIT_WRITES   (1u << 6)
#define DMA_CS_ERR           (1u << 8)
#define DMA_CS_RESET         (1u << 31)

#define DMA_TI_INT_EN        (1u << 0)
#define DMA_TI_WAIT_RESP     (1u << 3)
#define DMA_TI_D_INC         (1u << 4)
#define DMA_TI_S_INC         (1u << 8)
#define DMA_TI_D_DREQ        (1u << 6)
#define DMA_TI_PER_MAP_SHIFT 16u
#define DMA_TI_PER_MAP_MASK  31u
#define DMA_DEBUG_LITE       (1u << 28)

#define DMA_FULL_MAX_LENGTH  0x3fffffffu
#define DMA_LITE_MAX_LENGTH  0x0000fffcu
#define DMA_POLL_US          10u
#define DMA_RESET_TIMEOUT_US 10000u

static int dma_check(const struct bcm2835_dma_channel_s *channel)
{
  if (channel == NULL || !channel->initialized || channel->base == 0 ||
      (channel->base & 3u) != 0 ||
      channel->base > UINTPTR_MAX - DMA_DEBUG)
    {
      return -EINVAL;
    }

  return 0;
}

int bcm2835_dma_channel_initialize(struct bcm2835_dma_channel_s *channel,
                                    uintptr_t controller_base,
                                    size_t controller_size,
                                    unsigned int channel_id,
                                    bool second_controller)
{
  uintptr_t base;
  size_t offset;
  uint32_t debug;

  if (channel == NULL || controller_base == 0 ||
      (controller_base & 3u) != 0 ||
      controller_base > UINTPTR_MAX - DMA_DEBUG ||
      controller_size < DMA_DEBUG + sizeof(uint32_t))
    {
      return -EINVAL;
    }

  if (second_controller)
    {
      if (channel_id < 11u || channel_id > 14u)
        {
          return -EINVAL;
        }

      offset = (size_t)(channel_id - 11u) * 0x100u;
    }
  else
    {
      if (channel_id > 10u)
        {
          return -EINVAL;
        }

      offset = (size_t)channel_id * 0x100u;
    }

  if (offset > controller_size - (DMA_DEBUG + sizeof(uint32_t)))
    {
    return -ERANGE;
    }

  base = controller_base + offset;
  debug = getreg32(base + DMA_DEBUG);
  if (debug == UINT32_MAX)
    {
      return -EIO;
    }

  channel->base = base;
  channel->channel = channel_id;
  channel->lite = (debug & DMA_DEBUG_LITE) != 0;
  channel->last_debug = debug;
  channel->last_cs = 0;
  channel->last_addr = 0;
  channel->initialized = true;
  return 0;
}

int bcm2835_dma_channel_is_idle(const struct bcm2835_dma_channel_s *channel,
                                bool *idle)
{
  uint32_t control;
  uint32_t address;
  int ret;

  if (idle == NULL)
    {
      return -EINVAL;
    }

  ret = dma_check(channel);
  if (ret < 0)
    {
      return ret;
    }

  control = getreg32(channel->base + DMA_CS);
  address = getreg32(channel->base + DMA_ADDR);
  if (control == UINT32_MAX || address == UINT32_MAX)
    {
      return -EIO;
    }

  *idle = address == 0;
  return 0;
}

int bcm2835_dma_channel_reset(struct bcm2835_dma_channel_s *channel)
{
  unsigned int elapsed;
  uint32_t control;
  int ret;

  ret = dma_check(channel);
  if (ret < 0)
    {
      return ret;
    }

  putreg32(0, channel->base + DMA_CS);
  for (elapsed = 0; elapsed < DMA_RESET_TIMEOUT_US;
       elapsed += DMA_POLL_US)
    {
      control = getreg32(channel->base + DMA_CS);
      if (control == UINT32_MAX)
        {
          return -EIO;
        }

      if ((control & DMA_CS_WAIT_WRITES) == 0)
        {
          break;
        }

      up_udelay(DMA_POLL_US);
    }

  if (elapsed >= DMA_RESET_TIMEOUT_US)
    {
      return -ETIMEDOUT;
    }

  putreg32(DMA_CS_RESET, channel->base + DMA_CS);
  ARM64_DSB();
  for (elapsed = 0; elapsed < DMA_RESET_TIMEOUT_US;
       elapsed += DMA_POLL_US)
    {
      control = getreg32(channel->base + DMA_CS);
      if (control == UINT32_MAX)
        {
          return -EIO;
        }

      if ((control & DMA_CS_RESET) == 0)
        {
          break;
        }

      up_udelay(DMA_POLL_US);
    }

  if (elapsed >= DMA_RESET_TIMEOUT_US)
    {
      return -ETIMEDOUT;
    }

  putreg32(0, channel->base + DMA_CS);
  putreg32(0, channel->base + DMA_ADDR);
  ARM64_DSB();
  return 0;
}

static bool dma_ranges_overlap(uint64_t first, uint64_t first_length,
                               uint64_t second, uint64_t second_length)
{
  return first < second + second_length &&
         second < first + first_length;
}

int bcm2835_dma_memcpy(struct bcm2835_dma_channel_s *channel,
                       void *destination, uint32_t destination_dma,
                       const void *source, uint32_t source_dma,
                       size_t length,
                       struct bcm2835_dma_cb_s *control_block,
                       uint32_t control_block_dma,
                       unsigned int timeout_us)
{
  uint32_t control;
  uint32_t address;
  unsigned int elapsed;
  size_t max_length;
  bool idle;
  int reset_ret;
  int ret;

  ret = dma_check(channel);
  if (ret < 0)
    {
      return ret;
    }

  if (destination == NULL || source == NULL || control_block == NULL ||
      destination_dma == 0 || source_dma == 0 || control_block_dma == 0 ||
      length == 0 || timeout_us == 0 ||
      ((uintptr_t)control_block & 31u) != 0 ||
      (control_block_dma & 31u) != 0)
    {
      return -EINVAL;
    }

  max_length = channel->lite ? DMA_LITE_MAX_LENGTH : DMA_FULL_MAX_LENGTH;
  if (length > max_length ||
      (uint64_t)source_dma + length - 1 > UINT32_MAX ||
      (uint64_t)destination_dma + length - 1 > UINT32_MAX ||
      (uint64_t)control_block_dma + sizeof(*control_block) - 1 >
        UINT32_MAX)
    {
      return -EINVAL;
    }

  if (dma_ranges_overlap(source_dma, length,
                         control_block_dma, sizeof(*control_block)) ||
      dma_ranges_overlap(destination_dma, length,
                         control_block_dma, sizeof(*control_block)) ||
      dma_ranges_overlap(source_dma, length, destination_dma, length))
    {
    return -EINVAL;
    }

  ret = bcm2835_dma_channel_is_idle(channel, &idle);
  if (ret < 0)
    {
      return ret;
    }

  if (!idle)
    {
      return -EBUSY;
    }

  memset(control_block, 0, sizeof(*control_block));
  control_block->info = DMA_TI_INT_EN | DMA_TI_WAIT_RESP |
                        DMA_TI_D_INC | DMA_TI_S_INC;
  control_block->source = source_dma;
  control_block->destination = destination_dma;
  control_block->length = (uint32_t)length;

  up_flush_dcache((uintptr_t)source, (uintptr_t)source + length);
  up_flush_dcache((uintptr_t)destination, (uintptr_t)destination + length);
  up_flush_dcache((uintptr_t)control_block,
                  (uintptr_t)control_block + sizeof(*control_block));

  putreg32(control_block_dma, channel->base + DMA_ADDR);
  ARM64_DSB();
  putreg32(DMA_CS_ACTIVE, channel->base + DMA_CS);

  ret = -ETIMEDOUT;
  for (elapsed = 0; elapsed < timeout_us; elapsed += DMA_POLL_US)
    {
      control = getreg32(channel->base + DMA_CS);
      address = getreg32(channel->base + DMA_ADDR);
      channel->last_cs = control;
      channel->last_addr = address;
      if (control == UINT32_MAX || address == UINT32_MAX)
        {
          ret = -EIO;
          break;
        }

      if ((control & DMA_CS_ERR) != 0)
        {
          ret = -EIO;
          break;
        }

      if ((control & DMA_CS_INT) != 0 && address == 0)
        {
          putreg32(DMA_CS_INT | DMA_CS_ACTIVE, channel->base + DMA_CS);
          up_invalidate_dcache((uintptr_t)destination,
                               (uintptr_t)destination + length);
          return 0;
        }

      up_udelay(DMA_POLL_US);
    }

  reset_ret = bcm2835_dma_channel_reset(channel);
  if (reset_ret < 0 && ret == 0)
    {
      ret = reset_ret;
    }

  return ret;
}


int bcm2835_dma_mem_to_peripheral(struct bcm2835_dma_channel_s *channel,
                                  const void *source, uint32_t source_dma,
                                  uint32_t peripheral_dma, size_t length,
                                  unsigned int dreq,
                                  struct bcm2835_dma_cb_s *control_block,
                                  uint32_t control_block_dma,
                                  unsigned int timeout_us)
{
  uint32_t control;
  uint32_t address;
  unsigned int elapsed;
  size_t max_length;
  bool idle;
  int reset_ret;
  int ret;

  ret = dma_check(channel);
  if (ret < 0)
    {
      return ret;
    }
  if (source == NULL || control_block == NULL || source_dma == 0 ||
      peripheral_dma == 0 || control_block_dma == 0 || length == 0 ||
      (length & 3u) != 0u || dreq > DMA_TI_PER_MAP_MASK ||
      timeout_us == 0 || ((uintptr_t)control_block & 31u) != 0 ||
      (control_block_dma & 31u) != 0)
    {
      return -EINVAL;
    }
  max_length = channel->lite ? DMA_LITE_MAX_LENGTH : DMA_FULL_MAX_LENGTH;
  if (length > max_length ||
      (uint64_t)source_dma + length - 1 > UINT32_MAX ||
      (uint64_t)peripheral_dma + sizeof(uint32_t) - 1 > UINT32_MAX ||
      (uint64_t)control_block_dma + sizeof(*control_block) - 1 >
        UINT32_MAX)
    {
      return -EINVAL;
    }
  if (dma_ranges_overlap(source_dma, length, control_block_dma,
                         sizeof(*control_block)) ||
      dma_ranges_overlap(source_dma, length, peripheral_dma,
                         sizeof(uint32_t)))
    {
      return -EINVAL;
    }
  ret = bcm2835_dma_channel_is_idle(channel, &idle);
  if (ret < 0)
    {
      return ret;
    }
  if (!idle)
    {
      return -EBUSY;
    }
  memset(control_block, 0, sizeof(*control_block));
  control_block->info = DMA_TI_INT_EN | DMA_TI_WAIT_RESP |
                        DMA_TI_S_INC | DMA_TI_D_DREQ |
                        (dreq << DMA_TI_PER_MAP_SHIFT);
  control_block->source = source_dma;
  control_block->destination = peripheral_dma;
  control_block->length = (uint32_t)length;
  up_flush_dcache((uintptr_t)source, (uintptr_t)source + length);
  up_flush_dcache((uintptr_t)control_block,
                  (uintptr_t)control_block + sizeof(*control_block));
  putreg32(control_block_dma, channel->base + DMA_ADDR);
  ARM64_DSB();
  putreg32(DMA_CS_ACTIVE, channel->base + DMA_CS);
  ret = -ETIMEDOUT;
  for (elapsed = 0; elapsed < timeout_us; elapsed += DMA_POLL_US)
    {
      control = getreg32(channel->base + DMA_CS);
      address = getreg32(channel->base + DMA_ADDR);
      channel->last_cs = control;
      channel->last_addr = address;
      if (control == UINT32_MAX || address == UINT32_MAX)
        {
          ret = -EIO;
          break;
        }
      if ((control & DMA_CS_ERR) != 0)
        {
          ret = -EIO;
          break;
        }
      if ((control & DMA_CS_INT) != 0 && address == 0)
        {
          putreg32(DMA_CS_INT | DMA_CS_ACTIVE, channel->base + DMA_CS);
          return 0;
        }
      up_udelay(DMA_POLL_US);
    }
  reset_ret = bcm2835_dma_channel_reset(channel);
  if (reset_ret < 0 && ret == 0)
    {
      ret = reset_ret;
    }
  return ret;
}
