// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_camera_capture_service.h"

enum event_e
{
  EVENT_PROBE_INITIALIZE,
  EVENT_UNICAM_INITIALIZE,
  EVENT_WORKSPACE_ALLOCATE,
  EVENT_POOL_INITIALIZE,
  EVENT_PROBE_IDENTIFY,
  EVENT_PROBE_CONFIGURE,
  EVENT_BINDING_INITIALIZE,
  EVENT_DEVICE_REGISTER,
  EVENT_DEVICE_RECOVER,
  EVENT_DEVICE_UNREGISTER,
  EVENT_BINDING_RECOVER,
  EVENT_CAPTURE_CLOSE,
  EVENT_BINDING_UNINITIALIZE,
  EVENT_POOL_CLOSE,
  EVENT_UNICAM_CLOSE,
  EVENT_UNICAM_RECOVER,
  EVENT_PROBE_CLOSE,
  EVENT_PROBE_RECOVER,
  EVENT_WORKSPACE_FREE
};

static unsigned int g_scenarios;
static bool g_interrupt;
static unsigned int g_events[48];
static unsigned int g_event_count;
#define TEST_WORKSPACE ((void *)(uintptr_t)0x80000000u)
static bool g_fail_probe_initialize;
static bool g_fail_unicam_initialize;
static bool g_fail_allocate;
static bool g_fail_pool_initialize;
static bool g_fail_probe_identify;
static bool g_fail_probe_configure;
static bool g_fail_binding_initialize;
static bool g_fail_device_register;
static bool g_fail_device_recover;
static bool g_fail_device_unregister;
static bool g_fail_binding_recover;
static bool g_fail_capture_close;
static bool g_fail_pool_close;
static bool g_fail_unicam_close;
static bool g_fail_unicam_recover;
static bool g_fail_probe_close;
static bool g_fail_probe_recover;
static bool g_allocate_outside_dma;
static bool g_allocate_unaligned;
static unsigned int g_allocate_calls;
static unsigned int g_free_calls;
static size_t g_allocate_alignment;
static size_t g_allocate_size;
static struct bcm2835_camera_buffer_config_s g_pool_config;
static enum bcm2835_camera_sensor_type_e g_camera_type =
  BCM2835_CAMERA_SENSOR_OV5647;
static unsigned int g_camera_csi_index = 1u;

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static void model_reset(void)
{
  g_event_count = 0;
  g_interrupt = false;
  g_fail_probe_initialize = false;
  g_fail_unicam_initialize = false;
  g_fail_allocate = false;
  g_fail_pool_initialize = false;
  g_fail_probe_identify = false;
  g_fail_probe_configure = false;
  g_fail_binding_initialize = false;
  g_fail_device_register = false;
  g_fail_device_recover = false;
  g_fail_device_unregister = false;
  g_fail_binding_recover = false;
  g_fail_capture_close = false;
  g_fail_pool_close = false;
  g_fail_unicam_close = false;
  g_fail_unicam_recover = false;
  g_fail_probe_close = false;
  g_fail_probe_recover = false;
  g_allocate_outside_dma = false;
  g_allocate_unaligned = false;
  g_allocate_calls = 0;
  g_free_calls = 0;
  g_allocate_alignment = 0;
  g_allocate_size = 0;
  g_camera_type = BCM2835_CAMERA_SENSOR_OV5647;
  g_camera_csi_index = 1u;
  memset(&g_pool_config, 0, sizeof(g_pool_config));
}

void *kmm_memalign(size_t alignment, size_t size)
{
  event(EVENT_WORKSPACE_ALLOCATE);
  g_allocate_calls++;
  g_allocate_alignment = alignment;
  g_allocate_size = size;
  if (g_fail_allocate)
    {
      return NULL;
    }
  return g_allocate_outside_dma ? (void *)(uintptr_t)0x100000000ull :
         g_allocate_unaligned ? (void *)(uintptr_t)0x80000001u :
                                TEST_WORKSPACE;
}

void kmm_free(void *memory)
{
  event(EVENT_WORKSPACE_FREE);
  g_free_calls++;
  assert(memory == TEST_WORKSPACE ||
         (g_allocate_outside_dma &&
          memory == (void *)(uintptr_t)0x100000000ull) ||
         (g_allocate_unaligned &&
          memory == (void *)(uintptr_t)0x80000001u));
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

int raspi4b_camera_probe_initialize(
  struct raspi4b_camera_probe_s *camera,
  uint32_t parent_minimum_hz, uint32_t parent_maximum_hz)
{
  event(EVENT_PROBE_INITIALIZE);
  assert(camera != NULL && parent_minimum_hz != 0 &&
         parent_minimum_hz <= parent_maximum_hz);
  if (g_fail_probe_initialize)
    {
      return -EIO;
    }
  memset(camera, 0, sizeof(*camera));
  camera->identity = camera;
  camera->ready = true;
  camera->resources.type = g_camera_type;
  camera->resources.csi_index = (uint8_t)g_camera_csi_index;
  return 0;
}

int raspi4b_camera_probe_identify(struct raspi4b_camera_probe_s *camera)
{
  event(EVENT_PROBE_IDENTIFY);
  if (g_fail_probe_identify)
    {
      camera->fault = true;
      return -EIO;
    }
  camera->identified = true;
  camera->sensor.identity = &camera->sensor;
  camera->sensor.ready = true;
  camera->sensor.identified = true;
  camera->sensor.type = g_camera_type;
  return 0;
}

int raspi4b_camera_probe_configure(
  struct raspi4b_camera_probe_s *camera,
  enum bcm2835_camera_sensor_mode_e mode)
{
  event(EVENT_PROBE_CONFIGURE);
  if (g_fail_probe_configure)
    {
      camera->fault = true;
      return -EIO;
    }
  camera->sensor.configured = true;
  camera->sensor.mode = mode;
  return 0;
}

int raspi4b_camera_probe_close(struct raspi4b_camera_probe_s *camera)
{
  event(EVENT_PROBE_CLOSE);
  if (g_fail_probe_close)
    {
      return -EIO;
    }
  memset(camera, 0, sizeof(*camera));
  return 0;
}

int raspi4b_camera_probe_recover_close(
  struct raspi4b_camera_probe_s *camera)
{
  event(EVENT_PROBE_RECOVER);
  if (g_fail_probe_recover)
    {
      camera->fault = true;
      return -EIO;
    }
  memset(camera, 0, sizeof(*camera));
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
  unicam->ready = true;
  unicam->csi_index = csi_index;
  return 0;
}

int raspi4b_unicam_close(struct raspi4b_unicam_s *unicam)
{
  event(EVENT_UNICAM_CLOSE);
  if (g_fail_unicam_close)
    {
      return -EIO;
    }
  memset(unicam, 0, sizeof(*unicam));
  return 0;
}

int raspi4b_unicam_recover_close(struct raspi4b_unicam_s *unicam)
{
  event(EVENT_UNICAM_RECOVER);
  if (g_fail_unicam_recover)
    {
      unicam->device.fault = true;
      return -EIO;
    }
  memset(unicam, 0, sizeof(*unicam));
  return 0;
}

int bcm2835_camera_buffer_pool_initialize(
  struct bcm2835_camera_buffer_pool_s *pool,
  const struct bcm2835_camera_buffer_config_s *config)
{
  event(EVENT_POOL_INITIALIZE);
  g_pool_config = *config;
  if (g_fail_pool_initialize)
    {
      return -EIO;
    }
  memset(pool, 0, sizeof(*pool));
  pool->identity = pool;
  pool->ready = true;
  pool->mode = *config->mode;
  pool->count = config->count;
  pool->capturing = -1;
  return 0;
}

int bcm2835_camera_buffer_pool_close(
  struct bcm2835_camera_buffer_pool_s *pool)
{
  event(EVENT_POOL_CLOSE);
  if (g_fail_pool_close)
    {
      return -EIO;
    }
  memset(pool, 0, sizeof(*pool));
  return 0;
}

static int binding_recover(void *context)
{
  struct raspi4b_camera_capture_dev_s *binding = context;

  event(EVENT_BINDING_RECOVER);
  if (g_fail_binding_recover)
    {
      return -EIO;
    }
  binding->fault = false;
  binding->capture.fault = false;
  binding->capture.active = false;
  return 0;
}

static const struct bcm2835_camera_capture_dev_ops_s g_fake_binding_ops =
{
  .frame = NULL,
  .release = NULL,
  .recover = binding_recover
};

const struct bcm2835_camera_capture_dev_ops_s *
raspi4b_camera_capture_dev_ops(void)
{
  return &g_fake_binding_ops;
}

int raspi4b_camera_capture_dev_stream_initialize(
  struct raspi4b_camera_capture_dev_s *binding,
  struct raspi4b_camera_probe_s *camera,
  struct raspi4b_unicam_s *unicam,
  struct bcm2835_camera_buffer_pool_s *pool,
  uintptr_t dummy_cpu, uint32_t dummy_dma)
{
  event(EVENT_BINDING_INITIALIZE);
  if (g_fail_binding_initialize)
    {
      return -EIO;
    }
  assert(camera->identified && camera->sensor.configured &&
         unicam->ready && pool->ready && dummy_cpu != 0 && dummy_dma != 0 &&
         (dummy_dma % 32u) == 0);
  memset(binding, 0, sizeof(*binding));
  binding->identity = binding;
  binding->camera = camera;
  binding->unicam = unicam;
  binding->pool = pool;
  binding->csi_index = unicam->csi_index;
  binding->user_index = -1;
  binding->dummy_cpu = dummy_cpu;
  binding->dummy_dma = dummy_dma;
  binding->continuous = true;
  binding->ready = true;
  binding->capture.identity = &binding->capture;
  binding->capture.camera = camera;
  binding->capture.unicam = unicam;
  binding->capture.ready = true;
  return 0;
}

int raspi4b_camera_capture_dev_uninitialize(
  struct raspi4b_camera_capture_dev_s *binding)
{
  event(EVENT_BINDING_UNINITIALIZE);
  assert(binding->capture.identity == NULL);
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_camera_capture_dev_close(
  struct raspi4b_camera_capture_dev_s *binding)
{
  event(EVENT_CAPTURE_CLOSE);
  if (g_fail_capture_close)
    {
      binding->capture.fault = true;
      return -EIO;
    }
  if (binding->capture.identity != &binding->capture)
    {
      return -ENODEV;
    }
  binding->capture.identity = NULL;
  return 0;
}

int bcm2835_camera_capture_dev_register(
  struct bcm2835_camera_capture_dev_s *device, const char *path,
  const struct bcm2835_camera_capture_dev_ops_s *ops, void *context)
{
  event(EVENT_DEVICE_REGISTER);
  if (g_fail_device_register)
    {
      return -EIO;
    }
  assert(device->identity == NULL && ops != NULL && context != NULL);
  memset(device, 0, sizeof(*device));
  device->identity = device;
  device->registered = true;
  device->state = BCM2835_CAMERA_CAPTURE_DEV_IDLE;
  device->ops = ops;
  device->context = context;
  strcpy(device->path, path);
  return 0;
}

int bcm2835_camera_capture_dev_unregister(
  struct bcm2835_camera_capture_dev_s *device)
{
  event(EVENT_DEVICE_UNREGISTER);
  if (g_fail_device_unregister)
    {
      return -EIO;
    }
  if (!device->registered || device->opens != 0)
    {
      return -EBUSY;
    }
  memset(device, 0, sizeof(*device));
  return 0;
}

int bcm2835_camera_capture_dev_recover(
  struct bcm2835_camera_capture_dev_s *device)
{
  event(EVENT_DEVICE_RECOVER);
  if (g_fail_device_recover)
    {
      return -EIO;
    }
  if (device->state == BCM2835_CAMERA_CAPTURE_DEV_FAULT)
    {
      int ret = device->ops->recover(device->context);
      if (ret < 0)
        {
          return ret;
        }
      device->state = BCM2835_CAMERA_CAPTURE_DEV_IDLE;
      device->last_error = 0;
    }
  return 0;
}

static struct raspi4b_camera_capture_service_config_s config(void)
{
  return (struct raspi4b_camera_capture_service_config_s)
    {
      .parent_minimum_hz = 250000000u,
      .parent_maximum_hz = 500000000u,
      .csi_index = 1u,
      .frame_count = 3u,
      .path = "/dev/camera0"
    };
}

static void start_ok(struct raspi4b_camera_capture_service_s *service)
{
  struct raspi4b_camera_capture_service_config_s c = config();

  memset(service, 0, sizeof(*service));
  assert(raspi4b_camera_capture_service_start(service, &c) == 0);
  assert(service->identity == service && service->ready && !service->fault);
}

static void test_validation_start_and_close(void)
{
  struct raspi4b_camera_capture_service_s service;
  struct raspi4b_camera_capture_service_config_s c = config();

  model_reset();
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(NULL, &c) == -EINVAL);
  assert(raspi4b_camera_capture_service_start(&service, NULL) == -EINVAL);
  c.path = NULL;
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EINVAL);
  c = config();
  c.path = "dev/camera0";
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EINVAL);
  c = config();
  c.path = "/012345678901234567890123456789012";
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EINVAL);
  c = config();
  c.parent_minimum_hz = 0;
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EINVAL);
  c = config();
  c.parent_minimum_hz = c.parent_maximum_hz + 1u;
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EINVAL);
  c = config();
  c.csi_index = 2u;
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EINVAL);
  c = config();
  c.frame_count = 0u;
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EINVAL);
  c = config();
  c.frame_count = BCM2835_CAMERA_BUFFER_MAX + 1u;
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EINVAL);
  assert(g_event_count == 0u && service.identity == NULL);

  c = config();
  c.csi_index = RASPI4B_CAMERA_CAPTURE_SERVICE_CSI_AUTO;
  assert(raspi4b_camera_capture_service_start(&service, &c) == 0);
  assert(service.csi_index == 1u &&
         service.binding.csi_index == 1u &&
         service.unicam.csi_index == 1u);
  assert(raspi4b_camera_capture_service_close(&service) == 0);

  model_reset();
  c = config();
  assert(raspi4b_camera_capture_service_start(&service, &c) == 0);
  assert(service.ready && !service.fault && service.identity == &service &&
         service.workspace == TEST_WORKSPACE && service.workspace_size == 512u &&
         service.dummy_cpu == (uintptr_t)TEST_WORKSPACE + 384u &&
         service.dummy_dma == (uint32_t)(uintptr_t)TEST_WORKSPACE + 384u &&
         service.csi_index == 1u && service.frame_count == 3u &&
         strcmp(service.path, "/dev/camera0") == 0);
  assert(g_allocate_calls == 1u && g_allocate_alignment == 32u &&
         g_allocate_size == 512u);
  assert(g_pool_config.cpu_base == (uintptr_t)TEST_WORKSPACE &&
         g_pool_config.dma_base == (uint32_t)(uintptr_t)TEST_WORKSPACE &&
         g_pool_config.workspace_size == 384u &&
         g_pool_config.count == 3u &&
         g_pool_config.mode->sensor == BCM2835_CAMERA_SENSOR_OV5647);
  assert(g_event_count == 8u &&
         g_events[0] == EVENT_PROBE_INITIALIZE &&
         g_events[1] == EVENT_UNICAM_INITIALIZE &&
         g_events[2] == EVENT_WORKSPACE_ALLOCATE &&
         g_events[3] == EVENT_POOL_INITIALIZE &&
         g_events[4] == EVENT_PROBE_IDENTIFY &&
         g_events[5] == EVENT_PROBE_CONFIGURE &&
         g_events[6] == EVENT_BINDING_INITIALIZE &&
         g_events[7] == EVENT_DEVICE_REGISTER);
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EBUSY);
  assert(g_event_count == 8u);
  assert(raspi4b_camera_capture_service_close(&service) == 0);
  assert(service.identity == NULL && g_free_calls == 1u &&
         g_event_count == 15u &&
         g_events[8] == EVENT_DEVICE_UNREGISTER &&
         g_events[9] == EVENT_CAPTURE_CLOSE &&
         g_events[10] == EVENT_BINDING_UNINITIALIZE &&
         g_events[11] == EVENT_POOL_CLOSE &&
         g_events[12] == EVENT_UNICAM_CLOSE &&
         g_events[13] == EVENT_PROBE_CLOSE &&
         g_events[14] == EVENT_WORKSPACE_FREE);
  assert(raspi4b_camera_capture_service_close(&service) == -ENODEV);
  g_scenarios++;
}

static void test_pre_hardware_failures(void)
{
  struct raspi4b_camera_capture_service_s service;
  struct raspi4b_camera_capture_service_config_s c = config();

  model_reset();
  g_fail_probe_initialize = true;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EIO);
  assert(service.identity == NULL && g_event_count == 1u &&
         g_events[0] == EVENT_PROBE_INITIALIZE && g_allocate_calls == 0u);

  model_reset();
  g_camera_csi_index = 0u;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EINVAL);
  assert(service.identity == NULL && g_event_count == 2u &&
         g_events[0] == EVENT_PROBE_INITIALIZE &&
         g_events[1] == EVENT_PROBE_RECOVER && g_allocate_calls == 0u);

  model_reset();
  g_camera_csi_index = 2u;
  c = config();
  c.csi_index = RASPI4B_CAMERA_CAPTURE_SERVICE_CSI_AUTO;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EINVAL);
  assert(service.identity == NULL && g_event_count == 2u &&
         g_events[0] == EVENT_PROBE_INITIALIZE &&
         g_events[1] == EVENT_PROBE_RECOVER && g_allocate_calls == 0u);

  model_reset();
  g_camera_type = BCM2835_CAMERA_SENSOR_IMX219;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -ENODEV);
  assert(service.identity == NULL && g_event_count == 2u &&
         g_events[0] == EVENT_PROBE_INITIALIZE &&
         g_events[1] == EVENT_PROBE_RECOVER);

  model_reset();
  g_fail_unicam_initialize = true;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EIO);
  assert(service.identity == NULL && g_event_count == 3u &&
         g_events[2] == EVENT_PROBE_RECOVER && g_allocate_calls == 0u);

  model_reset();
  g_fail_allocate = true;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -ENOMEM);
  assert(service.identity == NULL && g_event_count == 5u &&
         g_events[3] == EVENT_UNICAM_RECOVER &&
         g_events[4] == EVENT_PROBE_RECOVER && g_free_calls == 0u);

  model_reset();
  g_allocate_outside_dma = true;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -ERANGE);
  assert(service.identity == NULL && g_free_calls == 1u &&
         g_event_count == 6u && g_events[3] == EVENT_WORKSPACE_FREE &&
         g_events[4] == EVENT_UNICAM_RECOVER &&
         g_events[5] == EVENT_PROBE_RECOVER);

  model_reset();
  g_allocate_unaligned = true;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -ERANGE);
  assert(service.identity == NULL && g_free_calls == 1u &&
         g_event_count == 6u && g_events[3] == EVENT_WORKSPACE_FREE &&
         g_events[4] == EVENT_UNICAM_RECOVER &&
         g_events[5] == EVENT_PROBE_RECOVER);

  model_reset();
  g_fail_pool_initialize = true;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EIO);
  assert(service.identity == NULL && g_free_calls == 1u &&
         g_event_count == 7u && g_events[3] == EVENT_POOL_INITIALIZE &&
         g_events[4] == EVENT_UNICAM_RECOVER &&
         g_events[5] == EVENT_PROBE_RECOVER &&
         g_events[6] == EVENT_WORKSPACE_FREE);
  g_scenarios++;
}

static void test_hardware_and_register_failures(void)
{
  struct raspi4b_camera_capture_service_s service;
  struct raspi4b_camera_capture_service_config_s c = config();

  model_reset();
  g_fail_probe_identify = true;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EIO);
  assert(service.identity == NULL && g_free_calls == 1u);
  assert(g_event_count == 9u &&
         g_events[4] == EVENT_PROBE_IDENTIFY &&
         g_events[5] == EVENT_POOL_CLOSE &&
         g_events[6] == EVENT_UNICAM_RECOVER &&
         g_events[7] == EVENT_PROBE_RECOVER &&
         g_events[8] == EVENT_WORKSPACE_FREE);

  model_reset();
  g_fail_probe_configure = true;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EIO);
  assert(service.identity == NULL && g_free_calls == 1u &&
         g_event_count == 10u && g_events[6] == EVENT_POOL_CLOSE &&
         g_events[7] == EVENT_UNICAM_RECOVER &&
         g_events[8] == EVENT_PROBE_RECOVER &&
         g_events[9] == EVENT_WORKSPACE_FREE);

  model_reset();
  g_fail_binding_initialize = true;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EIO);
  assert(service.identity == NULL && g_free_calls == 1u &&
         g_event_count == 11u &&
         g_events[7] == EVENT_POOL_CLOSE &&
         g_events[8] == EVENT_UNICAM_RECOVER &&
         g_events[9] == EVENT_PROBE_RECOVER &&
         g_events[10] == EVENT_WORKSPACE_FREE);

  model_reset();
  g_fail_device_register = true;
  memset(&service, 0, sizeof(service));
  assert(raspi4b_camera_capture_service_start(&service, &c) == -EIO);
  assert(service.identity == NULL && g_free_calls == 1u &&
         g_event_count == 14u &&
         g_events[8] == EVENT_CAPTURE_CLOSE &&
         g_events[9] == EVENT_BINDING_UNINITIALIZE &&
         g_events[10] == EVENT_POOL_CLOSE &&
         g_events[11] == EVENT_UNICAM_RECOVER &&
         g_events[12] == EVENT_PROBE_RECOVER &&
         g_events[13] == EVENT_WORKSPACE_FREE);
  g_scenarios++;
}

static void test_close_failures_and_recovery(void)
{
  struct raspi4b_camera_capture_service_s service;

  model_reset();
  start_ok(&service);
  g_fail_device_unregister = true;
  assert(raspi4b_camera_capture_service_close(&service) == -EIO);
  assert(service.identity == &service && service.fault &&
         service.workspace == TEST_WORKSPACE && service.device.registered);
  g_fail_device_unregister = false;
  assert(raspi4b_camera_capture_service_recover_close(&service) == 0);
  assert(service.identity == NULL && g_free_calls == 1u);

  model_reset();
  start_ok(&service);
  g_fail_capture_close = true;
  assert(raspi4b_camera_capture_service_close(&service) == -EIO);
  assert(service.identity == &service && service.fault &&
         service.binding.fault && service.workspace == TEST_WORKSPACE);
  g_fail_capture_close = false;
  assert(raspi4b_camera_capture_service_recover_close(&service) == 0);
  assert(service.identity == NULL && g_free_calls == 1u);

  model_reset();
  start_ok(&service);
  g_fail_unicam_close = true;
  assert(raspi4b_camera_capture_service_close(&service) == -EIO);
  assert(service.identity == &service && service.fault &&
         service.unicam.identity == &service.unicam &&
         service.workspace == TEST_WORKSPACE);
  g_fail_unicam_close = false;
  assert(raspi4b_camera_capture_service_recover_close(&service) == 0);
  assert(service.identity == NULL && g_free_calls == 1u);
  g_scenarios++;
}

static void test_retained_fault_and_retry(void)
{
  struct raspi4b_camera_capture_service_s service;

  model_reset();
  start_ok(&service);
  service.device.state = BCM2835_CAMERA_CAPTURE_DEV_FAULT;
  service.binding.fault = true;
  service.binding.capture.fault = true;
  service.binding.capture.active = true;
  service.fault = true;
  assert(raspi4b_camera_capture_service_recover_close(&service) == 0);
  assert(service.identity == NULL && g_free_calls == 1u);
  assert(g_event_count == 17u &&
         g_events[8] == EVENT_DEVICE_RECOVER &&
         g_events[9] == EVENT_BINDING_RECOVER &&
         g_events[10] == EVENT_DEVICE_UNREGISTER &&
         g_events[11] == EVENT_CAPTURE_CLOSE &&
         g_events[12] == EVENT_BINDING_UNINITIALIZE &&
         g_events[13] == EVENT_POOL_CLOSE &&
         g_events[14] == EVENT_UNICAM_RECOVER &&
         g_events[15] == EVENT_PROBE_RECOVER &&
         g_events[16] == EVENT_WORKSPACE_FREE);

  model_reset();
  start_ok(&service);
  service.device.opens = 1u;
  assert(raspi4b_camera_capture_service_recover_close(&service) == -EBUSY);
  assert(service.identity == &service && service.fault &&
         service.device.registered && service.workspace == TEST_WORKSPACE &&
         g_free_calls == 0u);
  service.device.opens = 0u;
  g_interrupt = true;
  assert(raspi4b_camera_capture_service_recover_close(&service) == -EPERM);
  g_interrupt = false;
  g_fail_unicam_recover = true;
  assert(raspi4b_camera_capture_service_recover_close(&service) == -EIO);
  assert(service.identity == &service &&
         service.unicam.identity == &service.unicam &&
         service.workspace == TEST_WORKSPACE && g_free_calls == 0u);
  g_fail_unicam_recover = false;
  assert(raspi4b_camera_capture_service_recover_close(&service) == 0);
  assert(service.identity == NULL && g_free_calls == 1u);
  g_scenarios++;
}

int main(void)
{
  test_validation_start_and_close();
  test_pre_hardware_failures();
  test_hardware_and_register_failures();
  test_close_failures_and_recovery();
  test_retained_fault_and_retry();
  printf("Pi 4B camera capture service tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
