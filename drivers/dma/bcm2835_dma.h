/****************************************************************************
 * drivers/dma/bcm2835_dma.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

struct bcm2835_dma_channel_s
{
  uintptr_t base;
  unsigned int channel;
  bool lite;
  bool initialized;
  uint32_t last_cs;
  uint32_t last_addr;
  uint32_t last_debug;
};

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
int bcm2835_dma_mem_to_peripheral(struct bcm2835_dma_channel_s *channel,
                                  const void *source, uint32_t source_dma,
                                  uint32_t peripheral_dma, size_t length,
                                  unsigned int dreq,
                                  struct bcm2835_dma_cb_s *control_block,
                                  uint32_t control_block_dma,
                                  unsigned int timeout_us);
