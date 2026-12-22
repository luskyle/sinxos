// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_camera_capture.h"

static unsigned int g_scenarios;
static unsigned int g_events[16];
static unsigned int g_event_count;
static bool g_fail_unicam_start;
static bool g_fail_unicam_wait;
static bool g_fail_unicam_stop;
static bool g_fail_unicam_recover;
static bool g_fail_sensor_on;
static bool g_fail_sensor_off;
static bool g_fail_sensor_recover;
static struct bcm2835_unicam_capture_config_s g_config;
static struct bcm2835_unicam_frame_s g_frame;

enum event_e
{
  EVENT_UNICAM_START,
  EVENT_UNICAM_WAIT,
  EVENT_UNICAM_STOP,
  EVENT_UNICAM_RECOVER,
  EVENT_SENSOR_ON,
  EVENT_SENSOR_OFF,
  EVENT_SENSOR_RECOVER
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
  return 0;
}

int raspi4b_unicam_start(struct raspi4b_unicam_s *unicam,
                         const struct bcm2835_unicam_capture_config_s *config)
{
  (void)unicam;
  event(EVENT_UNICAM_START);
  g_config = *config;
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
  g_fail_sensor_on = false;
  g_fail_sensor_off = false;
  g_fail_sensor_recover = false;
  memset(&g_config, 0, sizeof(g_config));
  memset(&g_frame, 0xa5, sizeof(g_frame));
  g_frame.frame_ready = true;
}

static void setup(struct raspi4b_camera_probe_s *camera,
                  struct raspi4b_unicam_s *unicam,
                  struct raspi4b_camera_capture_s *capture)
{
  memset(camera, 0, sizeof(*camera));
  camera->identity = camera;
  camera->ready = true;
  camera->identified = true;
  camera->resources.type = BCM2835_CAMERA_SENSOR_IMX219;
  camera->sensor.identity = &camera->sensor;
  camera->sensor.ready = true;
  camera->sensor.identified = true;
  camera->sensor.configured = true;
  camera->sensor.type = BCM2835_CAMERA_SENSOR_IMX219;
  camera->sensor.mode =
    BCM2835_CAMERA_SENSOR_MODE_IMX219_1640X1232_RAW10;
  memset(unicam, 0, sizeof(*unicam));
  unicam->identity = unicam;
  unicam->ready = true;
  memset(capture, 0, sizeof(*capture));
  assert(raspi4b_camera_capture_initialize(capture, camera, unicam) == 0);
}

static void test_initialize(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct raspi4b_camera_capture_s capture;

  model_reset();
  setup(&camera, &unicam, &capture);
  assert(capture.ready && !capture.active && !capture.fault);
  assert(raspi4b_camera_capture_initialize(&capture, &camera,
                                            &unicam) == -EBUSY);
  camera.sensor.configured = false;
  assert(raspi4b_camera_capture_initialize(&capture, &camera,
                                            &unicam) == -EINVAL);
  camera.sensor.configured = true;
  unicam.device.fault = true;
  assert(raspi4b_camera_capture_initialize(&capture, &camera,
                                            &unicam) == -EINVAL);
  assert(raspi4b_camera_capture_close(&capture) == 0);
  assert(capture.identity == NULL);
  g_scenarios++;
}

static void test_start_wait_stop(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct raspi4b_camera_capture_s capture;
  struct raspi4b_camera_capture_buffer_s buffer =
    { .cpu_address = 0x90000000u, .dma_address = 0x10000000u };
  struct bcm2835_unicam_frame_s frame;

  model_reset();
  setup(&camera, &unicam, &capture);
  assert(raspi4b_camera_capture_start(&capture, &buffer) == 0);
  assert(capture.active && camera.sensor.streaming);
  assert(g_event_count == 2 && g_events[0] == EVENT_UNICAM_START &&
         g_events[1] == EVENT_SENSOR_ON);
  assert(g_config.width == 1640u && g_config.height == 1232u &&
         g_config.stride == 3296u && g_config.dma_address == 0x10000000u &&
         g_config.cpu_address == 0x90000000u && g_config.data_lanes == 2u &&
         g_config.data_type == 0x2bu &&
         g_config.unpack == BCM2835_UNICAM_UNPACK_10 &&
         g_config.pack == BCM2835_UNICAM_PACK_16 &&
         !g_config.clock_continuous);
  assert(raspi4b_camera_capture_wait(&capture, 4, &frame) == 0);
  assert(memcmp(&frame, &g_frame, sizeof(frame)) == 0);
  assert(g_events[2] == EVENT_UNICAM_WAIT);
  assert(raspi4b_camera_capture_stop(&capture) == 0);
  assert(g_event_count == 5 && g_events[3] == EVENT_SENSOR_OFF &&
         g_events[4] == EVENT_UNICAM_STOP);
  assert(!capture.active && !camera.sensor.streaming);
  assert(raspi4b_camera_capture_close(&capture) == 0);
  g_scenarios++;
}

static void test_start_failures(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct raspi4b_camera_capture_s capture;
  struct raspi4b_camera_capture_buffer_s buffer =
    { .cpu_address = 0x90000000u, .dma_address = 0x10000000u };

  model_reset();
  setup(&camera, &unicam, &capture);
  buffer.cpu_address = 0;
  g_fail_unicam_start = true;
  assert(raspi4b_camera_capture_start(&capture, &buffer) == -EIO);
  assert(capture.fault && !capture.active &&
         g_event_count == 1 && g_events[0] == EVENT_UNICAM_START);
  assert(raspi4b_camera_capture_close(&capture) == -EUCLEAN);
  assert(raspi4b_camera_capture_recover_close(&capture) == 0);
  g_scenarios++;

  model_reset();
  setup(&camera, &unicam, &capture);
  g_fail_sensor_on = true;
  assert(raspi4b_camera_capture_start(&capture, &buffer) == -EIO);
  assert(capture.fault && !capture.active && camera.sensor.fault);
  assert(g_event_count == 3 && g_events[0] == EVENT_UNICAM_START &&
         g_events[1] == EVENT_SENSOR_ON &&
         g_events[2] == EVENT_UNICAM_STOP);
  g_fail_sensor_on = false;
  assert(raspi4b_camera_capture_recover_close(&capture) == 0);
  g_scenarios++;
}

static void test_wait_and_stop_failures(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct raspi4b_camera_capture_s capture;
  struct raspi4b_camera_capture_buffer_s buffer =
    { .cpu_address = 0x90000000u, .dma_address = 0x10000000u };
  struct bcm2835_unicam_frame_s frame;

  model_reset();
  setup(&camera, &unicam, &capture);
  assert(raspi4b_camera_capture_start(&capture, &buffer) == 0);
  g_fail_unicam_wait = true;
  assert(raspi4b_camera_capture_wait(&capture, 2, &frame) == -EIO);
  assert(capture.fault);
  assert(raspi4b_camera_capture_stop(&capture) == -EUCLEAN);
  assert(raspi4b_camera_capture_recover_close(&capture) == 0);
  g_scenarios++;

  model_reset();
  setup(&camera, &unicam, &capture);
  assert(raspi4b_camera_capture_start(&capture, &buffer) == 0);
  g_fail_sensor_off = true;
  assert(raspi4b_camera_capture_stop(&capture) == -EIO);
  assert(capture.fault && capture.active &&
         g_event_count == 3 && g_events[2] == EVENT_SENSOR_OFF);
  g_fail_sensor_off = false;
  assert(raspi4b_camera_capture_recover_close(&capture) == 0);
  g_scenarios++;

  model_reset();
  setup(&camera, &unicam, &capture);
  assert(raspi4b_camera_capture_start(&capture, &buffer) == 0);
  g_fail_unicam_stop = true;
  assert(raspi4b_camera_capture_stop(&capture) == -EIO);
  assert(capture.fault && capture.active);
  g_fail_unicam_stop = false;
  assert(raspi4b_camera_capture_recover_close(&capture) == 0);
  g_scenarios++;
}

static void test_recovery_failures(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct raspi4b_camera_capture_s capture;

  model_reset();
  setup(&camera, &unicam, &capture);
  capture.fault = true;
  g_fail_sensor_recover = true;
  assert(raspi4b_camera_capture_recover_close(&capture) == -EIO);
  assert(capture.fault && g_event_count == 1 &&
         g_events[0] == EVENT_SENSOR_RECOVER);
  g_fail_sensor_recover = false;
  assert(raspi4b_camera_capture_recover_close(&capture) == 0);
  assert(g_event_count == 3 && g_events[1] == EVENT_SENSOR_RECOVER &&
         g_events[2] == EVENT_UNICAM_RECOVER);
  g_scenarios++;

  model_reset();
  setup(&camera, &unicam, &capture);
  capture.fault = true;
  g_fail_unicam_recover = true;
  assert(raspi4b_camera_capture_recover_close(&capture) == -EIO);
  assert(capture.fault);
  g_fail_unicam_recover = false;
  assert(raspi4b_camera_capture_recover_close(&capture) == 0);
  g_scenarios++;
}

static void initialize_pool(struct bcm2835_camera_buffer_pool_s *pool,
                            enum bcm2835_camera_sensor_type_e type,
                            unsigned int count)
{
  const struct bcm2835_camera_sensor_mode_s *mode;
  struct bcm2835_camera_buffer_config_s config;

  assert(bcm2835_camera_sensor_mode(type, &mode) == 0);
  memset(pool, 0, sizeof(*pool));
  config.cpu_base = 0x90000000u;
  config.dma_base = 0x10000000u;
  config.workspace_size = (size_t)mode->stride * mode->height * count;
  config.mode = mode;
  config.count = count;
  assert(bcm2835_camera_buffer_pool_initialize(pool, &config) == 0);
}

static void test_pool_capture(void)
{
  struct raspi4b_camera_probe_s camera;
  struct raspi4b_unicam_s unicam;
  struct raspi4b_camera_capture_s capture;
  struct bcm2835_camera_buffer_pool_s pool;
  struct bcm2835_unicam_frame_s frame;
  unsigned int index;

  model_reset();
  setup(&camera, &unicam, &capture);
  initialize_pool(&pool, BCM2835_CAMERA_SENSOR_IMX219, 2u);
  assert(raspi4b_camera_capture_start_pool(&capture, &pool) == 0);
  assert(capture.pool == &pool && capture.buffer_index == 0 &&
         pool.capturing == 0 &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_CAPTURE);
  assert(raspi4b_camera_capture_wait(&capture, 4, &frame) == 0);
  assert(capture.pool == NULL && capture.buffer_index == -1 &&
         pool.capturing == -1 &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_READY &&
         pool.ready_count == 1u);
  assert(raspi4b_camera_capture_stop(&capture) == 0);
  assert(pool.buffers[0].state == BCM2835_CAMERA_BUFFER_READY);
  assert(bcm2835_camera_buffer_pool_take_ready(&pool, &index) == 0 &&
         index == 0u &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_USER);
  assert(bcm2835_camera_buffer_pool_release(&pool, index) == 0);
  assert(raspi4b_camera_capture_close(&capture) == 0);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);
  g_scenarios++;

  model_reset();
  setup(&camera, &unicam, &capture);
  initialize_pool(&pool, BCM2835_CAMERA_SENSOR_IMX219, 1u);
  g_fail_unicam_start = true;
  assert(raspi4b_camera_capture_start_pool(&capture, &pool) == -EIO);
  assert(capture.fault && capture.pool == &pool &&
         pool.buffers[0].state == BCM2835_CAMERA_BUFFER_CAPTURE);
  g_fail_unicam_start = false;
  assert(raspi4b_camera_capture_recover_close(&capture) == 0);
  assert(pool.buffers[0].state == BCM2835_CAMERA_BUFFER_FREE &&
         pool.capturing == -1);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);
  g_scenarios++;

  model_reset();
  setup(&camera, &unicam, &capture);
  initialize_pool(&pool, BCM2835_CAMERA_SENSOR_IMX219, 1u);
  assert(raspi4b_camera_capture_start_pool(&capture, &pool) == 0);
  assert(raspi4b_camera_capture_stop(&capture) == 0);
  assert(pool.buffers[0].state == BCM2835_CAMERA_BUFFER_FREE &&
         capture.pool == NULL);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);
  g_scenarios++;

  model_reset();
  setup(&camera, &unicam, &capture);
  initialize_pool(&pool, BCM2835_CAMERA_SENSOR_OV5647, 1u);
  assert(raspi4b_camera_capture_start_pool(&capture, &pool) == -EINVAL);
  assert(pool.capturing == -1 && pool.ready_count == 0u);
  assert(bcm2835_camera_buffer_pool_close(&pool) == 0);
  g_scenarios++;
}

int main(void)
{
  test_initialize();
  test_start_wait_stop();
  test_start_failures();
  test_wait_and_stop_failures();
  test_recovery_failures();
  test_pool_capture();

  printf("Raspberry Pi 4B camera capture tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
