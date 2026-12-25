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
  channel->controller_base = controller_base;
  channel->controller_size = controller_size;
  channel->channel = channel_id;
  channel->lite = (debug & DMA_DEBUG_LITE) != 0;
  channel->second_controller = second_controller;
  memset(&channel->event, 0, sizeof(channel->event));
  channel->irq_error = 0;
  channel->irq_count = 0;
  channel->irq_waits = 0;
  channel->last_debug = debug;
  channel->last_cs = 0;
  channel->last_addr = 0;
  channel->initialized = true;
  return 0;
}

int bcm2835_dma_channel_enable_irq(struct bcm2835_dma_channel_s *channel,
                                   const struct bcm2835_dma_event_ops_s *event)
{
  int ret = dma_check(channel);

  if (ret < 0)
    {
      return ret;
    }
  if (event == NULL || event->lock == NULL || event->unlock == NULL ||
      event->wait == NULL || event->notify == NULL || event->time_us == NULL ||
      channel->event.lock != NULL)
    {
      return -EINVAL;
    }
  channel->event = *event;
  channel->irq_error = 0;
  channel->irq_count = 0;
  channel->irq_waits = 0;
  channel->irq_pending = false;
  channel->irq_complete = false;
  return 0;
}

void bcm2835_dma_channel_disable_irq(struct bcm2835_dma_channel_s *channel)
{
  if (channel == NULL)
    {
      return;
    }
  memset(&channel->event, 0, sizeof(channel->event));
  channel->irq_error = 0;
  channel->irq_pending = false;
  channel->irq_complete = false;
}

int bcm2835_dma_channel_interrupt(struct bcm2835_dma_channel_s *channel)
{
  unsigned long flags;
  uint32_t control;
  int ret = dma_check(channel);

  if (ret < 0)
    {
      return ret;
    }
  if (channel->event.lock == NULL || channel->event.notify == NULL)
    {
      return -EINVAL;
    }
  flags = channel->event.lock(channel->event.context);
  control = getreg32(channel->base + DMA_CS);
  if (control == UINT32_MAX || (control & DMA_CS_ERR) != 0)
    {
      channel->irq_error = -EIO;
      channel->irq_pending = true;
      channel->irq_complete = false;
      channel->last_cs = control;
      ret = channel->event.notify(channel->event.context);
      channel->event.unlock(channel->event.context, flags);
      return ret < 0 ? ret : 0;
    }
  if ((control & DMA_CS_INT) == 0)
    {
      channel->event.unlock(channel->event.context, flags);
      return 0;
    }
  channel->last_cs = control;
  channel->last_addr = getreg32(channel->base + DMA_ADDR);
  putreg32(DMA_CS_INT | DMA_CS_ACTIVE, channel->base + DMA_CS);
  channel->irq_pending = true;
  channel->irq_complete = channel->last_addr == 0;
  channel->irq_count++;
  ret = channel->event.notify(channel->event.context);
  if (ret < 0)
    {
      channel->irq_error = ret;
    }
  channel->event.unlock(channel->event.context, flags);
  return ret;
}

static int dma_wait_irq_card(struct bcm2835_dma_channel_s *channel,
                             unsigned int timeout_us)
{
  uint64_t start;
  uint64_t elapsed;
  unsigned long flags;
  int wake = 0;
  int ret = 0;

  if (dma_check(channel) < 0 || channel->event.lock == NULL ||
      channel->event.unlock == NULL || channel->event.wait == NULL ||
      channel->event.notify == NULL || channel->event.time_us == NULL ||
      timeout_us == 0)
    {
      return -EINVAL;
    }
  start = channel->event.time_us(channel->event.context);
  for (;;)
    {
      flags = channel->event.lock(channel->event.context);
      elapsed = channel->event.time_us(channel->event.context) - start;
      if (channel->irq_error != 0)
        {
          ret = channel->irq_error;
        }
      else if (channel->irq_pending)
        {
          ret = channel->irq_complete ? 0 : -EIO;
        }
      else if (wake < 0)
        {
          ret = wake;
        }
      else if (elapsed >= timeout_us)
        {
          ret = -ETIMEDOUT;
        }
      else
        {
          channel->irq_waits++;
          channel->event.unlock(channel->event.context, flags);
          wake = channel->event.wait(channel->event.context,
                                     timeout_us - (unsigned int)elapsed);
          if (wake >= 0)
            {
              wake = 0;
            }
          continue;
        }
      channel->irq_pending = false;
      channel->event.unlock(channel->event.context, flags);
      break;
    }
  if (ret < 0)
    {
      int reset = bcm2835_dma_channel_reset(channel);
      if (reset < 0)
        {
          return reset;
        }
    }
  return ret;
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

static int dma_channel_reset_locked(struct bcm2835_dma_channel_s *channel)
{
  unsigned int elapsed;
  uint32_t control;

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

int bcm2835_dma_channel_reset(struct bcm2835_dma_channel_s *channel)
{
  unsigned long flags;
  int ret;

  ret = dma_check(channel);
  if (ret < 0)
    {
      return ret;
    }

  if (channel->event.lock != NULL)
    {
      if (channel->event.unlock == NULL)
        {
          return -EINVAL;
        }

      flags = channel->event.lock(channel->event.context);
      ret = dma_channel_reset_locked(channel);
      channel->event.unlock(channel->event.context, flags);
      return ret;
    }

  return dma_channel_reset_locked(channel);
}

static bool dma_ranges_overlap(uint64_t first, uint64_t first_length,
                               uint64_t second, uint64_t second_length)
{
  return first < second + second_length &&
         second < first + first_length;
}

static int dma_memcpy_prepare(struct bcm2835_dma_channel_s *channel,
                              const void *source, uint32_t source_dma,
                              size_t length,
                              struct bcm2835_dma_cb_s *control_block,
                              uint32_t control_block_dma)
{
  size_t max_length;
  bool idle;
  int ret = dma_check(channel);

  if (ret < 0)
    {
      return ret;
    }
  if (source == NULL || control_block == NULL || source_dma == 0 ||
      control_block_dma == 0 || length == 0 ||
      ((uintptr_t)control_block & 31u) != 0 ||
      (control_block_dma & 31u) != 0)
    {
      return -EINVAL;
    }
  max_length = channel->lite ? DMA_LITE_MAX_LENGTH :
                              DMA_FULL_MAX_LENGTH;
  if (length > max_length ||
      (uint64_t)source_dma + length - 1 > UINT32_MAX ||
      (uint64_t)control_block_dma + sizeof(*control_block) - 1 >
        UINT32_MAX ||
      dma_ranges_overlap(source_dma, length,
                         control_block_dma, sizeof(*control_block)))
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
  control_block->destination = 0;
  control_block->length = (uint32_t)length;
  return 0;
}

int bcm2835_dma_memcpy_start(struct bcm2835_dma_channel_s *channel,
                             void *destination, uint32_t destination_dma,
                             const void *source, uint32_t source_dma,
                             size_t length,
                             struct bcm2835_dma_cb_s *control_block,
                             uint32_t control_block_dma)
{
  int ret;
  unsigned long flags;

  if (channel == NULL || destination == NULL || source == NULL ||
      destination_dma == 0 || source_dma == 0 || control_block == NULL ||
      control_block_dma == 0 || length == 0 ||
      channel->event.lock == NULL)
    {
      return -EINVAL;
    }
  if ((uint64_t)destination_dma + length - 1 > UINT32_MAX ||
      dma_ranges_overlap(source_dma, length,
                         destination_dma, length) ||
      dma_ranges_overlap(destination_dma, length,
                         control_block_dma, sizeof(*control_block)))
    {
      return -EINVAL;
    }
  ret = dma_memcpy_prepare(channel, source, source_dma, length,
                           control_block, control_block_dma);
  if (ret < 0)
    {
      return ret;
    }
  control_block->destination = destination_dma;
  up_flush_dcache((uintptr_t)source, (uintptr_t)source + length);
  up_flush_dcache((uintptr_t)destination, (uintptr_t)destination + length);
  up_flush_dcache((uintptr_t)control_block,
                  (uintptr_t)control_block + sizeof(*control_block));

  flags = channel->event.lock(channel->event.context);
  putreg32(control_block_dma, channel->base + DMA_ADDR);
  ARM64_DSB();
  channel->irq_pending = false;
  channel->irq_complete = false;
  channel->irq_error = 0;
  putreg32(DMA_CS_ACTIVE, channel->base + DMA_CS);
  channel->event.unlock(channel->event.context, flags);
  return 0;
}

int bcm2835_dma_memcpy_wait(struct bcm2835_dma_channel_s *channel,
                            void *destination, size_t length,
                            unsigned int timeout_us)
{
  int ret;

  if (channel == NULL || destination == NULL || length == 0 ||
      channel->event.lock == NULL)
    {
      return -EINVAL;
    }
  ret = dma_wait_irq_card(channel, timeout_us);
  if (ret == 0)
    {
      up_invalidate_dcache((uintptr_t)destination,
                           (uintptr_t)destination + length);
    }
  return ret;
}

int bcm2835_dma_memcpy_sg(struct bcm2835_dma_channel_s *channel,
                          const struct bcm2835_dma_segment_s *segments,
                          unsigned int count,
                          struct bcm2835_dma_cb_s *control_blocks,
                          uint32_t first_control_block_dma,
                          unsigned int timeout_us)
{
  uint32_t control;
  uint32_t address;
  uint64_t segment_bytes;
  uint64_t control_block_bytes;
  unsigned int elapsed;
  size_t max_length;
  unsigned long flags;
  bool idle;
  int reset_ret;
  int ret;

  ret = dma_check(channel);
  if (ret < 0)
    {
      return ret;
    }

  if (segments == NULL || count == 0 || control_blocks == NULL ||
      first_control_block_dma == 0 || timeout_us == 0 ||
      ((uintptr_t)control_blocks & 31u) != 0 ||
      (first_control_block_dma & 31u) != 0)
    {
      return -EINVAL;
    }

  segment_bytes = (uint64_t)count * sizeof(*segments);
  control_block_bytes = (uint64_t)count * sizeof(*control_blocks);
  if (segment_bytes > UINTPTR_MAX || control_block_bytes > UINTPTR_MAX ||
      segment_bytes > UINT32_MAX || control_block_bytes > UINT32_MAX ||
      (uintptr_t)segments > UINTPTR_MAX - (size_t)segment_bytes ||
      (uintptr_t)control_blocks >
        UINTPTR_MAX - (size_t)control_block_bytes ||
      (uint64_t)first_control_block_dma + control_block_bytes - 1u >
        UINT32_MAX ||
      ((uintptr_t)segments < (uintptr_t)control_blocks +
        control_block_bytes &&
       (uintptr_t)control_blocks <
        (uintptr_t)segments + segment_bytes))
    {
      return -EINVAL;
    }

  max_length = channel->lite ? DMA_LITE_MAX_LENGTH : DMA_FULL_MAX_LENGTH;
  for (unsigned int i = 0; i < count; i++)
    {
      if (segments[i].source == NULL ||
          segments[i].destination == NULL || segments[i].source_dma == 0 ||
          segments[i].destination_dma == 0 || segments[i].length == 0 ||
          segments[i].length > max_length ||
          (uint64_t)segments[i].source_dma + segments[i].length - 1u >
            UINT32_MAX ||
          (uint64_t)segments[i].destination_dma + segments[i].length - 1u >
            UINT32_MAX ||
          dma_ranges_overlap(segments[i].source_dma, segments[i].length,
                             first_control_block_dma,
                             control_block_bytes) ||
          dma_ranges_overlap(segments[i].destination_dma,
                             segments[i].length, first_control_block_dma,
                             control_block_bytes) ||
          dma_ranges_overlap(segments[i].source_dma, segments[i].length,
                             segments[i].destination_dma,
                             segments[i].length))
        {
          return -EINVAL;
        }

      for (unsigned int j = 0; j < i; j++)
        {
          if (dma_ranges_overlap(segments[i].source_dma,
                                 segments[i].length,
                                 segments[j].destination_dma,
                                 segments[j].length) ||
              dma_ranges_overlap(segments[i].destination_dma,
                                 segments[i].length,
                                 segments[j].source_dma,
                                 segments[j].length) ||
              dma_ranges_overlap(segments[i].destination_dma,
                                 segments[i].length,
                                 segments[j].destination_dma,
                                 segments[j].length))
            {
              return -EINVAL;
            }
        }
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

  memset(control_blocks, 0, count * sizeof(*control_blocks));
  for (unsigned int i = 0; i < count; i++)
    {
      control_blocks[i].info = DMA_TI_WAIT_RESP |
                               DMA_TI_D_INC | DMA_TI_S_INC;
      if (i + 1u == count)
        {
          control_blocks[i].info |= DMA_TI_INT_EN;
        }
      control_blocks[i].source = segments[i].source_dma;
      control_blocks[i].destination = segments[i].destination_dma;
      control_blocks[i].length = (uint32_t)segments[i].length;
      control_blocks[i].next = i + 1u == count ? 0u :
        first_control_block_dma + (i + 1u) * sizeof(*control_blocks);
    }

  for (unsigned int i = 0; i < count; i++)
    {
      up_flush_dcache((uintptr_t)segments[i].source,
                      (uintptr_t)segments[i].source +
                        segments[i].length);
      up_flush_dcache((uintptr_t)segments[i].destination,
                      (uintptr_t)segments[i].destination +
                        segments[i].length);
    }
  up_flush_dcache((uintptr_t)control_blocks,
                  (uintptr_t)control_blocks +
                    (size_t)control_block_bytes);

  if (channel->event.lock != NULL)
    {
      flags = channel->event.lock(channel->event.context);
      putreg32(first_control_block_dma, channel->base + DMA_ADDR);
      ARM64_DSB();
      channel->irq_pending = false;
      channel->irq_complete = false;
      channel->irq_error = 0;
      putreg32(DMA_CS_ACTIVE, channel->base + DMA_CS);
      channel->event.unlock(channel->event.context, flags);
      ret = dma_wait_irq_card(channel, timeout_us);
      if (ret == 0)
        {
          for (unsigned int i = 0; i < count; i++)
            {
              up_invalidate_dcache(
                (uintptr_t)segments[i].destination,
                (uintptr_t)segments[i].destination + segments[i].length);
            }
        }
      return ret;
    }

  putreg32(first_control_block_dma, channel->base + DMA_ADDR);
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
          for (unsigned int i = 0; i < count; i++)
            {
              up_invalidate_dcache(
                (uintptr_t)segments[i].destination,
                (uintptr_t)segments[i].destination + segments[i].length);
            }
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

  if (channel->event.lock != NULL)
    {
      ret = bcm2835_dma_memcpy_start(channel, destination, destination_dma,
                                     source, source_dma, length,
                                     control_block, control_block_dma);
      return ret < 0 ? ret :
             bcm2835_dma_memcpy_wait(channel, destination, length,
                                     timeout_us);
    }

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
