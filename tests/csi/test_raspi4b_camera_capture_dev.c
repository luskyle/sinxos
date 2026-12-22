// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_camera_capture_dev.h"

static unsigned int g_scenarios;
static unsigned int g_events[32];
static unsigned int g_event_count;
static bool g_fail_unicam_start;
static bool g_fail_unicam_wait;
static bool g_fail_unicam_stop;
static bool g_fail_unicam_recover;
static bool g_fail_unicam_initialize;
static bool g_fail_sensor_on;
static bool g_fail_sensor_off;
static bool g_fail_sensor_recover;
static bool g_fail_probe_configure;
static bool g_probe_configure_faults_sensor;
static unsigned int g_sensor_on_calls;
static unsigned int g_probe_configure_calls;
static struct bcm2835_unicam_frame_s g_frame;

enum event_e
{
  EVENT_UNICAM_START,
  EVENT_UNICAM_WAIT,
  EVENT_UNICAM_STOP,
  EVENT_UNICAM_RECOVER,
  EVENT_UNICAM_INITIALIZE,
  EVENT_SENSOR_ON,
  EVENT_SENSOR_OFF,
  EVENT_SENSOR_RECOVER,
  EVENT_PROBE_CONFIGURE
};

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

int bcm2835_camera_sensor_mode(
  enum bcm2835_camera_sensor_type_e type,
  const struct bcm2835_camera_sensor_mode_s **mode)
{
  static const struct bcm2835_camera_sensor_mode_s imx =
    {
      BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10,
      BCM2835_CAMERA_SENSOR_IMX219, 1640u, 1232u, 3296u, 2u, 0x2bu,
      BCM2835_UNICAM_UNPACK_10, BCM2835_UNICAM_PACK_16, true
    };
  static const struct bcm2835_camera_sensor_mode_s ov =
    {
      BCM2835_CAMERA_SENSOR_MODE_OV5647_640X480_RAW10,
      BCM2835_CAMERA_SENSOR_OV5647, 640u, 480u, 1280u, 2u, 0x2bu,
      BCM2835_UNICAM_UNPACK_10, BCM2835_UNICAM_PACK_16, true
    };

  if (type == BCM2835_CAMERA_SENSOR_IMX219)
    {
      *mode = &imx;
      return 0;
    }
  if (type == BCM2835_CAMERA_SENSOR_OV5647)
    {
      *mode = &ov;
      return 0;
    }
  return -ENODEV;
}

int bcm2835_camera_sensor_set_stream(struct bcm2835_camera_sensor_s *sensor,
                                     bool enabled)
{
  event(enabled ? EVENT_SENSOR_ON : EVENT_SENSOR_OFF);
  if (enabled)
    {
      g_sensor_on_calls++;
    }
  if ((enabled && g_fail_sensor_on) || (!enabled && g_fail_sensor_off))
    {
      sensor->fault = true;
      return -EIO;
    }
  sensor->streaming = enabled;
  return 0;
}

int bcm2835_camera_sensor_recover_stream_off(
  struct bcm2835_camera_sensor_s *sensor)
{
  event(EVENT_SENSOR_RECOVER);
  if (g_fail_sensor_recover)
    {
      sensor->fault = true;
      return -EIO;
    }
  sensor->streaming = false;
  sensor->configured = false;
  sensor->fault = false;
  sensor->mode = BCM2835_CAMERA_SENSOR_MODE_NONE;
  return 0;
}

int raspi4b_camera_probe_configure(
  struct raspi4b_camera_probe_s *camera,
  enum bcm2835_camera_sensor_mode_e mode)
{
  event(EVENT_PROBE_CONFIGURE);
  g_probe_configure_calls++;
  if (g_fail_probe_configure)
    {
      if (g_probe_configure_faults_sensor)
        {
          camera->sensor.fault = true;
        }
      return -EIO;
    }
  camera->sensor.mode = mode;
  camera->sensor.configured = true;
  camera->sensor.streaming = false;
  camera->sensor.fault = false;
  return 0;
}

int raspi4b_unicam_initialize(struct raspi4b_unicam_s *unicam,
                              unsigned int csi_index)
{
  event(EVENT_UNICAM_INITIALIZE);
  if (g_fail_unicam_initialize)
    {
      return -EIO;
    }
  memset(unicam, 0, sizeof(*unicam));
  unicam->identity = unicam;
  unicam->csi_index = csi_index;
  unicam->ready = true;
  return 0;
}

int raspi4b_unicam_start(struct raspi4b_unicam_s *unicam,
                         const struct bcm2835_unicam_capture_config_s *config)
{
  (void)unicam;
  (void)config;
  event(EVENT_UNICAM_START);
  return g_fail_unicam_start ? -EIO : 0;
}

int raspi4b_unicam_wait(struct raspi4b_unicam_s *unicam,
                        unsigned int poll_limit,
                        struct bcm2835_unicam_frame_s *frame)
{
  (void)poll_limit;
  event(EVENT_UNICAM_WAIT);
  if (g_fail_unicam_wait)
    {
      unicam->device.fault = true;
      return -EIO;
    }
  *frame = g_frame;
  return 0;
}

int raspi4b_unicam_stop(struct raspi4b_unicam_s *unicam)
{
  (void)unicam;
  event(EVENT_UNICAM_STOP);
  return g_fail_unicam_stop ? -EIO : 0;
}

int raspi4b_unicam_recover_close(struct raspi4b_unicam_s *unicam)
{
  event(EVENT_UNICAM_RECOVER);
  if (g_fail_unicam_recover)
    {
      return -EIO;
    }
  memset(unicam, 0, sizeof(*unicam));
  return 0;
}

static void model_reset(void)
{
  g_event_count = 0;
  g_fail_unicam_start = false;
  g_fail_unicam_wait = false;
  g_fail_unicam_stop = false;
  g_fail_unicam_recover = false;
  g_fail_unicam_initialize = false;
  g_fail_sensor_on = false;
  g_fail_sensor_off = false;
  g_fail_sensor_recover = false;
  g_fail_probe_configure = false;
  g_probe_configure_faults_sensor = false;
  g_sensor_on_calls = 0;
  g_probe_configure_calls = 0;
  memset(&g_frame, 0xa5, sizeof(g_frame));
  g_frame.frame_ready = true;
}

static void initialize_pool(struct bcm2835_camera_buffer_pool_s *pool,
                            unsigned int count)
{
  const struct bcm2835_camera_sensor_mode_s *mode;
  struct bcm2835_camera_buffer_config_s config;

  assert(bcm2835_camera_sensor_mode(BCM2835_CAMERA_SENSOR_OV5647,
                                    &mode) == 0);
  memset(pool, 0, sizeof(*pool));
  config.cpu_base = 0x90000000u;
  config.dma_base = 0x10000000u;
  config.mode = mode;
  config.count = count;
  config.workspace_size = (size_t)mode->stride * mode->height * count;
  assert(bcm2835_camera_buffer_pool_initialize(pool, &config) == 0);
}

static void setup(struct raspi4b_camera_probe_s *camera,
                  struct raspi4b_unicam_s *unicam,
                  struct bcm2835_camera_buffer_pool_s *pool)
{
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
  initialize_pool(pool, 3u);
}

static void initialize_binding(struct raspi4b_camera_capture_dev_s *binding,
                               struct raspi4b_camera_probe_s *camera,
                               struct raspi4b_unicam_s *unicam,
                               struct bcm2835_camera_buffer_pool_s *pool)
{
  memset(binding, 0, sizeof(*binding));
  assert(raspi4b_camera_capture_dev_initialize(
    binding, camera, unicam, pool) == 0);
  assert(binding->ready && !binding->fault && binding->user_index == -1 &&
         binding->capture.identity == &binding->capture);
}

static void test_initialize_and_uninitialize(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct bcm2835_camera_buffer_pool_s pool;
  struct raspi4b_camera_capture_dev_s binding;

  model_reset();
  setup(&camera, &unicam, &pool);
  assert(raspi4b_camera_capture_dev_ops() != NULL &&
         raspi4b_camera_capture_dev_ops()->frame != NULL &&
         raspi4b_camera_capture_dev_ops()->release != NULL &&
         raspi4b_camera_capture_dev_ops()->recover != NULL);
  memset(&binding, 0, sizeof(binding));
  assert(raspi4b_camera_capture_dev_initialize(
    NULL, &camera, &unicam, &pool) == -EINVAL);
  assert(raspi4b_camera_capture_dev_initialize(
    &binding, NULL, &unicam, &pool) == -EINVAL);
  assert(raspi4b_camera_capture_dev_initialize(
    &binding, &camera, NULL, &pool) == -EINVAL);
  assert(raspi4b_camera_capture_dev_initialize(
    &binding, &camera, &unicam, NULL) == -EINVAL);
  camera.sensor.configured = false;
  assert(raspi4b_camera_capture_dev_initialize(
    &binding, &camera, &unicam, &pool) == -EINVAL);
  camera.sensor.configured = true;
  unicam.csi_index = 2u;
  assert(raspi4b_camera_capture_dev_initialize(
    &binding, &camera, &unicam, &pool) == -EINVAL);
  unicam.csi_index = 1u;
  assert(raspi4b_camera_capture_dev_initialize(
    &binding, &camera, &unicam, &pool) == 0);
  assert(binding.csi_index == 1u);
  assert(raspi4b_camera_capture_dev_initialize(
    &binding, &camera, &unicam, &pool) == -EINVAL);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0 &&
         binding.identity == NULL);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == -ENODEV);
  assert(g_event_count == 0u);
  g_scenarios++;
}

static void test_frame_release_cycle(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct bcm2835_camera_buffer_pool_s pool;
  struct raspi4b_camera_capture_dev_s binding;
  struct bcm2835_camera_capture_dev_frame_s frame;
  const struct bcm2835_camera_capture_dev_ops_s *ops = NULL;

  model_reset();
  setup(&camera, &unicam, &pool);
  initialize_binding(&binding, &camera, &unicam, &pool);
  ops = raspi4b_camera_capture_dev_ops();
  assert(ops->frame(&binding, 0, &frame) == -EINVAL);
  assert(ops->frame(&binding, 1, NULL) == -EINVAL);
  assert(ops->release(&binding) == -EINVAL);
  assert(ops->frame(&binding, 77, &frame) == 0);
  assert(frame.cpu_address == pool.buffers[0].cpu_address &&
         frame.size_bytes == 1280u * 480u);
  assert(binding.user_index == 0 &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_USER &&
         !binding.capture.active && !camera.sensor.streaming);
  assert(g_event_count == 5u && g_events[0] == EVENT_UNICAM_START &&
         g_events[1] == EVENT_SENSOR_ON &&
         g_events[2] == EVENT_UNICAM_WAIT &&
         g_events[3] == EVENT_SENSOR_OFF &&
         g_events[4] == EVENT_UNICAM_STOP);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == -EBUSY);
  assert(ops->release(&binding) == 0 && binding.user_index == -1);
  assert(pool.buffers[0].state == BCM2835_CAMERA_BUFFER_FREE);
  assert(ops->frame(&binding, 8, &frame) == 0 && binding.user_index == 1 &&
         frame.cpu_address == pool.buffers[1].cpu_address);
  assert(ops->release(&binding) == 0);
  assert(raspi4b_camera_capture_dev_uninitialize(&binding) == 0);
  g_scenarios++;
}

static void test_start_wait_failures_and_retry(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct bcm2835_camera_buffer_pool_s pool;
  struct raspi4b_camera_capture_dev_s binding;
  struct bcm2835_camera_capture_dev_frame_s frame;
  const struct bcm2835_camera_capture_dev_ops_s *ops;

  model_reset();
  setup(&camera, &unicam, &pool);
  initialize_binding(&binding, &camera, &unicam, &pool);
  ops = raspi4b_camera_capture_dev_ops();
  g_fail_unicam_start = true;
  assert(ops->frame(&binding, 5, &frame) == -EIO);
  assert(binding.fault && binding.capture.fault &&
         binding.capture.pool == &pool && pool.capturing == 0 &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_CAPTURE);
  g_event_count = 0;
  g_fail_unicam_start = false;
  assert(ops->recover(&binding) == 0);
  assert(!binding.fault && !binding.capture.fault &&
         binding.capture.identity == &binding.capture &&
         binding.csi_index == 0u && binding.user_index == -1 &&
         pool.capturing == -1 &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_FREE &&
         camera.sensor.configured && unicam.ready);
  assert(g_event_count == 4u && g_events[0] == EVENT_SENSOR_RECOVER &&
         g_events[1] == EVENT_UNICAM_RECOVER &&
         g_events[2] == EVENT_UNICAM_INITIALIZE &&
         g_events[3] == EVENT_PROBE_CONFIGURE);
  assert(ops->frame(&binding, 5, &frame) == 0);
  assert(ops->release(&binding) == 0);

  model_reset();
  setup(&camera, &unicam, &pool);
  initialize_binding(&binding, &camera, &unicam, &pool);
  g_fail_unicam_wait = true;
  assert(ops->frame(&binding, 5, &frame) == -EIO);
  assert(binding.fault && binding.capture.fault &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_CAPTURE);
  g_fail_unicam_wait = false;
  assert(ops->recover(&binding) == 0);
  assert(pool.buffers[0].state == BCM2835_CAMERA_BUFFER_FREE &&
         pool.capturing == -1 && !binding.fault);
  g_scenarios++;
}

static void test_stop_failure_releases_user_after_recovery(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct bcm2835_camera_buffer_pool_s pool;
  struct raspi4b_camera_capture_dev_s binding;
  struct bcm2835_camera_capture_dev_frame_s frame;
  const struct bcm2835_camera_capture_dev_ops_s *ops;

  model_reset();
  setup(&camera, &unicam, &pool);
  initialize_binding(&binding, &camera, &unicam, &pool);
  ops = raspi4b_camera_capture_dev_ops();
  g_fail_unicam_stop = true;
  assert(ops->frame(&binding, 5, &frame) == -EIO);
  assert(binding.fault && binding.user_index == 0 &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_USER &&
         binding.capture.fault && binding.capture.active &&
         binding.capture.pool == NULL);
  g_fail_unicam_stop = false;
  g_event_count = 0;
  assert(ops->recover(&binding) == 0);
  assert(!binding.fault && binding.user_index == -1 &&
         !binding.capture.active && !binding.capture.fault &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_FREE &&
         pool.capturing == -1 && camera.sensor.configured && unicam.ready);
  assert(g_event_count == 4u && g_events[0] == EVENT_SENSOR_RECOVER &&
         g_events[1] == EVENT_UNICAM_RECOVER &&
         g_events[2] == EVENT_UNICAM_INITIALIZE &&
         g_events[3] == EVENT_PROBE_CONFIGURE);
  g_scenarios++;
}

static void test_partial_and_reinit_failures(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct bcm2835_camera_buffer_pool_s pool;
  struct raspi4b_camera_capture_dev_s binding;
  struct bcm2835_camera_capture_dev_frame_s frame;
  const struct bcm2835_camera_capture_dev_ops_s *ops;

  model_reset();
  setup(&camera, &unicam, &pool);
  initialize_binding(&binding, &camera, &unicam, &pool);
  ops = raspi4b_camera_capture_dev_ops();
  g_fail_unicam_start = true;
  assert(ops->frame(&binding, 4, &frame) == -EIO);
  g_fail_unicam_start = false;
  pool.capturing = 1;
  assert(ops->recover(&binding) == -EUCLEAN);
  assert(binding.fault && binding.capture.identity == &binding.capture &&
         !unicam.ready && pool.capturing == 1);
  pool.capturing = 0;
  g_event_count = 0;
  assert(ops->recover(&binding) == 0);
  assert(!binding.fault && pool.capturing == -1 &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_FREE &&
         binding.capture.identity == &binding.capture &&
         g_event_count == 3u && g_events[0] == EVENT_SENSOR_RECOVER &&
         g_events[1] == EVENT_UNICAM_INITIALIZE &&
         g_events[2] == EVENT_PROBE_CONFIGURE);

  model_reset();
  setup(&camera, &unicam, &pool);
  initialize_binding(&binding, &camera, &unicam, &pool);
  g_fail_unicam_start = true;
  assert(ops->frame(&binding, 4, &frame) == -EIO);
  g_fail_unicam_start = false;
  g_fail_unicam_initialize = true;
  assert(ops->recover(&binding) == -EIO);
  assert(binding.fault && binding.capture.identity == NULL &&
         !unicam.ready && pool.buffers[0].state == BCM2835_CAMERA_BUFFER_FREE &&
         !camera.sensor.configured);
  g_fail_unicam_initialize = false;
  assert(ops->recover(&binding) == 0);
  assert(!binding.fault && unicam.ready && camera.sensor.configured &&
         binding.capture.identity == &binding.capture);

  model_reset();
  setup(&camera, &unicam, &pool);
  initialize_binding(&binding, &camera, &unicam, &pool);
  g_fail_unicam_start = true;
  assert(ops->frame(&binding, 4, &frame) == -EIO);
  g_fail_unicam_start = false;
  g_fail_probe_configure = true;
  g_probe_configure_faults_sensor = true;
  assert(ops->recover(&binding) == -EIO);
  assert(binding.fault && binding.capture.identity == NULL && unicam.ready &&
         camera.sensor.fault && !camera.sensor.configured);
  g_fail_probe_configure = false;
  g_probe_configure_faults_sensor = false;
  g_event_count = 0;
  assert(ops->recover(&binding) == 0);
  assert(!binding.fault && camera.sensor.configured &&
         binding.capture.identity == &binding.capture &&
         g_event_count == 2u && g_events[0] == EVENT_SENSOR_RECOVER &&
         g_events[1] == EVENT_PROBE_CONFIGURE);
  g_scenarios++;
}

int main(void)
{
  test_initialize_and_uninitialize();
  test_frame_release_cycle();
  test_start_wait_failures_and_retry();
  test_stop_failure_releases_user_after_recovery();
  test_partial_and_reinit_failures();
  printf("Pi 4B camera capture device binding tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
