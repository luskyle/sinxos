/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_audio_dma.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "drivers/dma/bcm2835_dma.h"

#define BCM2711_HDMI_AUDIO_DMA_DREQ_HDMI0 10u
#define BCM2711_HDMI_AUDIO_DMA_DREQ_HDMI1 17u

struct bcm2711_hdmi_audio_dma_context_s
{
  struct bcm2711_hdmi_audio_dma_context_s *identity;
  struct bcm2835_dma_channel_s channel;
  struct bcm2835_dma_cb_s *control_block;
  const void *source;
  uint32_t source_dma;
  uint32_t control_block_dma;
  uint32_t peripheral_dma;
  unsigned int dreq;
  unsigned int timeout_us;
  bool ready;
  bool active;
  bool fault;
};

/* Initialize a validated, owned BCM2835 DMA channel for one HDMI audio MAI
 * transfer. No register access occurs here. */
int bcm2711_hdmi_audio_dma_initialize(
  struct bcm2711_hdmi_audio_dma_context_s *dma,
  const struct bcm2835_dma_channel_s *channel,
  struct bcm2835_dma_cb_s *control_block, uint32_t control_block_dma,
  unsigned int port);

/* Submit one bounded memory-to-MAI transfer. source/source_dma describe a
 * caller-owned 4-byte aligned DMA buffer; peripheral_dma is HD_MAI_DATA.
 * A successful call waits for completion and clears the DMA interrupt. Any
 * failure latches FAULT and resets the channel before returning. */
int bcm2711_hdmi_audio_dma_submit(
  struct bcm2711_hdmi_audio_dma_context_s *dma,
  const void *source, uint32_t source_dma, uint32_t peripheral_dma,
  size_t length, unsigned int timeout_us);

/* Explicitly stop/reset the channel and clear the session state. */
int bcm2711_hdmi_audio_dma_recover_close(
  struct bcm2711_hdmi_audio_dma_context_s *dma);
int bcm2711_hdmi_audio_dma_uninitialize(
  struct bcm2711_hdmi_audio_dma_context_s *dma);
