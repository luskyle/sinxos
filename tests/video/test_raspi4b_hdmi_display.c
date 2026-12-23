/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "raspi4b_hdmi_display.h"

const struct raspi4b_hdmi_flip_ops_s g_raspi4b_hdmi_flip_ops;

static bool g_interrupt;
static unsigned int g_pipeline_init;
static unsigned int g_pipeline_start_edid;
static unsigned int g_pipeline_stop;
static unsigned int g_pipeline_close;
static unsigned int g_pipeline_recover;
static unsigned int g_hpd_init;
static unsigned int g_hpd_start;
static unsigned int g_hpd_observe;
static unsigned int g_hpd_service;
static unsigned int g_hpd_stop;
static unsigned int g_hpd_close;
static unsigned int g_hpd_recover;
static unsigned int g_l2_controller_init;
static unsigned int g_l2_init;
static unsigned int g_l2_start;
static unsigned int g_l2_stop;
static unsigned int g_l2_close;
static unsigned int g_l2_controller_close;
static int g_pipeline_start_result;
static int g_pipeline_stop_result;
static int g_hpd_observe_result;
static int g_hpd_service_result;
static int g_l2_start_result;
static int g_hpd_start_result;
static int g_hpd_stop_result;
static bool g_connected;
static unsigned int g_peek;
static unsigned int g_hpd_pending;
static int g_service_connected;
static unsigned int g_framebuffer_init;
static unsigned int g_framebuffer_get_surface;
static unsigned int g_framebuffer_close;
static int g_framebuffer_init_result;
static int g_edid_read_result;
static unsigned int g_framebuffer_attach;
static unsigned int g_framebuffer_detach;
static int g_framebuffer_attach_result;
static unsigned int g_vsync_arm;
static unsigned int g_vsync_disarm;
static unsigned int g_vsync_take;
static uint32_t g_vsync_events;
static unsigned int g_pipeline_prepare_flip;
static unsigned int g_pipeline_commit_flip;
static unsigned int g_pipeline_poll_flip;
static unsigned int g_pipeline_abort_flip;
static uint8_t g_flip_memory[4096u * 768u];
static unsigned int g_flip_allocations;
static unsigned int g_flip_frees;
static uint32_t g_flip_dma = UINT32_C(0xc0400000);
static int g_flip_allocate_result;
static int g_flip_poll_result;

static void *mock_flip_allocate(void *context, size_t alignment, size_t size)
{
  (void)context;
  assert(alignment == 4096u && size == sizeof(g_flip_memory));
  g_flip_allocations++;
  return g_flip_allocate_result < 0 ? NULL : g_flip_memory;
}

static void mock_flip_free(void *context, void *memory)
{
  (void)context;
  assert(memory == g_flip_memory);
  g_flip_frees++;
}

static uint32_t mock_flip_dma(void *context, const void *memory, size_t size)
{
  (void)context;
  assert(memory == g_flip_memory && size == sizeof(g_flip_memory));
  return g_flip_dma;
}

static void mock_flip_flush(void *context, uintptr_t start, size_t length)
{
  (void)context;
  assert(start == (uintptr_t)g_flip_memory && length == sizeof(g_flip_memory));
}

static const struct raspi4b_hdmi_flip_ops_s g_test_flip_ops =
{
  mock_flip_allocate, mock_flip_free, mock_flip_dma,
  mock_flip_flush, NULL
};

bool up_interrupt_context(void) { return g_interrupt; }

const void *fdt_get(void) { return (const void *)1; }
unsigned int fdt_get_size(void) { return 1u; }

int raspi4b_hdmi_resources_parse(const void *fdt, unsigned int size,
                                 struct raspi4b_hdmi_resources_s *resources)
{
  (void)fdt; (void)size;
  memset(resources, 0, sizeof(*resources));
  return 0;
}

int raspi4b_hdmi_read_edid(struct raspi4b_hdmi_s *session,
                           struct raspberrypi_edid_s *edid)
{
  (void)session;
  memset(edid, 0, sizeof(*edid));
  return g_edid_read_result;
}

int raspi4b_framebuffer_session_initialize(
  struct raspi4b_framebuffer_session_s *session,
  const struct bcm2835_framebuffer_config_s *requested)
{
  g_framebuffer_init++;
  if (g_framebuffer_init_result < 0)
    {
      return g_framebuffer_init_result;
    }
  session->identity = session;
  session->ready = true;
  session->bus.surface.width = requested == NULL ? 0u :
                               requested->virtual_width;
  session->bus.surface.height = requested == NULL ? 0u :
                                requested->virtual_height;
  session->bus.surface.pitch_bytes = requested == NULL ? 0u :
                                     requested->virtual_width * 4u;
  session->bus.surface.size_bytes = requested == NULL ? 0u :
                                    requested->virtual_width *
                                    requested->virtual_height * 4u;
  session->bus.surface.memory = (uint8_t *)0x1000;
  session->bus.surface.bus_address = UINT32_C(0xc0001000);
  session->bus.surface.mapping_bytes = session->bus.surface.size_bytes;
  session->bus.surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  session->bus.surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  session->bus.surface.active = true;
  return 0;
}

int raspi4b_framebuffer_session_get_surface(
  struct raspi4b_framebuffer_session_s *session,
  struct bcm2835_framebuffer_surface_s **surface)
{
  g_framebuffer_get_surface++;
  if (session->bus.surface.width == 0u)
    {
      session->bus.surface.width = 1024u;
      session->bus.surface.height = 768u;
      session->bus.surface.pitch_bytes = 4096u;
      session->bus.surface.size_bytes = 4096u * 768u;
      session->bus.surface.mapping_bytes = session->bus.surface.size_bytes;
      session->bus.surface.memory = (uint8_t *)0x1000;
      session->bus.surface.bus_address = UINT32_C(0xc0001000);
      session->bus.surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
      session->bus.surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
      session->bus.surface.active = true;
    }
  *surface = &session->bus.surface;
  return 0;
}

int raspi4b_framebuffer_session_close(
  struct raspi4b_framebuffer_session_s *session)
{
  g_framebuffer_close++;
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_framebuffer_session_recover_close(
  struct raspi4b_framebuffer_session_s *session)
{
  g_framebuffer_close++;
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_framebuffer_dev_attach(
  struct raspi4b_framebuffer_dev_s *dev, const char *path,
  struct raspi4b_framebuffer_session_s *session)
{
  assert(dev != NULL && strcmp(path, "/dev/fb0") == 0 && session != NULL);
  g_framebuffer_attach++;
  if (g_framebuffer_attach_result < 0)
    {
      return g_framebuffer_attach_result;
    }
  dev->identity = dev;
  dev->published = true;
  return 0;
}

int raspi4b_framebuffer_dev_unregister(
  struct raspi4b_framebuffer_dev_s *dev)
{
  g_framebuffer_detach++;
  if (dev != NULL)
    {
      dev->identity = NULL;
      dev->published = false;
    }
  return 0;
}

int raspi4b_hdmi_pipeline_initialize(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct raspi4b_hdmi_pipeline_config_s *config)
{
  (void)config;
  g_pipeline_init++;
  memset(pipeline, 0, sizeof(*pipeline));
  pipeline->identity = pipeline;
  pipeline->ready = true;
  pipeline->hdmi.identity = &pipeline->hdmi;
  pipeline->hdmi.ready = true;
  return 0;
}

int raspi4b_hdmi_pipeline_start_edid_surface(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  struct raspberrypi_edid_s *edid)
{
  (void)surface;
  (void)edid;
  assert(pipeline != NULL);
  g_pipeline_start_edid++;
  return g_pipeline_start_result;
}

int raspi4b_hdmi_pipeline_start_surface(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  const struct bcm2711_hdmi_timing_s *timing, uint32_t pixel_hz)
{
  (void)pipeline; (void)surface; (void)timing; (void)pixel_hz;
  g_pipeline_start_edid++;
  return g_pipeline_start_result;
}

int raspi4b_hdmi_pipeline_arm_vsync(
  struct raspi4b_hdmi_pipeline_s *pipeline, bool confirm_shared_quiet)
{
  (void)confirm_shared_quiet;
  g_vsync_arm++;
  pipeline->vsync_armed = true;
  return 0;
}

int raspi4b_hdmi_pipeline_disarm_vsync(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  g_vsync_disarm++;
  pipeline->vsync_armed = false;
  return 0;
}

uint32_t raspi4b_hdmi_pipeline_take_vsync(
  struct raspi4b_hdmi_pipeline_s *pipeline, uint32_t mask)
{
  uint32_t value = g_vsync_events & mask;
  g_vsync_events &= ~mask;
  g_vsync_take++;
  (void)pipeline;
  return value;
}

int raspi4b_hdmi_pipeline_prepare_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  uint32_t dlist_dword)
{
  (void)pipeline;
  (void)framebuffer;
  (void)dlist_dword;
  g_pipeline_prepare_flip++;
  return 0;
}

int raspi4b_hdmi_pipeline_prepare_flip_surface(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  uint32_t dlist_dword)
{
  g_pipeline_prepare_flip++;
  return raspi4b_hdmi_pipeline_prepare_flip(pipeline, NULL, dlist_dword) == 0 &&
         surface != NULL ? 0 : -EINVAL;
}

int raspi4b_hdmi_pipeline_commit_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  (void)pipeline;
  g_pipeline_commit_flip++;
  return 0;
}

int raspi4b_hdmi_pipeline_poll_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  (void)pipeline;
  g_pipeline_poll_flip++;
  if (g_flip_poll_result < 0)
    {
      return g_flip_poll_result;
    }
  return 0;
}

int raspi4b_hdmi_pipeline_abort_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  (void)pipeline;
  g_pipeline_abort_flip++;
  return 0;
}

int raspi4b_hdmi_pipeline_stop(struct raspi4b_hdmi_pipeline_s *pipeline)
{
  (void)pipeline;
  g_pipeline_stop++;
  return g_pipeline_stop_result;
}

int raspi4b_hdmi_pipeline_recover_close(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  (void)pipeline;
  g_pipeline_recover++;
  return 0;
}

int raspi4b_hdmi_pipeline_close(struct raspi4b_hdmi_pipeline_s *pipeline)
{
  (void)pipeline;
  g_pipeline_close++;
  return 0;
}

int raspi4b_hdmi_l2_controller_initialize(
  struct raspi4b_hdmi_l2_controller_s *controller,
  const struct raspi4b_hdmi_resources_s *resources)
{
  (void)resources;
  g_l2_controller_init++;
  controller->identity = controller;
  controller->ready = true;
  controller->controller.identity = &controller->controller;
  return 0;
}

int raspi4b_hdmi_l2_initialize(struct raspi4b_hdmi_l2_s *session,
                               struct raspi4b_hdmi_l2_controller_s *controller,
                               unsigned int port)
{
  (void)controller; (void)port;
  g_l2_init++;
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_hdmi_l2_start(struct raspi4b_hdmi_l2_s *session)
{
  g_l2_start++;
  if (g_l2_start_result == 0)
    {
      session->session.active = true;
    }
  return g_l2_start_result;
}

int raspi4b_hdmi_l2_stop(struct raspi4b_hdmi_l2_s *session)
{
  g_l2_stop++;
  session->session.active = false;
  return 0;
}

int raspi4b_hdmi_l2_recover_close(struct raspi4b_hdmi_l2_s *session)
{
  session->session.active = false;
  session->fault = false;
  return 0;
}

int raspi4b_hdmi_l2_close(struct raspi4b_hdmi_l2_s *session)
{
  (void)session; g_l2_close++; return 0;
}

int raspi4b_hdmi_l2_controller_close(
  struct raspi4b_hdmi_l2_controller_s *controller)
{
  (void)controller; g_l2_controller_close++; return 0;
}

int raspi4b_hdmi_hpd_initialize(struct raspi4b_hdmi_hpd_s *hpd,
                                struct raspi4b_hdmi_s *hdmi,
                                struct raspi4b_hdmi_l2_s *l2)
{
  (void)hdmi; (void)l2;
  g_hpd_init++;
  hpd->identity = hpd;
  hpd->ready = true;
  hpd->hpd.identity = &hpd->hpd;
  hpd->hpd.ready = true;
  return 0;
}

int raspi4b_hdmi_hpd_start(struct raspi4b_hdmi_hpd_s *hpd)
{
  (void)hpd; g_hpd_start++; return g_hpd_start_result;
}

int raspi4b_hdmi_hpd_observe(struct raspi4b_hdmi_hpd_s *hpd,
                             bool *connected, uint32_t *hotplug)
{
  (void)hpd;
  g_hpd_observe++;
  if (g_hpd_observe_result < 0)
    {
      return g_hpd_observe_result;
    }
  *connected = g_connected;
  *hotplug = 1u;
  return 0;
}

int raspi4b_hdmi_hpd_service(struct raspi4b_hdmi_hpd_s *hpd,
                             bool *connected, uint32_t *hotplug)
{
  (void)hpd;
  g_hpd_service++;
  if (g_hpd_service_result < 0)
    {
      return g_hpd_service_result;
    }
  *connected = (bool)g_service_connected;
  *hotplug = 2u;
  return 0;
}

int bcm2711_hdmi_hpd_peek(const struct bcm2711_hdmi_hpd_s *hpd)
{
  (void)hpd;
  return (int)g_peek;
}

int raspi4b_hdmi_hpd_stop(struct raspi4b_hdmi_hpd_s *hpd)
{
  (void)hpd; g_hpd_stop++; return g_hpd_stop_result;
}

int raspi4b_hdmi_hpd_recover_close(struct raspi4b_hdmi_hpd_s *hpd)
{
  (void)hpd; g_hpd_recover++; return 0;
}

int raspi4b_hdmi_hpd_close(struct raspi4b_hdmi_hpd_s *hpd)
{
  (void)hpd; g_hpd_close++; return 0;
}

int raspberrypi_edid_preferred_timing(
  const struct raspberrypi_edid_s *edid, uint32_t *pixel_hz,
  struct bcm2711_hdmi_timing_s *timing)
{
  (void)edid;
  *pixel_hz = UINT32_C(25000000);
  memset(timing, 0, sizeof(*timing));
  timing->hdisplay = 1024u;
  timing->vdisplay = 768u;
  return 0;
}

static void reset(void)
{
  g_interrupt = false;
  g_pipeline_init = g_pipeline_start_edid = g_pipeline_stop = 0u;
  g_pipeline_close = g_pipeline_recover = 0u;
  g_hpd_init = g_hpd_start = g_hpd_observe = g_hpd_service = 0u;
  g_hpd_stop = g_hpd_close = g_hpd_recover = 0u;
  g_l2_controller_init = g_l2_init = g_l2_start = g_l2_stop = 0u;
  g_l2_close = g_l2_controller_close = 0u;
  g_pipeline_start_result = 0;
  g_pipeline_stop_result = 0;
  g_hpd_observe_result = 0;
  g_hpd_service_result = 0;
  g_l2_start_result = 0;
  g_hpd_start_result = 0;
  g_hpd_stop_result = 0;
  g_connected = false;
  g_peek = 0u;
  g_hpd_pending = 0u;
  g_service_connected = 0;
  g_framebuffer_init = g_framebuffer_get_surface = g_framebuffer_close = 0u;
  g_framebuffer_init_result = 0;
  g_edid_read_result = 0;
  g_framebuffer_attach = g_framebuffer_detach = 0u;
  g_framebuffer_attach_result = 0;
  g_vsync_arm = g_vsync_disarm = g_vsync_take = 0u;
  g_vsync_events = 0u;
  g_pipeline_prepare_flip = g_pipeline_commit_flip = 0u;
  g_pipeline_poll_flip = g_pipeline_abort_flip = 0u;
  g_flip_allocations = g_flip_frees = 0u;
  g_flip_dma = UINT32_C(0xc0400000);
  g_flip_allocate_result = 0;
  g_flip_poll_result = 0;
}

static struct raspi4b_hdmi_display_config_s make_config(void)
{
  struct raspi4b_hdmi_display_config_s config;

  memset(&config, 0, sizeof(config));
  config.pipeline.port = 0u;
  config.pipeline.hvs_channel = 0u;
  config.pipeline.dlist_dword = 0u;
  config.flip_ops = &g_test_flip_ops;
  return config;
}

static void test_lifecycle(void)
{
  struct raspi4b_hdmi_display_s display;
  struct raspi4b_hdmi_display_config_s config;
  struct bcm2835_framebuffer_surface_s surface;
  bool connected;
  bool reconnect;

  memset(&display, 0, sizeof(display));
  memset(&surface, 0, sizeof(surface));
  reset();
  config = make_config();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  assert(g_pipeline_init == 1u && g_l2_controller_init == 1u &&
         g_l2_init == 1u && g_hpd_init == 1u);
  assert(g_hpd_start == 0u && g_l2_start == 0u && g_hpd_observe == 0u);
  g_connected = true;
  assert(raspi4b_hdmi_display_start(&display, &surface, &connected) == 0);
  assert(connected && g_l2_start == 1u && g_hpd_start == 1u &&
         g_hpd_observe == 1u && g_pipeline_start_edid == 1u);
  g_service_connected = 0;
  g_peek = 1u;
  assert(raspi4b_hdmi_display_service(&display, &connected, &reconnect) == 0);
  assert(!connected && !reconnect && g_pipeline_stop == 1u);
  g_service_connected = 1;
  g_peek = 1u;
  assert(raspi4b_hdmi_display_service(&display, &connected, &reconnect) == 0);
  assert(connected && reconnect && g_pipeline_start_edid == 1u);
  g_peek = 0u;
  assert(raspi4b_hdmi_display_service(&display, &connected, &reconnect) ==
         -ENOENT);
  assert(raspi4b_hdmi_display_stop(&display) == 0);
  assert(g_hpd_stop == 1u && g_l2_stop == 1u);
  assert(!display.l2.session.active);
  assert(raspi4b_hdmi_display_close(&display) == 0);
  assert(g_hpd_close == 1u && g_l2_close == 1u &&
         g_l2_controller_close == 1u && g_pipeline_close == 1u);
}

static void test_failures(void)
{
  struct raspi4b_hdmi_display_s display;
  struct raspi4b_hdmi_display_config_s config;
  struct bcm2835_framebuffer_surface_s surface;
  bool connected;
  bool reconnect;

  memset(&display, 0, sizeof(display));
  memset(&surface, 0, sizeof(surface));
  reset();
  config = make_config();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_l2_start_result = -EIO;
  assert(raspi4b_hdmi_display_start(&display, &surface, &connected) == -EIO);
  assert(display.fault);
  assert(raspi4b_hdmi_display_recover_close(&display) == 0);
  assert(raspi4b_hdmi_display_close(&display) == 0);

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_hpd_start_result = -EIO;
  assert(raspi4b_hdmi_display_start(&display, &surface, &connected) == -EIO);
  assert(g_l2_stop == 1u);
  g_hpd_start_result = 0;
  assert(raspi4b_hdmi_display_recover_close(&display) == 0);
  assert(raspi4b_hdmi_display_close(&display) == 0);

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_hpd_observe_result = -EIO;
  assert(raspi4b_hdmi_display_start(&display, &surface, &connected) == -EIO);
  assert(raspi4b_hdmi_display_recover_close(&display) == 0);
  assert(raspi4b_hdmi_display_close(&display) == 0);

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_connected = true;
  g_pipeline_start_result = -EIO;
  assert(raspi4b_hdmi_display_start(&display, &surface, &connected) == -EIO);
  assert(raspi4b_hdmi_display_recover_close(&display) == 0);
  assert(raspi4b_hdmi_display_close(&display) == 0);

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_connected = true;
  assert(raspi4b_hdmi_display_start(&display, &surface, &connected) == 0);
  g_pipeline_stop_result = -EIO;
  g_service_connected = 0;
  g_peek = 1u;
  assert(raspi4b_hdmi_display_service(&display, &connected, &reconnect) ==
         -EIO);
  assert(display.fault);
  g_pipeline_stop_result = 0;
  assert(raspi4b_hdmi_display_recover_close(&display) == 0);
  assert(raspi4b_hdmi_display_close(&display) == 0);

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_hpd_observe_result = -EIO;
  assert(raspi4b_hdmi_display_start(&display, &surface, &connected) == -EIO);
  assert(g_hpd_stop == 1u && g_l2_stop == 1u);
  assert(!display.l2.session.active);
  g_hpd_observe_result = 0;
  assert(raspi4b_hdmi_display_recover_close(&display) == 0);
  assert(raspi4b_hdmi_display_close(&display) == 0);

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_connected = true;
  assert(raspi4b_hdmi_display_start(&display, &surface, &connected) == 0);
  g_service_connected = 1;
  g_peek = 1u;
  assert(raspi4b_hdmi_display_service(&display, &connected, &reconnect) == 0);
  assert(g_pipeline_start_edid == 1u);
  assert(raspi4b_hdmi_display_close(&display) == 0);
}

static void test_edid_negotiation(void)
{
  struct raspi4b_hdmi_display_s display;
  struct raspi4b_hdmi_display_config_s config;
  bool connected;
  bool reconnect;

  memset(&display, 0, sizeof(display));
  reset();
  config = make_config();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_connected = false;
  assert(raspi4b_hdmi_display_start_edid(&display, &connected) == 0);
  assert(!connected && g_framebuffer_init == 0u);
  assert(g_peek == 0u);

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_connected = true;
  assert(raspi4b_hdmi_display_start_edid(&display, &connected) == 0);
  assert(g_framebuffer_attach == 1u && display.framebuffer_published);
  g_service_connected = 0;
  g_peek = 1u;
  assert(raspi4b_hdmi_display_service(&display, &connected, &reconnect) == 0);
  assert(!connected && g_framebuffer_close == 1u &&
         g_framebuffer_detach == 1u && !display.framebuffer_published &&
         !display.framebuffer_started && !display.video_started);
  g_service_connected = 1;
  g_peek = 1u;
  assert(raspi4b_hdmi_display_service(&display, &connected, &reconnect) == 0);
  assert(connected && reconnect && !display.framebuffer_started);
  assert(raspi4b_hdmi_display_start_edid(&display, &connected) == 0);
  assert(g_framebuffer_init == 2u && display.framebuffer_started);
  assert(g_framebuffer_attach == 2u && display.framebuffer_published);
  assert(g_framebuffer_get_surface == 2u && g_pipeline_start_edid == 2u);
  display.hpd.started = true;
  g_vsync_events = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(raspi4b_hdmi_display_arm_vsync(&display, false) == 0 &&
         g_vsync_arm == 1u);
  assert(raspi4b_hdmi_display_take_vsync(
    &display, BCM2711_PIXELVALVE_EVENT_ALL) ==
    BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(raspi4b_hdmi_display_disarm_vsync(&display) == 0 &&
         g_vsync_disarm == 1u);
  assert(display.framebuffer.bus.surface.width == 1024u);
  assert(display.framebuffer.bus.surface.height == 768u);
  assert(raspi4b_hdmi_display_stop(&display) == 0);
  assert(g_framebuffer_close == 2u && g_framebuffer_detach == 2u &&
         g_pipeline_stop == 2u);
  assert(raspi4b_hdmi_display_close(&display) == 0);

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_connected = true;
  g_framebuffer_init_result = -EIO;
  assert(raspi4b_hdmi_display_start_edid(&display, &connected) == -EIO);
  assert(display.fault);
  assert(raspi4b_hdmi_display_recover_close(&display) == 0);
  assert(raspi4b_hdmi_display_close(&display) == 0);

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  display.hotplug_started = true;
  display.framebuffer_started = true;
  display.framebuffer.identity = &display.framebuffer;
  display.framebuffer.ready = true;
  assert(raspi4b_hdmi_display_recover_close(&display) == 0);
  assert(g_framebuffer_close == 1u);
  assert(raspi4b_hdmi_display_close(&display) == 0);
}

static void test_flip_lifecycle(void)
{
  struct raspi4b_hdmi_display_s display;
  struct raspi4b_hdmi_display_config_s config = make_config();
  bool connected;

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_connected = true;
  assert(raspi4b_hdmi_display_start_edid(&display, &connected) == 0);
  assert(raspi4b_hdmi_display_prepare_flip(&display, 64u) == -EBUSY);
  assert(raspi4b_hdmi_display_commit_flip(&display) == -EBUSY);
  assert(raspi4b_hdmi_display_poll_flip(&display) == -EBUSY);
  assert(raspi4b_hdmi_display_abort_flip(&display) == -EBUSY);

  display.hpd.started = true;
  assert(raspi4b_hdmi_display_arm_vsync(&display, false) == 0);
  assert(raspi4b_hdmi_display_prepare_flip(&display, 64u) == 0);
  assert(display.flip_started && !display.flip_committed &&
         g_pipeline_prepare_flip == 2u && g_flip_allocations == 1u);
  assert(raspi4b_hdmi_display_commit_flip(&display) == 0);
  assert(display.flip_committed && g_pipeline_commit_flip == 1u);
  assert(raspi4b_hdmi_display_abort_flip(&display) == -EBUSY);
  g_flip_poll_result = -EAGAIN;
  assert(raspi4b_hdmi_display_poll_flip(&display) == -EAGAIN);
  assert(display.flip_committed && display.flip.completions == 0u);
  g_flip_poll_result = 0;
  assert(raspi4b_hdmi_display_poll_flip(&display) == 0);
  assert(!display.flip_committed && g_pipeline_poll_flip == 2u);
  assert(display.flip_started && g_flip_frees == 0u);
  assert(raspi4b_hdmi_display_prepare_flip(&display, 32u) == 0 &&
         g_pipeline_prepare_flip == 4u);
  assert(raspi4b_hdmi_display_abort_flip(&display) == 0 &&
         display.flip_started && !display.flip_committed);
  assert(raspi4b_hdmi_display_stop(&display) == 0);
  assert(g_pipeline_stop >= 1u && g_flip_frees == 1u &&
         !display.flip_started);
  assert(raspi4b_hdmi_display_close(&display) == 0);

  memset(&display, 0, sizeof(display));
  reset();
  assert(raspi4b_hdmi_display_initialize(&display, &config) == 0);
  g_connected = true;
  assert(raspi4b_hdmi_display_start_edid(&display, &connected) == 0);
  display.hpd.started = true;
  assert(raspi4b_hdmi_display_arm_vsync(&display, false) == 0);
  assert(raspi4b_hdmi_display_prepare_flip(&display, 64u) == 0);
  assert(raspi4b_hdmi_display_commit_flip(&display) == 0);
  assert(raspi4b_hdmi_display_stop(&display) == 0);
  assert(display.identity != NULL && g_flip_frees == 1u);
  assert(raspi4b_hdmi_display_close(&display) == 0);
}

int main(void)
{
  test_lifecycle();
  test_failures();
  test_edid_negotiation();
  test_flip_lifecycle();
  puts("Pi 4B HDMI HPD display service tests passed.");
  return 0;
}
