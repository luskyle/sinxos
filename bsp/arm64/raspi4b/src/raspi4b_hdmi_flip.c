/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_flip.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/arch/irq.h"
#include "sinxos/string.h"

#include "raspi4b_framebuffer_resources.h"
#include "raspi4b_hdmi_flip.h"

static bool flip_valid(const struct raspi4b_hdmi_flip_s *flip)
{
  return flip != NULL && flip->identity == flip && flip->ready &&
         flip->front.surface != NULL && flip->front.ready &&
         flip->back.surface != NULL && flip->back.ready;
}

static bool surface_valid(const struct bcm2835_framebuffer_surface_s *surface)
{
  return surface != NULL && surface->active && surface->memory != NULL &&
         surface->width != 0u && surface->height != 0u &&
         surface->pitch_bytes >= surface->width * 4u &&
         surface->size_bytes >= surface->pitch_bytes * surface->height;
}

int raspi4b_hdmi_flip_initialize(
  struct raspi4b_hdmi_flip_s *flip,
  struct bcm2835_framebuffer_surface_s *front,
  const struct raspi4b_hdmi_flip_ops_s *ops)
{
  struct bcm2835_framebuffer_surface_s *back;
  uint64_t front_end;
  uint32_t dma;
  uint64_t end;
  size_t size;
  size_t storage_size;

  if (flip == NULL || front == NULL || ops == NULL ||
      ops->allocate == NULL || ops->free == NULL ||
      ops->dma_address == NULL || ops->flush == NULL ||
      !surface_valid(front) || front->width > 4096u ||
      front->height > 8191u ||
      front->pitch_bytes > UINT32_C(0xffff) ||
      (front->pitch_bytes & 3u) != 0u ||
      (front->bus_address & 3u) != 0u)
    {
      return -EINVAL;
    }
  front_end = (uint64_t)front->bus_address + front->size_bytes;
  if (front->bus_address < RASPI4B_FRAMEBUFFER_DMA_BASE ||
      front_end > UINT64_C(0x100000000) ||
      front_end <= front->bus_address)
    {
      return -ERANGE;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (flip->identity != NULL)
    {
      return -EBUSY;
    }
  memset(flip, 0, sizeof(*flip));
  flip->front.surface = front;
  flip->front.ready = true;
  flip->front.resident = true;
  size = front->pitch_bytes * front->height;
  if (size == 0u || size > front->size_bytes)
    {
      memset(flip, 0, sizeof(*flip));
      return -ERANGE;
    }
  storage_size = (size + 4095u) & ~4095u;

  back = &flip->back_storage;
  memset(back, 0, sizeof(*back));
  back->memory = ops->allocate(ops->context, 4096u, storage_size);
  if (back->memory == NULL)
    {
      memset(flip, 0, sizeof(*flip));
      return -ENOMEM;
    }
  dma = ops->dma_address(ops->context, back->memory, storage_size);
  front_end = (uint64_t)front->bus_address + front->size_bytes;
  end = (uint64_t)dma + storage_size;
  if (dma == 0u || (dma & 3u) != 0u ||
      dma < RASPI4B_FRAMEBUFFER_DMA_BASE ||
      end > UINT64_C(0x100000000) || end <= dma ||
      ((uint64_t)dma < front_end && front->bus_address < end))
    {
      ops->free(ops->context, back->memory);
      memset(flip, 0, sizeof(*flip));
      return -ERANGE;
    }

  back->mapping_bytes = storage_size;
  back->bus_address = dma;
  back->size_bytes = (uint32_t)storage_size;
  back->pitch_bytes = front->pitch_bytes;
  back->width = front->width;
  back->height = front->height;
  back->pixel_order = front->pixel_order;
  back->alpha_mode = front->alpha_mode;
  back->io.flush = ops->flush;
  back->io.context = ops->context;
  back->active = true;
  flip->ops = *ops;
  flip->back.surface = back;
  flip->back.owned_memory = back->memory;
  flip->back.owned_bytes = back->size_bytes;
  flip->back.ready = true;
  flip->back.resident = true;
  flip->front_owner = RASPI4B_HDMI_FLIP_FRONT;
  flip->identity = flip;
  flip->ready = true;
  return 0;
}

struct bcm2835_framebuffer_surface_s *raspi4b_hdmi_flip_next_surface(
  struct raspi4b_hdmi_flip_s *flip)
{
  if (!flip_valid(flip) || flip->committed)
    {
      return NULL;
    }
  return flip->front_owner == RASPI4B_HDMI_FLIP_FRONT ?
         flip->back.surface : flip->front.surface;
}

int raspi4b_hdmi_flip_commit(struct raspi4b_hdmi_flip_s *flip)
{
  if (!flip_valid(flip))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (flip->committed)
    {
      return -EBUSY;
    }
  flip->committed = true;
  flip->commits++;
  return 0;
}

int raspi4b_hdmi_flip_complete(struct raspi4b_hdmi_flip_s *flip)
{
  if (!flip_valid(flip))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!flip->committed)
    {
      return -EINVAL;
    }
  flip->front_owner = flip->front_owner == RASPI4B_HDMI_FLIP_FRONT ?
                      RASPI4B_HDMI_FLIP_BACK : RASPI4B_HDMI_FLIP_FRONT;
  flip->committed = false;
  flip->completions++;
  return 0;
}

static int flip_release_back(struct raspi4b_hdmi_flip_s *flip)
{
  if (flip->back.owned_memory != NULL)
    {
      flip->ops.free(flip->ops.context, flip->back.owned_memory);
    }
  if (flip->back.surface != NULL)
    {
      memset(flip->back.surface, 0, sizeof(*flip->back.surface));
    }
  memset(&flip->back, 0, sizeof(flip->back));
  flip->front_owner = RASPI4B_HDMI_FLIP_FRONT;
  return 0;
}

int raspi4b_hdmi_flip_release_stopped(struct raspi4b_hdmi_flip_s *flip)
{
  if (!flip_valid(flip))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  flip_release_back(flip);
  memset(flip, 0, sizeof(*flip));
  return 0;
}
