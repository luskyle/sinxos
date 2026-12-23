/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_audio_dma.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_audio_dma.h"

static bool dma_valid(const struct bcm2711_hdmi_audio_dma_context_s *dma)
{
  return dma != NULL && dma->identity == dma && dma->ready &&
         dma->channel.initialized;
}

int bcm2711_hdmi_audio_dma_initialize(
  struct bcm2711_hdmi_audio_dma_context_s *dma,
  const struct bcm2835_dma_channel_s *channel,
  struct bcm2835_dma_cb_s *control_block, uint32_t control_block_dma,
  unsigned int port)
{
  if (dma == NULL || channel == NULL || !channel->initialized ||
      control_block == NULL || control_block_dma == 0u ||
      ((uintptr_t)control_block & 31u) != 0u ||
      (control_block_dma & 31u) != 0u || port > 1u ||
      dma->identity != NULL)
    {
      return -EINVAL;
    }
  memset(dma, 0, sizeof(*dma));
  dma->channel = *channel;
  dma->control_block = control_block;
  dma->control_block_dma = control_block_dma;
  dma->dreq = port == 0u ? BCM2711_HDMI_AUDIO_DMA_DREQ_HDMI0 :
                           BCM2711_HDMI_AUDIO_DMA_DREQ_HDMI1;
  dma->identity = dma;
  dma->ready = true;
  return 0;
}

int bcm2711_hdmi_audio_dma_submit(
  struct bcm2711_hdmi_audio_dma_context_s *dma,
  const void *source, uint32_t source_dma, uint32_t peripheral_dma,
  size_t length, unsigned int timeout_us)
{
  int ret;

  if (!dma_valid(dma) || source == NULL || source_dma == 0u ||
      peripheral_dma == 0u || length == 0u || (length & 3u) != 0u ||
      timeout_us == 0u)
    {
      return -EINVAL;
    }
  if (dma->fault || dma->active)
    {
      return dma->fault ? -EUCLEAN : -EBUSY;
    }
  dma->source = source;
  dma->source_dma = source_dma;
  dma->peripheral_dma = peripheral_dma;
  dma->timeout_us = timeout_us;
  dma->active = true;
  ret = bcm2835_dma_mem_to_peripheral(&dma->channel, source, source_dma,
                                      peripheral_dma, length, dma->dreq,
                                      dma->control_block,
                                      dma->control_block_dma, timeout_us);
  if (ret < 0)
    {
      dma->fault = true;
      dma->active = false;
      return ret;
    }
  dma->active = false;
  return 0;
}

int bcm2711_hdmi_audio_dma_recover_close(
  struct bcm2711_hdmi_audio_dma_context_s *dma)
{
  int ret;

  if (!dma_valid(dma))
    {
      return -ENODEV;
    }
  if (!dma->fault && !dma->active)
    {
      return 0;
    }
  ret = bcm2835_dma_channel_reset(&dma->channel);
  if (ret < 0)
    {
      return ret;
    }
  dma->active = false;
  dma->fault = false;
  return 0;
}

int bcm2711_hdmi_audio_dma_uninitialize(
  struct bcm2711_hdmi_audio_dma_context_s *dma)
{
  if (!dma_valid(dma))
    {
      return -ENODEV;
    }
  if (dma->fault || dma->active)
    {
      return dma->fault ? -EUCLEAN : -EBUSY;
    }
  memset(dma, 0, sizeof(*dma));
  return 0;
}
