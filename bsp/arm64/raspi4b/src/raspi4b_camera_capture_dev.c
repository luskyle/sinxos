/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_camera_capture_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#ifdef CONFIG_BCM2835_UNICAM_STREAM
#  include "sinxos/arch/irq.h"
#endif

#include "raspi4b_camera_capture_dev.h"

static bool capture_dev_linked(
  const struct raspi4b_camera_capture_dev_s *binding)
{
  return binding != NULL && binding->identity == binding && binding->ready &&
         binding->camera != NULL && binding->unicam != NULL &&
         binding->pool != NULL && binding->csi_index < 2u;
}

static bool capture_dev_available(
  const struct raspi4b_camera_capture_dev_s *binding)
{
  return capture_dev_linked(binding) && !binding->fault;
}

#ifdef CONFIG_BCM2835_UNICAM_STREAM
static void capture_dev_stream_notify(
  struct raspi4b_camera_capture_dev_s *binding, uint32_t events)
{
  void (*notify)(void *, uint32_t);
  void *context;
  irqstate_t flags = enter_critical_section();

  notify = binding->notify;
  context = binding->notify_context;
  leave_critical_section(flags);
  if (notify != NULL)
    {
      notify(context, events);
    }
}

static int capture_dev_stream_wake(
  struct raspi4b_camera_capture_dev_s *binding)
{
  int count;
  int ret;

  if (binding->stream_waiters == 0 || !binding->wait_initialized)
    {
      return 0;
    }
  ret = nxsem_get_value(&binding->stream_wait, &count);
  if (ret < 0)
    {
      return ret;
    }
  return count < 1 ? nxsem_post(&binding->stream_wait) : 0;
}

static int capture_dev_stream_fail(
  struct raspi4b_camera_capture_dev_s *binding, int error)
{
  binding->fault = true;
  binding->stream_error = error;
  return error;
}

static void capture_dev_stream_work(void *context)
{
  struct raspi4b_camera_capture_dev_s *binding = context;
  uint32_t events;
  irqstate_t flags;
  int ret;

  if (!capture_dev_available(binding) || !binding->continuous ||
      !binding->stream_started)
    {
      flags = enter_critical_section();
      binding->work_queued = false;
      leave_critical_section(flags);
      return;
    }

  for (;;)
    {
      bool ready = false;

      flags = enter_critical_section();
      events = bcm2835_unicam_irq_take(&binding->irq.irq,
                                       BCM2835_UNICAM_STREAM_EVENTS);
      if (events == 0)
        {
          /* Closing this interval while interrupts are off prevents an ISR
           * from leaving pending work stranded with work_queued still set. */
          binding->work_queued = false;
          leave_critical_section(flags);
          return;
        }
      leave_critical_section(flags);

      while (events != 0)
        {
          ret = bcm2835_unicam_stream_service(&binding->stream, events);
          if (ret < 0)
            {
              goto fault;
            }
          if (binding->pool->ready_count != 0)
            {
              ready = true;
            }
          flags = enter_critical_section();
          events = bcm2835_unicam_irq_take(&binding->irq.irq,
                                           BCM2835_UNICAM_STREAM_EVENTS);
          leave_critical_section(flags);
        }

      if (ready)
        {
          capture_dev_stream_notify(
            binding, BCM2835_CAMERA_CAPTURE_DEV_EVENT_READY);
          ret = capture_dev_stream_wake(binding);
          if (ret < 0)
            {
              goto fault;
            }
        }
    }

fault:
  binding->fault = true;
  binding->stream_error = ret;
  flags = enter_critical_section();
  binding->work_queued = false;
  leave_critical_section(flags);
  capture_dev_stream_notify(binding,
                            BCM2835_CAMERA_CAPTURE_DEV_EVENT_FAULT);
  (void)capture_dev_stream_wake(binding);
}

static void capture_dev_irq_notify(void *context, uint32_t events)
{
  struct raspi4b_camera_capture_dev_s *binding = context;
  int ret;

  (void)events;
  if (!capture_dev_available(binding) || !binding->continuous ||
      !binding->stream_started || binding->work_queued)
    {
      return;
    }
  binding->work_queued = true;
  ret = work_queue(HPWORK, &binding->stream_work,
                   capture_dev_stream_work, binding, 0);
  if (ret < 0)
    {
      binding->work_queued = false;
      binding->fault = true;
      binding->stream_error = ret;
    }
}

static int capture_dev_stream_cancel_work(
  struct raspi4b_camera_capture_dev_s *binding)
{
  irqstate_t flags;
  int ret;

  flags = enter_critical_section();
  if (binding->irq.irq.identity == &binding->irq.irq)
    {
      bcm2835_unicam_irq_set_notify(&binding->irq.irq, NULL, NULL);
    }
  leave_critical_section(flags);
  ret = work_cancel_sync(HPWORK, &binding->stream_work);
  if (ret == -ENOENT)
    {
      ret = 0;
    }
  if (ret >= 0)
    {
      binding->work_queued = false;
    }
  return ret;
}

static int capture_dev_stream_ready(void *context)
{
  struct raspi4b_camera_capture_dev_s *binding = context;

  if (!capture_dev_linked(binding))
    {
      return -ENODEV;
    }
  if (binding->fault)
    {
      return binding->stream_error < 0 ? binding->stream_error : -EUCLEAN;
    }
  if (!binding->continuous)
    {
      return 0;
    }
  return binding->user_index >= 0 || binding->pool->ready_count != 0 ? 1 : 0;
}

static void capture_dev_stream_set_notify(
  void *context, void (*notify)(void *context, uint32_t events),
  void *notify_context)
{
  struct raspi4b_camera_capture_dev_s *binding = context;
  irqstate_t flags;

  flags = enter_critical_section();
  binding->notify = notify;
  binding->notify_context = notify_context;
  leave_critical_section(flags);
}

static int capture_dev_stream_wait(
  struct raspi4b_camera_capture_dev_s *binding,
  unsigned int poll_limit,
  struct bcm2835_camera_capture_dev_frame_s *frame)
{
  unsigned int index;
  uint32_t ticks;
  int waited = 0;
  int ret;

  if (!binding->wait_initialized)
    {
      binding->fault = true;
      binding->stream_error = -EINVAL;
      return -EINVAL;
    }

  while ((ret = nxsem_trywait(&binding->stream_wait)) == 0)
    {
    }
  if (ret != -EAGAIN)
    {
      return ret;
    }

  binding->stream_waiters++;
  if (binding->pool->ready_count == 0 && !binding->fault &&
      !binding->irq.irq.fault && !binding->stream.fault &&
      !binding->capture.fault)
    {
      ticks = USEC2TICK(poll_limit);
      if (ticks == 0)
        {
          ticks = 1;
        }
      waited = nxsem_tickwait(&binding->stream_wait, ticks);
      if (waited < 0 && waited != -ETIMEDOUT)
        {
          binding->stream_waiters--;
          return waited;
        }
    }
  binding->stream_waiters--;

  if (binding->pool->ready_count != 0)
    {
      ret = bcm2835_camera_buffer_pool_take_ready(binding->pool, &index);
      if (ret < 0)
        {
          binding->fault = true;
          binding->stream_error = ret;
          return ret;
        }
      binding->user_index = (int)index;
      frame->cpu_address = binding->pool->buffers[index].cpu_address;
      frame->size_bytes = binding->pool->buffers[index].size;
      return 0;
    }
  if (binding->fault)
    {
      return binding->stream_error < 0 ? binding->stream_error : -EUCLEAN;
    }
  if (binding->irq.irq.fault || binding->stream.fault ||
      binding->capture.fault)
    {
      binding->fault = true;
      binding->stream_error = -EUCLEAN;
      return -EUCLEAN;
    }
  binding->fault = true;
  binding->stream_error = waited < 0 ? waited : -ETIMEDOUT;
  return binding->stream_error;
}

static int capture_dev_stream_frame(
  struct raspi4b_camera_capture_dev_s *binding,
  unsigned int poll_limit,
  struct bcm2835_camera_capture_dev_frame_s *frame)
{
  const struct bcm2835_camera_sensor_mode_s *mode;
  struct raspi4b_camera_capture_buffer_s buffer;
  struct bcm2835_unicam_stream_config_s stream_config;
  unsigned int index;
  int ret;

  if (binding->user_index >= 0)
    {
      return -EBUSY;
    }
  if (binding->pool->ready_count != 0)
    {
      return capture_dev_stream_wait(binding, poll_limit, frame);
    }
  if (!binding->stream_started)
    {
      if (binding->capture.active || binding->pool->capturing >= 0 ||
          binding->pool->queued >= 0)
        {
          return -EUCLEAN;
        }
      ret = bcm2835_camera_buffer_pool_acquire_capture(binding->pool, &index);
      if (ret < 0)
        {
          return ret;
        }
      buffer.cpu_address = binding->pool->buffers[index].cpu_address;
      buffer.dma_address = binding->pool->buffers[index].dma_address;
      ret = raspi4b_camera_capture_start_receiver(&binding->capture, &buffer);
      if (ret < 0)
        {
          return capture_dev_stream_fail(binding, ret);
        }
      ret = bcm2835_camera_sensor_mode(binding->camera->sensor.type, &mode);
      if (ret < 0 || mode == NULL)
        {
          return capture_dev_stream_fail(binding,
                                         ret < 0 ? ret : -ENODEV);
        }
      ret = raspi4b_unicam_irq_initialize(
        &binding->irq, binding->unicam, BCM2835_UNICAM_STREAM_EVENTS);
      if (ret < 0)
        {
          return capture_dev_stream_fail(binding, ret);
        }
      memset(&stream_config, 0, sizeof(stream_config));
      stream_config.device = &binding->unicam->device;
      stream_config.irq = &binding->irq.irq;
      stream_config.pool = binding->pool;
      stream_config.dummy_cpu = binding->dummy_cpu;
      stream_config.dummy_dma = binding->dummy_dma;
      ret = bcm2835_unicam_stream_initialize(&binding->stream,
                                             &stream_config);
      if (ret < 0)
        {
          return capture_dev_stream_fail(binding, ret);
        }
      ret = bcm2835_unicam_stream_start(&binding->stream);
      if (ret < 0)
        {
          return capture_dev_stream_fail(binding, ret);
        }
      binding->stream_started = true;
      bcm2835_unicam_irq_set_notify(&binding->irq.irq,
                                    capture_dev_irq_notify, binding);
      ret = raspi4b_camera_capture_start_sensor(&binding->capture);
      if (ret < 0)
        {
          return capture_dev_stream_fail(binding, ret);
        }
    }
  return capture_dev_stream_wait(binding, poll_limit, frame);
}
#endif

static int capture_dev_frame(void *context, unsigned int poll_limit,
                             struct bcm2835_camera_capture_dev_frame_s *frame)
{
  struct raspi4b_camera_capture_dev_s *binding = context;
  struct bcm2835_unicam_frame_s unicam_frame;
  unsigned int index;
  int ret;

  if (!capture_dev_available(binding) || frame == NULL || poll_limit == 0)
    {
      return -EINVAL;
    }
#ifdef CONFIG_BCM2835_UNICAM_STREAM
  if (binding->continuous)
    {
      return capture_dev_stream_frame(binding, poll_limit, frame);
    }
#endif
  if (binding->user_index >= 0 || binding->capture.active ||
      binding->pool->capturing >= 0)
    {
      return -EBUSY;
    }

  ret = raspi4b_camera_capture_start_pool(&binding->capture, binding->pool);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  ret = raspi4b_camera_capture_wait(&binding->capture, poll_limit,
                                    &unicam_frame);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  ret = bcm2835_camera_buffer_pool_take_ready(binding->pool, &index);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  binding->user_index = (int)index;
  ret = raspi4b_camera_capture_stop(&binding->capture);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }

  frame->cpu_address = binding->pool->buffers[index].cpu_address;
  frame->size_bytes = binding->pool->buffers[index].size;
  return 0;
}

static int capture_dev_release(void *context)
{
  struct raspi4b_camera_capture_dev_s *binding = context;
  int ret;

  if (!capture_dev_available(binding) || binding->user_index < 0
#ifdef CONFIG_BCM2835_UNICAM_STREAM
      || (!binding->continuous && binding->capture.active)
#else
      || binding->capture.active
#endif
      )
    {
      return -EINVAL;
    }
  ret = bcm2835_camera_buffer_pool_release(binding->pool,
                                            (unsigned int)binding->user_index);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  binding->user_index = -1;
  return 0;
}

static int capture_dev_recover_capture(
  struct raspi4b_camera_capture_dev_s *binding)
{
  int ret;

  if (binding->capture.identity == NULL)
    {
      return 0;
    }
  if (binding->unicam->ready)
    {
      return raspi4b_camera_capture_recover_close(&binding->capture);
    }

  /* A prior recover_close can close Unicam and then fail to abort the pool.
   * Resume from that retained stage without calling recover_close on the
   * already-cleared Unicam session. */
  if (binding->camera->sensor.ready)
    {
      ret = bcm2835_camera_sensor_recover_stream_off(
        &binding->camera->sensor);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (binding->pool->capturing >= 0)
    {
      ret = bcm2835_camera_buffer_pool_abort_capture(binding->pool);
      if (ret < 0)
        {
          return ret;
        }
    }
  memset(&binding->capture, 0, sizeof(binding->capture));
  return 0;
}

#ifdef CONFIG_BCM2835_UNICAM_STREAM
static int capture_dev_stream_release_user(
  struct raspi4b_camera_capture_dev_s *binding)
{
  int ret;

  if (binding->user_index < 0)
    {
      return 0;
    }
  ret = bcm2835_camera_buffer_pool_release(
    binding->pool, (unsigned int)binding->user_index);
  if (ret < 0)
    {
      return ret;
    }
  binding->user_index = -1;
  return 0;
}

static int capture_dev_stream_drain(
  struct raspi4b_camera_capture_dev_s *binding)
{
  unsigned int index;
  int ret;

  while (binding->pool->ready_count != 0)
    {
      ret = bcm2835_camera_buffer_pool_take_ready(binding->pool, &index);
      if (ret == 0)
        {
          ret = bcm2835_camera_buffer_pool_release(binding->pool, index);
        }
      if (ret < 0)
        {
          return ret;
        }
    }
  return 0;
}

static int capture_dev_stream_recover(
  struct raspi4b_camera_capture_dev_s *binding)
{
  int ret;

  ret = capture_dev_stream_cancel_work(binding);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  if (binding->irq.irq.identity == &binding->irq.irq)
    {
      ret = bcm2835_unicam_irq_recover_close(&binding->irq.irq);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  if (binding->capture.identity == &binding->capture)
    {
      ret = raspi4b_camera_capture_recover_close(&binding->capture);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  else
    {
      if (binding->camera->sensor.ready &&
          (binding->camera->sensor.configured ||
           binding->camera->sensor.streaming || binding->camera->sensor.fault))
        {
          ret = bcm2835_camera_sensor_recover_stream_off(
            &binding->camera->sensor);
          if (ret < 0)
            {
              binding->fault = true;
              return ret;
            }
        }
      if (binding->unicam->identity == binding->unicam &&
          binding->unicam->ready)
        {
          ret = raspi4b_unicam_recover_close(binding->unicam);
          if (ret < 0)
            {
              binding->fault = true;
              return ret;
            }
        }
    }
  if (binding->stream.identity == &binding->stream &&
      binding->stream.ready)
    {
      ret = bcm2835_unicam_stream_abort(&binding->stream);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  ret = capture_dev_stream_release_user(binding);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  ret = capture_dev_stream_drain(binding);
  if (ret < 0)
    {
      binding->fault = true;
      return ret;
    }
  if (!binding->unicam->ready)
    {
      ret = raspi4b_unicam_initialize(binding->unicam, binding->csi_index);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  if (!binding->camera->sensor.configured)
    {
      ret = raspi4b_camera_probe_configure(binding->camera, binding->mode);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  if (binding->capture.identity == NULL)
    {
      ret = raspi4b_camera_capture_initialize(
        &binding->capture, binding->camera, binding->unicam);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  memset(&binding->irq, 0, sizeof(binding->irq));
  memset(&binding->stream, 0, sizeof(binding->stream));
  binding->stream_started = false;
  binding->stream_error = 0;
  binding->fault = false;
  return 0;
}
#endif

static int capture_dev_recover(void *context)
{
  struct raspi4b_camera_capture_dev_s *binding = context;
  int ret;

  if (!capture_dev_linked(binding))
    {
      return -EINVAL;
    }

#ifdef CONFIG_BCM2835_UNICAM_STREAM
  if (binding->continuous)
    {
      return capture_dev_stream_recover(binding);
    }
#endif

  if (binding->capture.identity == &binding->capture)
    {
      ret = capture_dev_recover_capture(binding);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  else if (binding->camera->sensor.ready &&
           (binding->camera->sensor.configured ||
            binding->camera->sensor.streaming ||
            binding->camera->sensor.fault))
    {
      ret = bcm2835_camera_sensor_recover_stream_off(
        &binding->camera->sensor);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }

  if (binding->user_index >= 0)
    {
      ret = bcm2835_camera_buffer_pool_release(
        binding->pool, (unsigned int)binding->user_index);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
      binding->user_index = -1;
    }

  if (!binding->unicam->ready)
    {
      ret = raspi4b_unicam_initialize(binding->unicam, binding->csi_index);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  if (!binding->camera->sensor.configured)
    {
      ret = raspi4b_camera_probe_configure(binding->camera, binding->mode);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }
  if (binding->capture.identity == NULL)
    {
      ret = raspi4b_camera_capture_initialize(
        &binding->capture, binding->camera, binding->unicam);
      if (ret < 0)
        {
          binding->fault = true;
          return ret;
        }
    }

  binding->fault = false;
  return 0;
}

static const struct bcm2835_camera_capture_dev_ops_s
  g_raspi4b_camera_capture_dev_ops =
{
  .frame = capture_dev_frame,
  .release = capture_dev_release,
  .recover = capture_dev_recover,
#ifdef CONFIG_BCM2835_UNICAM_STREAM
  .ready = capture_dev_stream_ready,
  .set_notify = capture_dev_stream_set_notify
#endif
};

static int capture_dev_initialize_common(
  struct raspi4b_camera_capture_dev_s *binding,
  struct raspi4b_camera_probe_s *camera,
  struct raspi4b_unicam_s *unicam,
  struct bcm2835_camera_buffer_pool_s *pool)
{
  const struct bcm2835_camera_sensor_mode_s *mode;
  int ret;

  if (binding == NULL || camera == NULL || unicam == NULL || pool == NULL ||
      binding->identity != NULL || camera->identity != camera ||
      !camera->ready || !camera->identified || camera->fault ||
      !camera->sensor.configured || camera->sensor.fault ||
      camera->resources.type != camera->sensor.type ||
      unicam->identity != unicam || !unicam->ready ||
      unicam->device.fault || unicam->device.core.fault ||
      unicam->device.active || unicam->device.core.active ||
      unicam->device.core.owned || unicam->csi_index >= 2u ||
      pool->identity != pool || !pool->ready)
    {
      return -EINVAL;
    }
  ret = bcm2835_camera_sensor_mode(camera->sensor.type, &mode);
  if (ret < 0 || mode == NULL ||
      memcmp(mode, &pool->mode, sizeof(*mode)) != 0 ||
      camera->sensor.mode != mode->mode)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  memset(binding, 0, sizeof(*binding));
  binding->identity = binding;
  binding->camera = camera;
  binding->unicam = unicam;
  binding->pool = pool;
  binding->mode = mode->mode;
  binding->csi_index = unicam->csi_index;
  binding->user_index = -1;
  ret = raspi4b_camera_capture_initialize(&binding->capture, camera, unicam);
  if (ret < 0)
    {
      memset(binding, 0, sizeof(*binding));
      return ret;
    }
  binding->ready = true;
  return 0;
}

int raspi4b_camera_capture_dev_initialize(
  struct raspi4b_camera_capture_dev_s *binding,
  struct raspi4b_camera_probe_s *camera,
  struct raspi4b_unicam_s *unicam,
  struct bcm2835_camera_buffer_pool_s *pool)
{
  return capture_dev_initialize_common(binding, camera, unicam, pool);
}

#ifdef CONFIG_BCM2835_UNICAM_STREAM
int raspi4b_camera_capture_dev_stream_initialize(
  struct raspi4b_camera_capture_dev_s *binding,
  struct raspi4b_camera_probe_s *camera,
  struct raspi4b_unicam_s *unicam,
  struct bcm2835_camera_buffer_pool_s *pool,
  uintptr_t dummy_cpu, uint32_t dummy_dma)
{
  uint64_t bytes;
  int ret;

  if (pool == NULL || dummy_cpu == 0 || dummy_dma == 0 ||
      (dummy_dma % 32u) != 0 || pool->mode.stride < pool->mode.width)
    {
      return -EINVAL;
    }
  bytes = (uint64_t)pool->mode.stride * pool->mode.height;
  if (bytes == 0 || bytes > UINT32_MAX ||
      dummy_cpu > UINTPTR_MAX - (uintptr_t)bytes ||
      (uint64_t)dummy_dma + bytes > UINT32_MAX)
    {
      return -EINVAL;
    }
  ret = capture_dev_initialize_common(binding, camera, unicam, pool);
  if (ret < 0)
    {
      return ret;
    }
  ret = nxsem_init(&binding->stream_wait, 0, 0);
  if (ret < 0)
    {
      memset(binding, 0, sizeof(*binding));
      return ret;
    }
  binding->wait_initialized = true;
  binding->dummy_cpu = dummy_cpu;
  binding->dummy_dma = dummy_dma;
  binding->continuous = true;
  return 0;
}
#endif

const struct bcm2835_camera_capture_dev_ops_s *
raspi4b_camera_capture_dev_ops(void)
{
  return &g_raspi4b_camera_capture_dev_ops;
}

int raspi4b_camera_capture_dev_uninitialize(
  struct raspi4b_camera_capture_dev_s *binding)
{
  if (!capture_dev_linked(binding))
    {
      return -ENODEV;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (binding->user_index >= 0 || binding->capture.active ||
      binding->pool->capturing >= 0)
    {
      return -EBUSY;
    }
#ifdef CONFIG_BCM2835_UNICAM_STREAM
  if (binding->continuous)
    {
      int cancel;

      if (binding->stream_started || binding->stream.identity != NULL ||
          binding->irq.irq.identity != NULL || binding->stream_waiters != 0)
        {
          return -EBUSY;
        }
      cancel = capture_dev_stream_cancel_work(binding);
      if (cancel < 0)
        {
          return cancel;
        }
      if (binding->wait_initialized)
        {
          cancel = nxsem_destroy(&binding->stream_wait);
          if (cancel < 0)
            {
              return cancel;
            }
          binding->wait_initialized = false;
        }
    }
#endif
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_camera_capture_dev_close(
  struct raspi4b_camera_capture_dev_s *binding)
{
#ifdef CONFIG_BCM2835_UNICAM_STREAM
  int ret;
#endif

  if (!capture_dev_linked(binding))
    {
      return -ENODEV;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
#ifdef CONFIG_BCM2835_UNICAM_STREAM
  if (binding->continuous)
    {
      ret = capture_dev_stream_cancel_work(binding);
      if (ret < 0)
        {
          binding->fault = true;
          binding->stream_error = ret;
          return ret;
        }
      if (binding->stream_started)
        {
          ret = bcm2835_unicam_stream_stop_irq(&binding->stream);
          if (ret < 0)
            {
          return capture_dev_stream_fail(binding, ret);
            }
          ret = raspi4b_camera_capture_stop(&binding->capture);
          if (ret < 0)
            {
          return capture_dev_stream_fail(binding, ret);
            }
          ret = bcm2835_unicam_stream_abort(&binding->stream);
          if (ret < 0)
            {
          return capture_dev_stream_fail(binding, ret);
            }
          binding->stream_started = false;
        }
      else if (binding->capture.active)
        {
          ret = raspi4b_camera_capture_stop(&binding->capture);
          if (ret < 0)
            {
              return capture_dev_stream_fail(binding, ret);
            }
        }
      ret = capture_dev_stream_release_user(binding);
      if (ret < 0)
        {
          return capture_dev_stream_fail(binding, ret);
        }
      ret = capture_dev_stream_drain(binding);
      if (ret < 0)
        {
          return capture_dev_stream_fail(binding, ret);
        }
      memset(&binding->irq, 0, sizeof(binding->irq));
      memset(&binding->stream, 0, sizeof(binding->stream));
      binding->stream_started = false;
      binding->stream_error = 0;
      return 0;
    }
#endif
  return raspi4b_camera_capture_close(&binding->capture);
}
