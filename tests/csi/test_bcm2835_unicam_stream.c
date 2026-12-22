// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2835_unicam_stream.h"

#define BASE ((uintptr_t)0x1000u)
#define CPU_BASE 0x90000000u
#define DMA_BASE 0x10000000u
#define DUMMY_CPU 0x90002000u
#define DUMMY_DMA 0x10002000u

static unsigned int g_scenarios;
static unsigned int g_irq_start;
static unsigned int g_irq_stop;
static unsigned int g_irq_recover;
static unsigned int g_irq_arm;
static uint32_t g_irq_arm_mask;
static bool g_fail_irq_stop;
static unsigned int g_program_calls;
static unsigned int g_promote_calls;
static unsigned int g_complete_calls;
static int g_program_ret;
static int g_complete_ret;
static int g_context;

static const struct bcm2835_unicam_ops_s g_mmio_ops;

bool up_interrupt_context(void)
{
  return false;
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

int bcm2835_unicam_irq_start(struct bcm2835_unicam_irq_s *irq)
{
  assert(irq != NULL && irq->ready && !irq->active && !irq->fault);
  g_irq_start++;
  irq->attached = true;
  irq->active = true;
  return 0;
}

int bcm2835_unicam_irq_arm(struct bcm2835_unicam_irq_s *irq,
                           uint32_t mask)
{
  assert(irq != NULL && irq->active);
  g_irq_arm++;
  g_irq_arm_mask = mask;
  irq->event_mask = mask;
  return 0;
}

int bcm2835_unicam_irq_stop(struct bcm2835_unicam_irq_s *irq)
{
  assert(irq != NULL && irq->active);
  g_irq_stop++;
  if (g_fail_irq_stop)
    {
      return -EIO;
    }
  irq->attached = false;
  irq->active = false;
  return 0;
}

int bcm2835_unicam_irq_recover_close(struct bcm2835_unicam_irq_s *irq)
{
  assert(irq != NULL);
  g_irq_recover++;
  irq->attached = false;
  irq->active = false;
  irq->fault = false;
  return 0;
}

int bcm2835_unicam_device_program_next(
  struct bcm2835_unicam_device_s *device,
  const struct bcm2835_unicam_capture_config_s *config)
{
  assert(device != NULL && config != NULL && device->active);
  g_program_calls++;
  if (g_program_ret < 0)
    {
      if (g_program_ret == -EIO)
        {
          device->fault = true;
        }
      return g_program_ret;
    }
  device->pending_config = *config;
  device->pending_bytes = config->stride * config->height;
  device->pending_rearm = true;
  return 0;
}

int bcm2835_unicam_device_promote_next(
  struct bcm2835_unicam_device_s *device)
{
  assert(device != NULL && device->active && device->pending_rearm);
  g_promote_calls++;
  device->active_config = device->pending_config;
  device->active_bytes = device->pending_bytes;
  device->pending_rearm = false;
  return 0;
}

int bcm2835_unicam_device_complete_frame(
  struct bcm2835_unicam_device_s *device,
  struct bcm2835_unicam_frame_s *frame)
{
  assert(device != NULL && frame != NULL && device->active);
  g_complete_calls++;
  if (g_complete_ret < 0)
    {
      if (g_complete_ret == -EIO)
        {
          device->fault = true;
        }
      return g_complete_ret;
    }
  memset(frame, 0, sizeof(*frame));
  frame->status = 1u << 15;
  frame->expected_bytes = device->active_bytes;
  frame->frame_ready = true;
  return 0;
}

static const struct bcm2835_unicam_ops_s g_mmio_ops =
{
  .read32 = (void *)1,
  .write32 = (void *)1,
  .barrier = (void *)1,
  .relax = (void *)1
};

static void model_reset(void)
{
  g_irq_start = 0;
  g_irq_stop = 0;
  g_irq_recover = 0;
  g_irq_arm = 0;
  g_irq_arm_mask = 0;
  g_fail_irq_stop = false;
  g_program_calls = 0;
  g_promote_calls = 0;
  g_complete_calls = 0;
  g_program_ret = 0;
  g_complete_ret = 0;
}

static void setup(struct bcm2835_unicam_device_s *device,
                  struct bcm2835_unicam_irq_s *irq,
                  struct bcm2835_camera_buffer_pool_s *pool,
                  struct bcm2835_unicam_stream_s *stream,
                  unsigned int count)
{
  const struct bcm2835_camera_sensor_mode_s *mode;
  struct bcm2835_camera_buffer_config_s config;
  unsigned int index;

  assert(bcm2835_camera_sensor_mode(BCM2835_CAMERA_SENSOR_OV5647,
                                    &mode) == 0);
  memset(pool, 0, sizeof(*pool));
  config.cpu_base = CPU_BASE;
  config.dma_base = DMA_BASE;
  config.mode = mode;
  config.count = count;
  config.workspace_size = (size_t)mode->stride * mode->height * count;
  assert(bcm2835_camera_buffer_pool_initialize(pool, &config) == 0);
  assert(bcm2835_camera_buffer_pool_acquire_capture(pool, &index) == 0 &&
         index == 0u);

  memset(device, 0, sizeof(*device));
  device->identity = device;
  device->ready = true;
  device->prepared = true;
  device->core_initialized = true;
  device->active = true;
  device->core.identity = &device->core;
  device->core.ready = true;
  device->core.active = true;
  device->core.owned = true;
  device->core_ops = &g_mmio_ops;
  device->core_context = &g_context;
  device->base = BASE;
  device->active_bytes = mode->stride * mode->height;
  device->active_config.width = mode->width;
  device->active_config.height = mode->height;
  device->active_config.stride = mode->stride;
  device->active_config.data_lanes = mode->data_lanes;
  device->active_config.data_type = mode->data_type;
  device->active_config.unpack = mode->unpack;
  device->active_config.pack = mode->pack;
  device->active_config.clock_continuous = !mode->clock_noncontinuous;
  device->active_config.cpu_address = pool->buffers[0].cpu_address;
  device->active_config.dma_address = pool->buffers[0].dma_address;

  memset(irq, 0, sizeof(*irq));
  irq->identity = irq;
  irq->ready = true;
  irq->mmio = &g_mmio_ops;
  irq->mmio_context = &g_context;
  irq->base = BASE;
  memset(stream, 0, sizeof(*stream));
}

static struct bcm2835_unicam_stream_config_s stream_config(
  struct bcm2835_unicam_device_s *device,
  struct bcm2835_unicam_irq_s *irq,
  struct bcm2835_camera_buffer_pool_s *pool)
{
  return (struct bcm2835_unicam_stream_config_s)
    {
      .device = device,
      .irq = irq,
      .pool = pool,
      .dummy_cpu = DUMMY_CPU,
      .dummy_dma = DUMMY_DMA
    };
}

static void initialize_ok(struct bcm2835_unicam_device_s *device,
                          struct bcm2835_unicam_irq_s *irq,
                          struct bcm2835_camera_buffer_pool_s *pool,
                          struct bcm2835_unicam_stream_s *stream,
                          unsigned int count)
{
  struct bcm2835_unicam_stream_config_s config;

  model_reset();
  setup(device, irq, pool, stream, count);
  config = stream_config(device, irq, pool);
  assert(bcm2835_unicam_stream_initialize(stream, &config) == 0);
  assert(stream->ready && !stream->active && !stream->fault &&
         stream->current_real && !stream->pending_real);
}

static void drain_pool(struct bcm2835_camera_buffer_pool_s *pool)
{
  unsigned int index;

  while (pool->ready_count != 0)
    {
      assert(bcm2835_camera_buffer_pool_take_ready(pool, &index) == 0);
      assert(bcm2835_camera_buffer_pool_release(pool, index) == 0);
    }
}

static void test_validation(void)
{
  struct bcm2835_unicam_device_s device;
  struct bcm2835_unicam_irq_s irq;
  struct bcm2835_camera_buffer_pool_s pool;
  struct bcm2835_unicam_stream_s stream;
  struct bcm2835_unicam_stream_config_s config;

  model_reset();
  setup(&device, &irq, &pool, &stream, 2u);
  config = stream_config(&device, &irq, &pool);
  assert(bcm2835_unicam_stream_initialize(NULL, &config) == -EINVAL);
  assert(bcm2835_unicam_stream_initialize(&stream, NULL) == -EINVAL);
  config.device = NULL;
  assert(bcm2835_unicam_stream_initialize(&stream, &config) == -EINVAL);
  config = stream_config(&device, &irq, &pool);
  config.dummy_dma++;
  assert(bcm2835_unicam_stream_initialize(&stream, &config) == -EINVAL);
  config = stream_config(&device, &irq, &pool);
  config.dummy_cpu = UINTPTR_MAX - 4u;
  assert(bcm2835_unicam_stream_initialize(&stream, &config) == -EINVAL);
  config = stream_config(&device, &irq, &pool);
  device.active_config.dma_address += 32u;
  assert(bcm2835_unicam_stream_initialize(&stream, &config) == -EINVAL);
  device.active_config.dma_address = pool.buffers[0].dma_address;
  assert(bcm2835_unicam_stream_initialize(&stream, &config) == 0);
  assert(bcm2835_unicam_stream_initialize(&stream, &config) == -EBUSY);
  assert(bcm2835_unicam_stream_start(NULL) == -EINVAL);
  assert(bcm2835_unicam_stream_service(&stream, 0) == -EINVAL);
  assert(bcm2835_unicam_stream_stop_irq(&stream) == -ENODEV);
  assert(bcm2835_unicam_stream_abort(&stream) == -EBUSY);
  g_scenarios++;
}

static void test_continuous_cycle_and_dummy(void)
{
  struct bcm2835_unicam_device_s device;
  struct bcm2835_unicam_irq_s irq;
  struct bcm2835_camera_buffer_pool_s pool;
  struct bcm2835_unicam_stream_s stream;
  unsigned int released;

  initialize_ok(&device, &irq, &pool, &stream, 3u);
  assert(bcm2835_unicam_stream_abort(&stream) == -EBUSY);
  assert(bcm2835_unicam_stream_start(&stream) == 0);
  assert(g_irq_start == 1u && g_irq_arm == 1u &&
         g_irq_arm_mask == BCM2835_UNICAM_STREAM_EVENTS &&
         irq.active && stream.active);
  assert(bcm2835_unicam_stream_start(&stream) == -EBUSY);

  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FS) == 0);
  assert(g_program_calls == 1u && g_promote_calls == 0u &&
         stream.pending_real && pool.buffers[1].state ==
         BCM2835_CAMERA_BUFFER_QUEUED && pool.queued == 1 &&
         device.pending_config.dma_address == pool.buffers[1].dma_address);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FE) == 0);
  assert(g_complete_calls == 1u && g_promote_calls == 1u &&
         stream.real_frames == 1u && stream.current_real &&
         !stream.pending_real && pool.capturing == 1 && pool.queued == -1 &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_READY &&
         pool.buffers[1].state == BCM2835_CAMERA_BUFFER_CAPTURE &&
         device.active_config.dma_address == pool.buffers[1].dma_address);

  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FS) == 0);
  assert(pool.queued == 2 && stream.pending_real);
  assert(bcm2835_unicam_stream_service(
    &stream, BCM2835_UNICAM_IRQ_FE | BCM2835_UNICAM_IRQ_FS) == 0);
  assert(stream.end_events == 2u && stream.start_events == 3u &&
         stream.real_frames == 2u && stream.current_real &&
         !stream.pending_real && stream.dummy_targets == 1u &&
         device.active_config.dma_address == pool.buffers[2].dma_address &&
         pool.capturing == 2 && pool.queued == -1 &&
         pool.ready_count == 2u);

  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FE) == 0);
  assert(stream.real_frames == 3u && stream.dummy_frames == 0u &&
         !stream.current_real && pool.capturing == -1 &&
         device.active_config.dma_address == DUMMY_DMA &&
         device.active_config.cpu_address == DUMMY_CPU);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FS) == 0);
  assert(stream.dummy_targets == 2u && !stream.pending_real &&
         device.pending_config.dma_address == DUMMY_DMA);

  assert(bcm2835_camera_buffer_pool_take_ready(&pool, &released) == 0 &&
         released == 0u);
  assert(bcm2835_camera_buffer_pool_release(&pool, released) == 0);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FE) == 0);
  assert(stream.dummy_frames == 1u && !stream.current_real);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FS) == 0);
  assert(stream.pending_real && pool.queued == 0 && g_program_calls == 5u);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FE) == 0);
  assert(stream.dummy_frames == 2u && stream.current_real &&
         pool.capturing == 0 && device.active_config.dma_address ==
         pool.buffers[0].dma_address);

  assert(bcm2835_unicam_stream_stop_irq(&stream) == 0);
  assert(g_irq_stop == 1u && !stream.active && !irq.active);
  assert(bcm2835_unicam_stream_abort(&stream) == -EBUSY);
  device.active = false;
  assert(bcm2835_unicam_stream_abort(&stream) == 0 &&
         stream.identity == NULL && pool.capturing == -1 && pool.queued == -1);
  drain_pool(&pool);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);
  g_scenarios++;
}

static void test_faults_and_recovery(void)
{
  struct bcm2835_unicam_device_s device;
  struct bcm2835_unicam_irq_s irq;
  struct bcm2835_camera_buffer_pool_s pool;
  struct bcm2835_unicam_stream_s stream;

  initialize_ok(&device, &irq, &pool, &stream, 3u);
  assert(bcm2835_unicam_stream_start(&stream) == 0);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FE) ==
         -EUCLEAN);
  assert(stream.fault && stream.last_error == -EUCLEAN);
  assert(bcm2835_unicam_stream_stop_irq(&stream) == -EUCLEAN);
  assert(bcm2835_unicam_stream_recover_irq(&stream) == 0 &&
         g_irq_recover == 1u && !stream.active);
  device.active = false;
  assert(bcm2835_unicam_stream_abort(&stream) == 0);

  initialize_ok(&device, &irq, &pool, &stream, 3u);
  assert(bcm2835_unicam_stream_start(&stream) == 0);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FS) == 0);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FS) ==
         -EUCLEAN);
  assert(stream.fault && pool.queued == 1);
  assert(bcm2835_unicam_stream_recover_irq(&stream) == 0);
  device.active = false;
  assert(bcm2835_unicam_stream_abort(&stream) == 0 &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_FREE &&
         pool.buffers[1].state == BCM2835_CAMERA_BUFFER_FREE);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);

  initialize_ok(&device, &irq, &pool, &stream, 3u);
  assert(bcm2835_unicam_stream_start(&stream) == 0);
  g_program_ret = -EIO;
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FS) ==
         -EIO);
  assert(stream.fault && device.fault && pool.queued == 1);
  g_program_ret = 0;
  g_irq_recover = 0;
  assert(bcm2835_unicam_stream_recover_irq(&stream) == 0);
  device.active = false;
  assert(bcm2835_unicam_stream_abort(&stream) == 0 && pool.queued == -1 &&
         pool.capturing == -1);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);

  initialize_ok(&device, &irq, &pool, &stream, 3u);
  assert(bcm2835_unicam_stream_start(&stream) == 0);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FS) == 0);
  g_complete_ret = -EIO;
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FE) ==
         -EIO);
  assert(stream.fault && pool.capturing == 0 && pool.queued == 1 &&
         pool.ready_count == 0u);
  g_complete_ret = 0;
  g_irq_recover = 0;
  assert(bcm2835_unicam_stream_recover_irq(&stream) == 0);
  device.active = false;
  assert(bcm2835_unicam_stream_abort(&stream) == 0 && pool.capturing == -1 &&
         pool.queued == -1);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);

  initialize_ok(&device, &irq, &pool, &stream, 3u);
  assert(bcm2835_unicam_stream_start(&stream) == 0);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_IBOB) ==
         -ENOSPC);
  assert(stream.fault && stream.last_error == -ENOSPC);
  assert(bcm2835_unicam_stream_service(&stream, BCM2835_UNICAM_IRQ_FS) ==
         -EUCLEAN);
  g_irq_recover = 0;
  assert(bcm2835_unicam_stream_recover_irq(&stream) == 0);
  device.active = false;
  assert(bcm2835_unicam_stream_abort(&stream) == 0);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);

  initialize_ok(&device, &irq, &pool, &stream, 3u);
  assert(bcm2835_unicam_stream_start(&stream) == 0);
  g_fail_irq_stop = true;
  assert(bcm2835_unicam_stream_stop_irq(&stream) == -EIO);
  assert(stream.fault && stream.active);
  g_fail_irq_stop = false;
  assert(bcm2835_unicam_stream_recover_irq(&stream) == 0 && !stream.active);
  device.active = false;
  assert(bcm2835_unicam_stream_abort(&stream) == 0);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);
  g_scenarios++;
}

int main(void)
{
  test_validation();
  test_continuous_cycle_and_dummy();
  test_faults_and_recovery();
  printf("BCM2835 Unicam stream queue tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
