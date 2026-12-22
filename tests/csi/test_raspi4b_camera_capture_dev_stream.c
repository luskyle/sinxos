// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_camera_capture_dev.h"

enum event_e
{
  EV_RECEIVER_START,
  EV_SENSOR_START,
  EV_SENSOR_STOP,
  EV_IRQ_INIT,
  EV_STREAM_INIT,
  EV_STREAM_START,
  EV_STREAM_STOP_IRQ,
  EV_IRQ_RECOVER,
  EV_CAPTURE_RECOVER,
  EV_STREAM_ABORT,
  EV_UNICAM_INIT,
  EV_PROBE_CONFIGURE,
  EV_CAPTURE_INIT
};

static unsigned int g_scenarios;
static unsigned int g_events[64];
static unsigned int g_event_count;
static bool g_produce_ready;
static bool g_fail_sensor_on;
static bool g_fail_stream_start;
static bool g_fail_close;
static bool g_fail_service;
static bool g_fail_sem_init;
static bool g_fail_work_queue;
static bool g_run_work_on_wait;
static unsigned int g_take_calls;
static unsigned int g_service_calls;
static unsigned int g_work_queue_calls;
static unsigned int g_work_cancel_calls;
static unsigned int g_sem_init_calls;
static unsigned int g_sem_destroy_calls;
static unsigned int g_tickwait_calls;
static uint32_t g_last_tickwait;
static uint32_t g_pending_events;
static struct work_s *g_queued_work;
static void (*g_irq_notify)(void *context, uint32_t events);
static void *g_irq_notify_context;

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

int bcm2835_camera_sensor_mode(
  enum bcm2835_camera_sensor_type_e type,
  const struct bcm2835_camera_sensor_mode_s **mode)
{
  static const struct bcm2835_camera_sensor_mode_s ov =
    {
      BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10,
      BCM2835_CAMERA_SENSOR_OV5647, 8u, 4u, 32u, 2u, 0x2bu,
      BCM2835_UNICAM_UNPACK_10, BCM2835_UNICAM_PACK_16, true
    };

  if (type != BCM2835_CAMERA_SENSOR_OV5647)
    {
      return -ENODEV;
    }
  *mode = &ov;
  return 0;
}

int nxsem_init(sem_t *sem, int pshared, unsigned int value)
{
  assert(sem != NULL && pshared == 0 && value == 0);
  g_sem_init_calls++;
  if (g_fail_sem_init)
    {
      return -EIO;
    }
  *sem = (sem_t)value;
  return 0;
}

int nxsem_destroy(sem_t *sem)
{
  assert(sem != NULL && *sem >= 0);
  g_sem_destroy_calls++;
  *sem = 0;
  return 0;
}

int nxsem_post(sem_t *sem)
{
  assert(sem != NULL);
  if (*sem >= 1)
    {
      return -EAGAIN;
    }
  (*sem)++;
  return 0;
}

int nxsem_get_value(sem_t *sem, int *value)
{
  assert(sem != NULL && value != NULL);
  *value = *sem;
  return 0;
}

int nxsem_trywait(sem_t *sem)
{
  assert(sem != NULL);
  if (*sem == 0)
    {
      return -EAGAIN;
    }
  (*sem)--;
  return 0;
}

int nxsem_tickwait(sem_t *sem, uint32_t ticks)
{
  assert(sem != NULL && ticks != 0);
  g_tickwait_calls++;
  g_last_tickwait = ticks;
  if (*sem != 0)
    {
      (*sem)--;
      return 0;
    }
  if (g_run_work_on_wait && g_queued_work != NULL &&
      g_queued_work->worker != NULL)
    {
      struct work_s *work = g_queued_work;
      worker_t worker = work->worker;
      void *argument = work->arg;

      g_queued_work = NULL;
      work->worker = NULL;
      worker(argument);
    }
  if (*sem != 0)
    {
      (*sem)--;
      return 0;
    }
  return -ETIMEDOUT;
}

int work_queue(int qid, struct work_s *work, worker_t worker, void *argument,
               unsigned long delay)
{
  assert(qid == HPWORK && work != NULL && worker != NULL && delay == 0);
  g_work_queue_calls++;
  if (g_fail_work_queue)
    {
      return -EIO;
    }
  assert(work->worker == NULL && g_queued_work == NULL);
  work->worker = worker;
  work->arg = argument;
  g_queued_work = work;
  return 0;
}

int work_cancel_sync(int qid, struct work_s *work)
{
  assert(qid == HPWORK && work != NULL);
  g_work_cancel_calls++;
  if (g_queued_work != work || work->worker == NULL)
    {
      return -ENOENT;
    }
  work->worker = NULL;
  work->arg = NULL;
  g_queued_work = NULL;
  return 0;
}

static void run_queued_work(void)
{
  struct work_s *work = g_queued_work;
  worker_t worker;
  void *argument;

  assert(work != NULL && work->worker != NULL);
  worker = work->worker;
  argument = work->arg;
  g_queued_work = NULL;
  work->worker = NULL;
  worker(argument);
}

int bcm2835_camera_sensor_recover_stream_off(
  struct bcm2835_camera_sensor_s *sensor)
{
  sensor->streaming = false;
  sensor->configured = false;
  sensor->fault = false;
  return 0;
}

static void deliver_irq(uint32_t events)
{
  g_pending_events |= events;
  if (g_irq_notify != NULL)
    {
      g_irq_notify(g_irq_notify_context, events);
    }
}

int raspi4b_camera_capture_initialize(
  struct raspi4b_camera_capture_s *capture,
  struct raspi4b_camera_probe_s *camera,
  struct raspi4b_unicam_s *unicam)
{
  event(EV_CAPTURE_INIT);
  if (capture->identity != NULL)
    {
      return -EBUSY;
    }
  memset(capture, 0, sizeof(*capture));
  capture->identity = capture;
  capture->camera = camera;
  capture->unicam = unicam;
  capture->ready = true;
  return 0;
}

int raspi4b_camera_capture_start_receiver(
  struct raspi4b_camera_capture_s *capture,
  const struct raspi4b_camera_capture_buffer_s *buffer)
{
  event(EV_RECEIVER_START);
  assert(buffer != NULL && capture->ready && !capture->active);
  capture->active = true;
  capture->sensor_streaming = false;
  capture->unicam->device.active = true;
  capture->unicam->device.core.active = true;
  return 0;
}

int raspi4b_camera_capture_start_sensor(
  struct raspi4b_camera_capture_s *capture)
{
  event(EV_SENSOR_START);
  if (g_fail_sensor_on)
    {
      capture->fault = true;
      capture->active = false;
      capture->unicam->device.active = false;
      capture->unicam->device.core.active = false;
      capture->camera->sensor.fault = true;
      return -EIO;
    }
  capture->sensor_streaming = true;
  capture->camera->sensor.streaming = true;
  if (g_produce_ready)
    {
      deliver_irq(BCM2835_UNICAM_IRQ_FE);
    }
  return 0;
}

int raspi4b_camera_capture_stop(
  struct raspi4b_camera_capture_s *capture)
{
  event(EV_SENSOR_STOP);
  if (!capture->active)
    {
      return -EINVAL;
    }
  capture->sensor_streaming = false;
  capture->camera->sensor.streaming = false;
  capture->unicam->device.active = false;
  capture->unicam->device.core.active = false;
  capture->active = false;
  return 0;
}

int raspi4b_camera_capture_close(
  struct raspi4b_camera_capture_s *capture)
{
  memset(capture, 0, sizeof(*capture));
  return 0;
}

int raspi4b_camera_capture_start_pool(
  struct raspi4b_camera_capture_s *capture,
  struct bcm2835_camera_buffer_pool_s *pool)
{
  (void)capture;
  (void)pool;
  return -ENODEV;
}

int raspi4b_camera_capture_wait(
  struct raspi4b_camera_capture_s *capture, unsigned int poll_limit,
  struct bcm2835_unicam_frame_s *frame)
{
  (void)capture;
  (void)poll_limit;
  (void)frame;
  return -ENODEV;
}

int raspi4b_camera_capture_recover_close(
  struct raspi4b_camera_capture_s *capture)
{
  event(EV_CAPTURE_RECOVER);
  if (capture->camera->sensor.ready)
    {
      capture->camera->sensor.streaming = false;
      capture->camera->sensor.configured = false;
      capture->camera->sensor.fault = false;
    }
  memset(capture->unicam, 0, sizeof(*capture->unicam));
  memset(capture, 0, sizeof(*capture));
  return 0;
}

int raspi4b_unicam_initialize(struct raspi4b_unicam_s *unicam,
                              unsigned int csi_index)
{
  event(EV_UNICAM_INIT);
  memset(unicam, 0, sizeof(*unicam));
  unicam->identity = unicam;
  unicam->ready = true;
  unicam->csi_index = csi_index;
  uintptr_t base = unicam->device.base;
  (void)base;
  return 0;
}

int raspi4b_unicam_recover_close(struct raspi4b_unicam_s *unicam)
{
  memset(unicam, 0, sizeof(*unicam));
  return 0;
}

int raspi4b_camera_probe_configure(
  struct raspi4b_camera_probe_s *camera,
  enum bcm2835_camera_sensor_mode_e mode)
{
  event(EV_PROBE_CONFIGURE);
  camera->sensor.configured = true;
  camera->sensor.streaming = false;
  camera->sensor.fault = false;
  camera->sensor.mode = mode;
  return 0;
}

int raspi4b_unicam_irq_initialize(
  struct raspi4b_unicam_irq_s *binding,
  struct raspi4b_unicam_s *unicam, uint32_t event_mask)
{
  event(EV_IRQ_INIT);
  memset(binding, 0, sizeof(*binding));
  binding->irq.identity = &binding->irq;
  binding->irq.ready = true;
  binding->irq.base = unicam->native.base;
  binding->irq.event_mask = event_mask;
  return 0;
}

int bcm2835_unicam_stream_initialize(
  struct bcm2835_unicam_stream_s *stream,
  const struct bcm2835_unicam_stream_config_s *config)
{
  event(EV_STREAM_INIT);
  memset(stream, 0, sizeof(*stream));
  stream->identity = stream;
  stream->device = config->device;
  stream->irq = config->irq;
  stream->pool = config->pool;
  stream->dummy_cpu = config->dummy_cpu;
  stream->dummy_dma = config->dummy_dma;
  stream->frame_bytes = config->pool->mode.stride * config->pool->mode.height;
  stream->ready = true;
  return 0;
}

int bcm2835_unicam_stream_start(struct bcm2835_unicam_stream_s *stream)
{
  event(EV_STREAM_START);
  if (g_fail_stream_start)
    {
      stream->fault = true;
      return -EIO;
    }
  stream->active = true;
  stream->current_real = true;
  return 0;
}

void bcm2835_unicam_irq_set_notify(
  struct bcm2835_unicam_irq_s *session,
  void (*notify)(void *context, uint32_t events), void *context)
{
  assert(session != NULL && session->identity == session);
  session->notify = notify;
  session->notify_context = notify == NULL ? NULL : context;
  g_irq_notify = notify;
  g_irq_notify_context = notify == NULL ? NULL : context;
}

uint32_t bcm2835_unicam_irq_take(struct bcm2835_unicam_irq_s *irq, uint32_t mask)
{
  (void)irq;
  uint32_t events = g_pending_events & mask;

  g_take_calls++;
  g_pending_events &= ~events;
  return events;
}

int bcm2835_unicam_stream_service(
  struct bcm2835_unicam_stream_s *stream, uint32_t events)
{
  unsigned int index;

  assert((events & BCM2835_UNICAM_IRQ_FE) != 0);
  g_service_calls++;
  if (g_fail_service)
    {
      stream->fault = true;
      return -EIO;
    }
  assert(g_produce_ready);
  if (stream->pool->capturing < 0)
    {
      assert(bcm2835_camera_buffer_pool_acquire_capture(stream->pool, &index) == 0);
    }
  assert(bcm2835_camera_buffer_pool_complete_capture(stream->pool, &index) == 0);
  return 0;
}

int bcm2835_unicam_stream_stop_irq(struct bcm2835_unicam_stream_s *stream)
{
  event(EV_STREAM_STOP_IRQ);
  assert(stream->active);
  if (g_fail_close)
    {
      return -EIO;
    }
  stream->active = false;
  stream->irq->active = false;
  stream->irq->attached = false;
  return 0;
}

int bcm2835_unicam_irq_recover_close(struct bcm2835_unicam_irq_s *irq)
{
  event(EV_IRQ_RECOVER);
  g_irq_notify = NULL;
  g_irq_notify_context = NULL;
  g_pending_events = 0;
  irq->active = false;
  irq->attached = false;
  irq->fault = false;
  memset(irq, 0, sizeof(*irq));
  return 0;
}

int bcm2835_unicam_stream_abort(struct bcm2835_unicam_stream_s *stream)
{
  event(EV_STREAM_ABORT);
  assert(!stream->device->active);
  if (stream->pool->queued >= 0)
    {
      assert(bcm2835_camera_buffer_pool_abort_next(stream->pool) == 0);
    }
  if (stream->pool->capturing >= 0)
    {
      assert(bcm2835_camera_buffer_pool_abort_capture(stream->pool) == 0);
    }
  memset(stream, 0, sizeof(*stream));
  return 0;
}

static void model_reset(void)
{
  g_event_count = 0;
  g_produce_ready = true;
  g_fail_sensor_on = false;
  g_fail_stream_start = false;
  g_fail_close = false;
  g_fail_service = false;
  g_fail_sem_init = false;
  g_fail_work_queue = false;
  g_run_work_on_wait = true;
  g_take_calls = 0;
  g_service_calls = 0;
  g_work_queue_calls = 0;
  g_work_cancel_calls = 0;
  g_sem_init_calls = 0;
  g_sem_destroy_calls = 0;
  g_tickwait_calls = 0;
  g_last_tickwait = 0;
  g_pending_events = 0;
  g_queued_work = NULL;
  g_irq_notify = NULL;
  g_irq_notify_context = NULL;
}

static void setup_fixture(struct raspi4b_camera_probe_s *camera,
                          struct raspi4b_unicam_s *unicam,
                          struct bcm2835_camera_buffer_pool_s *pool)
{
  const struct bcm2835_camera_sensor_mode_s *mode;
  struct bcm2835_camera_buffer_config_s config;

  assert(bcm2835_camera_sensor_mode(BCM2835_CAMERA_SENSOR_OV5647,
                                    &mode) == 0);
  memset(camera, 0, sizeof(*camera));
  camera->identity = camera;
  camera->ready = true;
  camera->identified = true;
  camera->resources.type = BCM2835_CAMERA_SENSOR_OV5647;
  camera->sensor.identity = &camera->sensor;
  camera->sensor.ready = true;
  camera->sensor.identified = true;
  camera->sensor.configured = true;
  camera->sensor.type = BCM2835_CAMERA_SENSOR_OV5647;
  camera->sensor.mode = BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10;
  memset(unicam, 0, sizeof(*unicam));
  unicam->identity = unicam;
  unicam->ready = true;
  unicam->csi_index = 0u;
  unicam->irq = 134u;
  unicam->native.identity = &unicam->native;
  unicam->native.ready = true;
  unicam->native.base = 0x1000u;
  memset(pool, 0, sizeof(*pool));
  config.cpu_base = 0x90000000u;
  config.dma_base = 0x10000000u;
  config.workspace_size = (size_t)mode->stride * mode->height * 3u;
  config.mode = mode;
  config.count = 3u;
  assert(bcm2835_camera_buffer_pool_initialize(pool, &config) == 0);
}

static void setup(struct raspi4b_camera_probe_s *camera,
                  struct raspi4b_unicam_s *unicam,
                  struct bcm2835_camera_buffer_pool_s *pool,
                  struct raspi4b_camera_capture_dev_s *binding)
{
  setup_fixture(camera, unicam, pool);
  memset(binding, 0, sizeof(*binding));
  assert(raspi4b_camera_capture_dev_stream_initialize(
    binding, camera, unicam, pool, 0x90000300u, 0x10000300u) == 0);
}

static void test_stream_initialize_and_continuous_read(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct bcm2835_camera_buffer_pool_s pool;
  struct raspi4b_camera_capture_dev_s binding;
  struct bcm2835_camera_capture_dev_frame_s frame;
  const struct bcm2835_camera_capture_dev_ops_s *ops =
    raspi4b_camera_capture_dev_ops();

  model_reset();
  memset(&binding, 0, sizeof(binding));
  setup(&camera, &unicam, &pool, &binding);
  assert(raspi4b_camera_capture_dev_stream_initialize(
    &binding, &camera, &unicam, &pool, 3u, 0x10000300u) == -EINVAL);
  assert(binding.identity != NULL);
  g_event_count = 0;
  assert(ops->frame(&binding, 5, &frame) == 0);
  assert(binding.stream_started && binding.capture.active &&
         binding.capture.sensor_streaming && binding.user_index == 0 &&
         frame.cpu_address == pool.buffers[0].cpu_address &&
         frame.size_bytes == 128u);
  assert(g_work_queue_calls == 1u && g_take_calls == 3u &&
         g_service_calls == 1u && g_tickwait_calls == 1u &&
         g_last_tickwait == USEC2TICK(5u) && !binding.work_queued &&
         binding.stream_waiters == 0u && g_sem_init_calls == 1u &&
         ops->ready(&binding) == 1);
  assert(g_event_count == 5u && g_events[0] == EV_RECEIVER_START &&
         g_events[1] == EV_IRQ_INIT && g_events[2] == EV_STREAM_INIT &&
         g_events[3] == EV_STREAM_START &&
         g_events[4] == EV_SENSOR_START);
  assert(ops->release(&binding) == 0 && binding.user_index == -1 &&
         binding.capture.active && binding.stream_started &&
         ops->ready(&binding) == 0);
  g_event_count = 0;
  deliver_irq(BCM2835_UNICAM_IRQ_FE);
  assert(binding.work_queued && g_queued_work == &binding.stream_work);
  assert(ops->frame(&binding, 5, &frame) == 0);
  assert(binding.user_index == 1 && pool.buffers[1].state ==
         BCM2835_CAMERA_BUFFER_USER && g_event_count == 0u &&
         g_work_queue_calls == 2u && g_take_calls == 6u &&
         g_service_calls == 2u && g_tickwait_calls == 2u);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == -EBUSY);
  assert(ops->release(&binding) == 0);
  deliver_irq(BCM2835_UNICAM_IRQ_FE);
  deliver_irq(BCM2835_UNICAM_IRQ_FS);
  assert(binding.work_queued && g_work_queue_calls == 3u &&
         g_pending_events ==
           (BCM2835_UNICAM_IRQ_FE | BCM2835_UNICAM_IRQ_FS));
  run_queued_work();
  assert(!binding.work_queued && g_pending_events == 0u &&
         g_service_calls == 3u && ops->ready(&binding) == 1);
  assert(raspi4b_camera_capture_dev_close(&binding) == 0);
  assert(g_event_count == 3u && g_events[0] == EV_STREAM_STOP_IRQ &&
         g_events[1] == EV_SENSOR_STOP &&
         g_events[2] == EV_STREAM_ABORT &&
         !binding.capture.active && binding.stream.identity == NULL &&
         g_irq_notify == NULL && !binding.work_queued);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0 &&
         binding.identity == NULL && g_sem_destroy_calls == 1u &&
         g_work_cancel_calls >= 2u);
  g_scenarios++;
}

static void test_timeout_recovery_and_failures(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct bcm2835_camera_buffer_pool_s pool;
  struct raspi4b_camera_capture_dev_s binding;
  struct bcm2835_camera_capture_dev_frame_s frame;
  const struct bcm2835_camera_capture_dev_ops_s *ops =
    raspi4b_camera_capture_dev_ops();

  model_reset();
  memset(&binding, 0, sizeof(binding));
  setup(&camera, &unicam, &pool, &binding);
  assert(ops->release(&binding) == -EINVAL);
  g_produce_ready = false;
  assert(ops->frame(&binding, 3, &frame) == -ETIMEDOUT);
  assert(binding.fault && binding.stream_started && binding.capture.active &&
         binding.stream_error == -ETIMEDOUT && g_take_calls == 0u &&
         g_work_queue_calls == 0u && g_tickwait_calls == 1u &&
         g_last_tickwait == USEC2TICK(3u));
  assert(raspi4b_camera_capture_dev_close(&binding) == -EUCLEAN);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == -EUCLEAN);
  g_event_count = 0;
  assert(ops->recover(&binding) == 0 && !binding.fault &&
         !binding.stream_started && binding.stream.identity == NULL &&
         binding.irq.irq.identity == NULL && binding.capture.identity ==
         &binding.capture && !binding.capture.active &&
         camera.sensor.configured && unicam.ready);
  assert(g_events[0] == EV_IRQ_RECOVER &&
         g_events[1] == EV_CAPTURE_RECOVER &&
         g_events[2] == EV_STREAM_ABORT &&
         g_events[3] == EV_UNICAM_INIT &&
         g_events[4] == EV_PROBE_CONFIGURE &&
         g_events[5] == EV_CAPTURE_INIT);
  g_produce_ready = true;
  assert(ops->frame(&binding, 3, &frame) == 0 &&
         ops->release(&binding) == 0);
  assert(raspi4b_camera_capture_dev_close(&binding) == 0);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0);

  model_reset();
  memset(&binding, 0, sizeof(binding));
  setup(&camera, &unicam, &pool, &binding);
  g_fail_sensor_on = true;
  assert(ops->frame(&binding, 3, &frame) == -EIO);
  assert(binding.fault && !binding.capture.active &&
         binding.stream_started && !binding.work_queued &&
         g_work_queue_calls == 0u);
  assert(ops->recover(&binding) == 0);
  assert(raspi4b_camera_capture_dev_close(&binding) == 0);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0);

  model_reset();
  memset(&binding, 0, sizeof(binding));
  setup(&camera, &unicam, &pool, &binding);
  g_fail_stream_start = true;
  assert(ops->frame(&binding, 3, &frame) == -EIO);
  assert(binding.fault && !binding.stream_started);
  assert(ops->recover(&binding) == 0);
  assert(raspi4b_camera_capture_dev_close(&binding) == 0);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0);

  model_reset();
  memset(&binding, 0, sizeof(binding));
  setup(&camera, &unicam, &pool, &binding);
  assert(ops->frame(&binding, 3, &frame) == 0);
  assert(ops->release(&binding) == 0);
  g_fail_service = true;
  deliver_irq(BCM2835_UNICAM_IRQ_FE);
  assert(ops->frame(&binding, 3, &frame) == -EIO);
  assert(binding.fault && binding.stream_error == -EIO &&
         ops->ready(&binding) == -EIO && !binding.work_queued);
  assert(ops->recover(&binding) == 0);
  assert(raspi4b_camera_capture_dev_close(&binding) == 0);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0);

  model_reset();
  memset(&binding, 0, sizeof(binding));
  setup(&camera, &unicam, &pool, &binding);
  g_fail_close = true;
  assert(ops->frame(&binding, 3, &frame) == 0);
  assert(ops->release(&binding) == 0);
  assert(raspi4b_camera_capture_dev_close(&binding) == -EIO);
  assert(binding.fault && binding.stream_error == -EIO &&
         g_irq_notify == NULL && !binding.work_queued);
  assert(ops->recover(&binding) == 0);
  assert(raspi4b_camera_capture_dev_close(&binding) == 0);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0);
  g_scenarios++;
}

static void test_work_init_failure_and_cancellation(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct bcm2835_camera_buffer_pool_s pool;
  struct raspi4b_camera_capture_dev_s binding;
  struct bcm2835_camera_capture_dev_frame_s frame;
  const struct bcm2835_camera_capture_dev_ops_s *ops =
    raspi4b_camera_capture_dev_ops();

  model_reset();
  setup_fixture(&camera, &unicam, &pool);
  memset(&binding, 0, sizeof(binding));
  g_fail_sem_init = true;
  assert(raspi4b_camera_capture_dev_stream_initialize(
    &binding, &camera, &unicam, &pool, 0x90000300u, 0x10000300u) == -EIO);
  assert(binding.identity == NULL && g_sem_init_calls == 1u &&
         g_sem_destroy_calls == 0u);
  g_fail_sem_init = false;
  assert(raspi4b_camera_capture_dev_stream_initialize(
    &binding, &camera, &unicam, &pool, 0x90000300u, 0x10000300u) == 0);
  assert(g_sem_init_calls == 2u && raspi4b_camera_capture_dev_close(&binding) == 0);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0 &&
         g_sem_destroy_calls == 1u);

  model_reset();
  memset(&binding, 0, sizeof(binding));
  setup(&camera, &unicam, &pool, &binding);
  g_fail_work_queue = true;
  assert(ops->frame(&binding, 3, &frame) == -EIO);
  assert(binding.fault && binding.stream_error == -EIO &&
         binding.stream_started && !binding.work_queued &&
         g_queued_work == NULL && g_pending_events ==
           BCM2835_UNICAM_IRQ_FE && g_service_calls == 0u &&
         g_tickwait_calls == 0u);
  g_fail_work_queue = false;
  assert(ops->recover(&binding) == 0);
  assert(raspi4b_camera_capture_dev_close(&binding) == 0);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0);

  model_reset();
  memset(&binding, 0, sizeof(binding));
  setup(&camera, &unicam, &pool, &binding);
  g_run_work_on_wait = false;
  assert(ops->frame(&binding, 3, &frame) == -ETIMEDOUT);
  assert(binding.fault && binding.stream_error == -ETIMEDOUT &&
         binding.work_queued && g_queued_work == &binding.stream_work &&
         g_pending_events == BCM2835_UNICAM_IRQ_FE &&
         g_service_calls == 0u && g_work_queue_calls == 1u);
  assert(ops->recover(&binding) == 0);
  assert(g_queued_work == NULL && !binding.work_queued &&
         g_work_cancel_calls == 1u && g_service_calls == 0u &&
         g_pending_events == 0u);
  g_run_work_on_wait = true;
  assert(ops->frame(&binding, 3, &frame) == 0 &&
         ops->release(&binding) == 0 && g_service_calls == 1u);
  assert(raspi4b_camera_capture_dev_close(&binding) == 0);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0 &&
         g_sem_destroy_calls == 1u);
  g_scenarios++;
}

int main(void)
{
  test_stream_initialize_and_continuous_read();
  test_timeout_recovery_and_failures();
  test_work_init_failure_and_cancellation();
  printf("Pi 4B continuous capture binding tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
