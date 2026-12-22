/****************************************************************************
 * drivers/media/bcm2835_unicam_stream.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2835_unicam_stream.h"

static bool stream_linked(const struct bcm2835_unicam_stream_s *stream)
{
  return stream != NULL && stream->identity == stream && stream->ready &&
         stream->device != NULL && stream->irq != NULL &&
         stream->pool != NULL;
}

static int stream_fault(struct bcm2835_unicam_stream_s *stream, int ret)
{
  stream->fault = true;
  stream->last_error = ret;
  return ret;
}

static int stream_check_current(struct bcm2835_unicam_stream_s *stream)
{
  struct bcm2835_camera_buffer_s *buffer;

  if (!stream->current_real)
    {
      return stream->pool->capturing < 0 ? 0 : -EUCLEAN;
    }
  if (stream->pool->capturing < 0)
    {
      return -EUCLEAN;
    }
  buffer = &stream->pool->buffers[stream->pool->capturing];
  if (buffer->state != BCM2835_CAMERA_BUFFER_CAPTURE ||
      buffer->cpu_address != stream->device->active_config.cpu_address ||
      buffer->dma_address != stream->device->active_config.dma_address ||
      buffer->size != stream->frame_bytes)
    {
      return -EUCLEAN;
    }
  return 0;
}

static int stream_finish_event(struct bcm2835_unicam_stream_s *stream)
{
  struct bcm2835_unicam_frame_s frame;
  unsigned int completed;
  unsigned int next;
  int ret;

  if (!stream->device->pending_rearm)
    {
      return -EUCLEAN;
    }
  ret = stream_check_current(stream);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2835_unicam_device_complete_frame(stream->device, &frame);
  if (ret == -EAGAIN)
    {
      return -EUCLEAN;
    }
  if (ret < 0)
    {
      return ret;
    }

  if (stream->current_real)
    {
      ret = bcm2835_camera_buffer_pool_complete_capture(stream->pool,
                                                        &completed);
      if (ret < 0)
        {
          return ret;
        }
      stream->real_frames++;
    }
  else
    {
      stream->dummy_frames++;
    }

  if (stream->pending_real)
    {
      if (stream->pool->queued < 0)
        {
          return -EUCLEAN;
        }
      if (stream->pool->buffers[stream->pool->queued].cpu_address !=
            stream->device->pending_config.cpu_address ||
          stream->pool->buffers[stream->pool->queued].dma_address !=
            stream->device->pending_config.dma_address)
        {
          return -EUCLEAN;
        }
      ret = bcm2835_camera_buffer_pool_promote_next(stream->pool, &next);
    }
  else if (stream->pool->queued >= 0)
    {
      return -EUCLEAN;
    }
  else
    {
      ret = 0;
    }
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2835_unicam_device_promote_next(stream->device);
  if (ret < 0)
    {
      return ret;
    }
  stream->current_real = stream->pending_real;
  stream->pending_real = false;
  return 0;
}

static int stream_start_event(struct bcm2835_unicam_stream_s *stream)
{
  struct bcm2835_unicam_capture_config_s config;
  unsigned int next;
  int ret;

  if (stream->device->pending_rearm)
    {
      return -EUCLEAN;
    }
  if (stream->current_real)
    {
      if (stream_check_current(stream) < 0)
        {
          return -EUCLEAN;
        }
    }
  else if (stream->pool->capturing >= 0)
    {
      return -EUCLEAN;
    }
  config = stream->device->active_config;
  ret = bcm2835_camera_buffer_pool_reserve_next(stream->pool, &next);
  if (ret == 0)
    {
      config.cpu_address = stream->pool->buffers[next].cpu_address;
      config.dma_address = stream->pool->buffers[next].dma_address;
      ret = bcm2835_unicam_device_program_next(stream->device, &config);
      if (ret < 0)
        {
          return ret;
        }
      stream->pending_real = true;
      return 0;
    }
  if (ret != -ENOSPC)
    {
      return ret;
    }
  config.cpu_address = stream->dummy_cpu;
  config.dma_address = stream->dummy_dma;
  ret = bcm2835_unicam_device_program_next(stream->device, &config);
  if (ret < 0)
    {
      return ret;
    }
  stream->pending_real = false;
  stream->dummy_targets++;
  return 0;
}

int bcm2835_unicam_stream_initialize(
  struct bcm2835_unicam_stream_s *stream,
  const struct bcm2835_unicam_stream_config_s *config)
{
  struct bcm2835_unicam_stream_s local;
  struct bcm2835_camera_buffer_s *current;
  uint32_t bytes;

  if (stream == NULL || config == NULL || config->device == NULL ||
      config->irq == NULL || config->pool == NULL ||
      config->device->identity != config->device || !config->device->ready ||
      !config->device->active || !config->device->prepared ||
      !config->device->core_initialized || config->device->fault ||
      config->device->core.identity != &config->device->core ||
      !config->device->core.ready || !config->device->core.active ||
      !config->device->core.owned || config->device->core.fault ||
      config->irq->identity != config->irq || !config->irq->ready ||
      config->irq->active || config->irq->attached || config->irq->fault ||
      config->irq->mmio != config->device->core_ops ||
      config->irq->mmio_context != config->device->core_context ||
      config->irq->base != config->device->base ||
      config->pool->identity != config->pool || !config->pool->ready ||
      config->pool->capturing < 0 || config->pool->queued >= 0 ||
      config->dummy_cpu == 0 || config->dummy_dma == 0 ||
      (config->dummy_dma % 32u) != 0 ||
      config->pool->mode.stride < config->pool->mode.width ||
      (uint64_t)config->pool->mode.stride * config->pool->mode.height >
        UINT32_MAX ||
      (uint64_t)config->dummy_dma +
        (uint64_t)config->pool->mode.stride * config->pool->mode.height >
        UINT32_MAX)
    {
      return -EINVAL;
    }
  if (stream->identity != NULL)
    {
      return -EBUSY;
    }
  bytes = config->pool->mode.stride * config->pool->mode.height;
  if (bytes != config->device->active_bytes ||
      config->dummy_cpu > UINTPTR_MAX - bytes)
    {
      return -EINVAL;
    }
  current = &config->pool->buffers[config->pool->capturing];
  if (current->state != BCM2835_CAMERA_BUFFER_CAPTURE ||
      current->size != bytes ||
      current->cpu_address != config->device->active_config.cpu_address ||
      current->dma_address != config->device->active_config.dma_address)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }

  memset(&local, 0, sizeof(local));
  local.identity = stream;
  local.device = config->device;
  local.irq = config->irq;
  local.pool = config->pool;
  local.dummy_cpu = config->dummy_cpu;
  local.dummy_dma = config->dummy_dma;
  local.frame_bytes = bytes;
  local.current_real = true;
  local.ready = true;
  *stream = local;
  return 0;
}

int bcm2835_unicam_stream_start(struct bcm2835_unicam_stream_s *stream)
{
  int ret;

  if (!stream_linked(stream))
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (stream->fault)
    {
      return -EUCLEAN;
    }
  if (stream->active)
    {
      return -EBUSY;
    }
  if (!stream->device->active || stream->device->fault ||
      !stream->irq->ready || stream->irq->active || stream->irq->fault)
    {
      return -EINVAL;
    }
  ret = stream_check_current(stream);
  if (ret < 0)
    {
      return stream_fault(stream, ret);
    }
  if (stream->pool->queued >= 0 || stream->device->pending_rearm)
    {
      return stream_fault(stream, -EUCLEAN);
    }
  ret = bcm2835_unicam_irq_start(stream->irq);
  if (ret == 0)
    {
      ret = bcm2835_unicam_irq_arm(stream->irq,
                                   BCM2835_UNICAM_STREAM_EVENTS);
    }
  if (ret < 0)
    {
      stream->fault = true;
      stream->last_error = ret;
      return ret;
    }
  stream->active = true;
  return 0;
}

int bcm2835_unicam_stream_service(
  struct bcm2835_unicam_stream_s *stream, uint32_t events)
{
  int ret;

  if (!stream_linked(stream) || !stream->active)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (stream->fault)
    {
      return -EUCLEAN;
    }
  if (stream->irq->fault)
    {
      return stream_fault(stream, -EUCLEAN);
    }
  events &= BCM2835_UNICAM_STREAM_EVENTS;
  if ((events & BCM2835_UNICAM_IRQ_IBOB) != 0)
    {
      return stream_fault(stream, -ENOSPC);
    }
  if ((events & BCM2835_UNICAM_IRQ_FE) != 0)
    {
      stream->end_events++;
      ret = stream_finish_event(stream);
      if (ret < 0)
        {
          return stream_fault(stream, ret);
        }
    }
  if ((events & BCM2835_UNICAM_IRQ_FS) != 0)
    {
      stream->start_events++;
      ret = stream_start_event(stream);
      if (ret < 0)
        {
          return stream_fault(stream, ret);
        }
    }
  return 0;
}

int bcm2835_unicam_stream_stop_irq(struct bcm2835_unicam_stream_s *stream)
{
  int ret;

  if (!stream_linked(stream) || !stream->active)
    {
      return -ENODEV;
    }
  if (stream->fault)
    {
      return -EUCLEAN;
    }
  ret = bcm2835_unicam_irq_stop(stream->irq);
  if (ret < 0)
    {
      return stream_fault(stream, ret);
    }
  stream->active = false;
  return 0;
}

int bcm2835_unicam_stream_recover_irq(struct bcm2835_unicam_stream_s *stream)
{
  int ret;

  if (!stream_linked(stream))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  ret = bcm2835_unicam_irq_recover_close(stream->irq);
  if (ret < 0)
    {
      return stream_fault(stream, ret);
    }
  stream->active = false;
  return 0;
}

int bcm2835_unicam_stream_abort(struct bcm2835_unicam_stream_s *stream)
{
  int ret;

  if (!stream_linked(stream))
    {
      return -ENODEV;
    }
  if (stream->irq->active || stream->irq->attached || stream->device->active)
    {
      return -EBUSY;
    }
  if (stream->pool->queued >= 0)
    {
      ret = bcm2835_camera_buffer_pool_abort_next(stream->pool);
      if (ret < 0)
        {
          return stream_fault(stream, ret);
        }
    }
  if (stream->pool->capturing >= 0)
    {
      ret = bcm2835_camera_buffer_pool_abort_capture(stream->pool);
      if (ret < 0)
        {
          return stream_fault(stream, ret);
        }
    }
  memset(stream, 0, sizeof(*stream));
  return 0;
}
