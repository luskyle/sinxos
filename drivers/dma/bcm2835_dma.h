/****************************************************************************
 * drivers/dma/bcm2835_dma.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

struct bcm2835_dma_event_ops_s
{
  unsigned long (*lock)(void *context);
  void (*unlock)(void *context, unsigned long flags);
  int (*wait)(void *context, unsigned int timeout_us);
  int (*notify)(void *context);
  uint64_t (*time_us)(void *context);
  void *context;
};

struct bcm2835_dma_channel_s
{
  uintptr_t base;
  uintptr_t controller_base;
  size_t controller_size;
  unsigned int channel;
  bool lite;
  bool initialized;
  bool second_controller;
  int irq_error;
  unsigned int irq_count;
  unsigned int irq_waits;
  bool irq_pending;
  bool irq_complete;
  struct bcm2835_dma_event_ops_s event;
  uint32_t last_cs;
  uint32_t last_addr;
  uint32_t last_debug;
};

/* Optional event transport for a channel completion interrupt. lock/unlock
 * exclude the board IRQ handler; wait retains notifications sent before the
 * caller waits and returns zero on wake or a negative errno. notify is
 * IRQ-safe and must not touch DMA registers. time_us is monotonic. The owner
 * attaches the validated GIC interrupt and enables it only after installing
 * this transport. Each transfer rearms completion state while holding the
 * same lock used by the interrupt handler. */
struct bcm2835_dma_cb_s
{
  uint32_t info;
  uint32_t source;
  uint32_t destination;
  uint32_t length;
  uint32_t stride;
  uint32_t next;
  uint32_t reserved[2];
} __attribute__((aligned(32)));

struct bcm2835_dma_segment_s
{
  void *destination;
  uint32_t destination_dma;
  const void *source;
  uint32_t source_dma;
  size_t length;
};

/* The board validates the controller window and channel ownership. The
 * legacy first controller maps channels 0..10 at base + channel * 0x100;
 * the BCM2711 second controller window starts at logical channel 11.
 */

int bcm2835_dma_channel_initialize(struct bcm2835_dma_channel_s *channel,
                                    uintptr_t controller_base,
                                    size_t controller_size,
                                    unsigned int channel_id,
                                    bool second_controller);
int bcm2835_dma_channel_is_idle(const struct bcm2835_dma_channel_s *channel,
                                bool *idle);
int bcm2835_dma_channel_reset(struct bcm2835_dma_channel_s *channel);
int bcm2835_dma_channel_enable_irq(struct bcm2835_dma_channel_s *channel,
                                   const struct bcm2835_dma_event_ops_s *event);
void bcm2835_dma_channel_disable_irq(struct bcm2835_dma_channel_s *channel);
int bcm2835_dma_channel_interrupt(struct bcm2835_dma_channel_s *channel);
int bcm2835_dma_memcpy(struct bcm2835_dma_channel_s *channel,
                       void *destination, uint32_t destination_dma,
                       const void *source, uint32_t source_dma,
                       size_t length,
                       struct bcm2835_dma_cb_s *control_block,
                       uint32_t control_block_dma,
                       unsigned int timeout_us);

/* Start one bounded memory-to-peripheral transfer. The source is advanced by
 * 4 bytes per DMA beat and the destination address is held fixed. dreq must
 * be one of the 32 BCM2835 peripheral DREQ selectors and is encoded in the
 * control block TI field. A nonzero completion requires DMA INT and a zero
 * next-control-block address. On timeout/error the channel is reset before
 * returning and source_mapped must remain owned by the caller. */
/* Two-phase completion for callers that must arm several channels before
 * unmasking their shared interrupt. start validates and launches exactly one
 * irq event transfer; it does not consume the completion. wait consumes that
 * completion and on failure resets the channel. The caller must keep the
 * control block, buffers and channel reserved until wait succeeds or reset is
 * confirmed. */
int bcm2835_dma_memcpy_start(struct bcm2835_dma_channel_s *channel,
                             void *destination, uint32_t destination_dma,
                             const void *source, uint32_t source_dma,
                             size_t length,
                             struct bcm2835_dma_cb_s *control_block,
                             uint32_t control_block_dma);
int bcm2835_dma_memcpy_wait(struct bcm2835_dma_channel_s *channel,
                            void *destination, size_t length,
                            unsigned int timeout_us);

/* Submit a bounded memory-to-memory scatter/gather chain using caller-owned
 * 32-byte control blocks. Source and destination mappings may be disjoint;
 * overlapping writable destination ranges, source/destination aliases and
 * control-block overlaps are rejected before programming the channel. Every
 * segment must fit one control block for the selected channel. Caches are
 * cleaned for all sources, destinations and control blocks before launch. On
 * completion every destination range is invalidated. Timeout or register
 * errors reset and return the channel to idle. */
int bcm2835_dma_memcpy_sg(struct bcm2835_dma_channel_s *channel,
                          const struct bcm2835_dma_segment_s *segments,
                          unsigned int count,
                          struct bcm2835_dma_cb_s *control_blocks,
                          uint32_t first_control_block_dma,
                          unsigned int timeout_us);

int bcm2835_dma_mem_to_peripheral(struct bcm2835_dma_channel_s *channel,
                                  const void *source, uint32_t source_dma,
                                  uint32_t peripheral_dma, size_t length,
                                  unsigned int dreq,
                                  struct bcm2835_dma_cb_s *control_block,
                                  uint32_t control_block_dma,
                                  unsigned int timeout_us);
