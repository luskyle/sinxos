/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_vec_pipeline.h"

enum event_e
{
  EV_HVS_INIT,
  EV_PV_INIT,
  EV_VEC_INIT,
  EV_FLUSH,
  EV_HVS_START,
  EV_VEC_PREPARE,
  EV_PV_START,
  EV_VEC_ENABLE,
  EV_VEC_DISABLE,
  EV_PV_STOP,
  EV_HVS_STOP,
  EV_VEC_RELEASE,
  EV_VEC_RECOVER_OUTPUT,
  EV_VEC_RECOVER,
  EV_PV_RECOVER,
  EV_HVS_RECOVER,
  EV_VSYNC_EVENTS_INIT,
  EV_VSYNC_IRQ_INIT,
  EV_VSYNC_ARM,
  EV_VSYNC_ATTACH,
  EV_VSYNC_ENABLE,
  EV_VSYNC_DISABLE,
  EV_VSYNC_EVENTS_DISARM,
  EV_VSYNC_DETACH,
  EV_VSYNC_EVENTS_UNINIT,
  EV_VSYNC_IRQ_CLOSE,
  EV_VSYNC_IRQ_RECOVER,
  EV_VSYNC_EVENTS_RECOVER,
  EV_VEC_CLOSE,
  EV_PV_CLOSE,
  EV_HVS_CLOSE
};

enum failure_e
{
  FAIL_NONE = 0,
  FAIL_HVS_INIT,
  FAIL_PV_INIT,
  FAIL_VEC_INIT,
  FAIL_HVS_START,
  FAIL_VEC_PREPARE,
  FAIL_PV_START,
  FAIL_VEC_ENABLE,
  FAIL_VEC_DISABLE,
  FAIL_PV_STOP,
  FAIL_HVS_STOP,
  FAIL_VEC_RELEASE,
  FAIL_VEC_RECOVER_OUTPUT,
  FAIL_VEC_RECOVER,
  FAIL_PV_RECOVER,
  FAIL_HVS_RECOVER,
  FAIL_VEC_CLOSE,
  FAIL_PV_CLOSE,
  FAIL_HVS_CLOSE
};

static enum event_e g_events[128];
static unsigned int g_event_count;
static enum failure_e g_fail;
static bool g_interrupt;
static bool g_fail_flush;
static enum bcm2711_hvs_output_e g_hvs_output;
static uint32_t g_hvs_channel;
static uint32_t g_hvs_dlist;
static unsigned int g_pv_port;
static bool g_pv_double;
static enum bcm2711_hvs_format_e g_fb_format;
static uint32_t g_fb_dma;
static uint32_t g_fb_width;
static uint32_t g_fb_height;
static uint32_t g_vsync_pending;
static bool g_fail_vsync_enable;
static bool g_fail_vsync_disable;
static struct bcm2711_pixelvalve_events_s *g_vsync_events;

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

static bool fail(enum failure_e value)
{
  if (g_fail == value)
    {
      g_fail = FAIL_NONE;
      return true;
    }
  return false;
}

static void clear_events(void)
{
  g_event_count = 0u;
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

int raspi4b_hvs_initialize(
  struct raspi4b_hvs_s *session, enum bcm2711_hvs_output_e output,
  uint32_t channel, uint32_t dlist_dword)
{
  event(EV_HVS_INIT);
  g_hvs_output = output;
  g_hvs_channel = channel;
  g_hvs_dlist = dlist_dword;
  if (fail(FAIL_HVS_INIT))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->controller.config.output = output;
  session->controller.config.channel = channel;
  session->controller.config.dlist_dword = dlist_dword;
  session->controller.identity = &session->controller;
  session->controller.ready = true;
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_hvs_start(struct raspi4b_hvs_s *session,
                      const struct bcm2711_hvs_framebuffer_s *framebuffer)
{
  event(EV_HVS_START);
  g_fb_format = framebuffer->format;
  g_fb_dma = framebuffer->dma_address;
  g_fb_width = framebuffer->width;
  g_fb_height = framebuffer->height;
  if (fail(FAIL_HVS_START))
    {
      session->controller.active = true;
      session->controller.fault = true;
      session->fault = true;
      return -EIO;
    }
  session->controller.framebuffer = *framebuffer;
  session->controller.active = true;
  return 0;
}

int raspi4b_hvs_stop(struct raspi4b_hvs_s *session)
{
  event(EV_HVS_STOP);
  if (fail(FAIL_HVS_STOP))
    {
      session->controller.fault = true;
      session->fault = true;
      return -EIO;
    }
  session->controller.active = false;
  return 0;
}

int raspi4b_hvs_recover_close(struct raspi4b_hvs_s *session)
{
  event(EV_HVS_RECOVER);
  if (fail(FAIL_HVS_RECOVER))
    {
      session->controller.fault = true;
      session->fault = true;
      return -EIO;
    }
  session->controller.active = false;
  session->controller.fault = false;
  session->fault = false;
  return 0;
}

int raspi4b_hvs_close(struct raspi4b_hvs_s *session)
{
  event(EV_HVS_CLOSE);
  if (fail(FAIL_HVS_CLOSE))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_pixelvalve_initialize(
  struct raspi4b_pixelvalve_s *session, unsigned int port,
  bool double_clock)
{
  event(EV_PV_INIT);
  g_pv_port = port;
  g_pv_double = double_clock;
  if (fail(FAIL_PV_INIT))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->port = (uint8_t)port;
  session->controller.config.variant = BCM2711_PIXELVALVE_VEC;
  session->controller.config.double_clock = double_clock;
  session->controller.identity = &session->controller;
  session->controller.ready = true;
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_pixelvalve_start(
  struct raspi4b_pixelvalve_s *session,
  const struct bcm2711_pixelvalve_timing_s *timing)
{
  (void)timing;
  event(EV_PV_START);
  if (fail(FAIL_PV_START))
    {
      session->controller.active = true;
      session->controller.fault = true;
      return -EIO;
    }
  session->controller.active = true;
  return 0;
}

int raspi4b_pixelvalve_stop(struct raspi4b_pixelvalve_s *session)
{
  event(EV_PV_STOP);
  if (fail(FAIL_PV_STOP))
    {
      session->controller.fault = true;
      return -EIO;
    }
  session->controller.active = false;
  return 0;
}

int raspi4b_pixelvalve_recover_close(
  struct raspi4b_pixelvalve_s *session)
{
  event(EV_PV_RECOVER);
  if (fail(FAIL_PV_RECOVER))
    {
      session->controller.fault = true;
      return -EIO;
    }
  session->controller.active = false;
  session->controller.fault = false;
  return 0;
}

int raspi4b_pixelvalve_close(struct raspi4b_pixelvalve_s *session)
{
  event(EV_PV_CLOSE);
  if (fail(FAIL_PV_CLOSE))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_vec_initialize(struct raspi4b_vec_s *session)
{
  event(EV_VEC_INIT);
  if (fail(FAIL_VEC_INIT))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->controller.identity = &session->controller;
  session->controller.ready = true;
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_vec_prepare(struct raspi4b_vec_s *session,
                        enum bcm2711_vec_mode_e mode,
                        const struct bcm2711_vec_timing_s *timing)
{
  (void)mode;
  (void)timing;
  event(EV_VEC_PREPARE);
  if (fail(FAIL_VEC_PREPARE))
    {
      session->fault = true;
      return -EIO;
    }
  session->prepared = true;
  session->power_initialized = true;
  session->clock_initialized = true;
  session->clock_acquired = true;
  return 0;
}

int raspi4b_vec_enable(struct raspi4b_vec_s *session)
{
  event(EV_VEC_ENABLE);
  if (fail(FAIL_VEC_ENABLE))
    {
      session->prepared = false;
      session->controller.active = true;
      session->controller.fault = true;
      session->fault = true;
      return -EIO;
    }
  session->prepared = false;
  session->controller.active = true;
  return 0;
}

int raspi4b_vec_disable(struct raspi4b_vec_s *session)
{
  event(EV_VEC_DISABLE);
  if (fail(FAIL_VEC_DISABLE))
    {
      session->controller.fault = true;
      session->fault = true;
      return -EIO;
    }
  session->controller.active = false;
  session->prepared = true;
  return 0;
}

int raspi4b_vec_release(struct raspi4b_vec_s *session)
{
  event(EV_VEC_RELEASE);
  if (fail(FAIL_VEC_RELEASE))
    {
      session->fault = true;
      return -EIO;
    }
  session->prepared = false;
  session->power_initialized = false;
  session->clock_initialized = false;
  session->clock_acquired = false;
  session->clock_state_known = false;
  return 0;
}

int raspi4b_vec_recover_output(struct raspi4b_vec_s *session)
{
  event(EV_VEC_RECOVER_OUTPUT);
  if (fail(FAIL_VEC_RECOVER_OUTPUT))
    {
      session->controller.fault = true;
      session->fault = true;
      return -EIO;
    }
  session->controller.active = false;
  session->controller.fault = false;
  session->prepared = true;
  return 0;
}

int raspi4b_vec_recover_close(struct raspi4b_vec_s *session)
{
  event(EV_VEC_RECOVER);
  if (fail(FAIL_VEC_RECOVER))
    {
      session->fault = true;
      return -EIO;
    }
  session->controller.active = false;
  session->controller.fault = false;
  session->prepared = false;
  session->power_initialized = false;
  session->clock_initialized = false;
  session->clock_acquired = false;
  session->clock_state_known = false;
  session->fault = false;
  return 0;
}

int raspi4b_vec_close(struct raspi4b_vec_s *session)
{
  event(EV_VEC_CLOSE);
  if (fail(FAIL_VEC_CLOSE))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_pixelvalve_events_initialize(
  struct bcm2711_pixelvalve_events_s *events,
  struct bcm2711_pixelvalve_s *pixelvalve, uint32_t mask)
{
  event(EV_VSYNC_EVENTS_INIT);
  memset(events, 0, sizeof(*events));
  events->identity = events;
  events->pixelvalve = pixelvalve;
  events->owned_events = mask;
  events->ready = true;
  g_vsync_events = events;
  return 0;
}

int bcm2711_pixelvalve_events_arm(
  struct bcm2711_pixelvalve_events_s *events)
{
  event(EV_VSYNC_ARM);
  assert(events->identity == events && events->ready);
  events->armed = true;
  return 0;
}

int bcm2711_pixelvalve_events_disarm(
  struct bcm2711_pixelvalve_events_s *events)
{
  event(EV_VSYNC_EVENTS_DISARM);
  assert(events->armed);
  events->armed = false;
  return 0;
}

int bcm2711_pixelvalve_events_recover_close(
  struct bcm2711_pixelvalve_events_s *events)
{
  event(EV_VSYNC_EVENTS_RECOVER);
  events->armed = false;
  events->fault = false;
  return 0;
}

int bcm2711_pixelvalve_events_uninitialize(
  struct bcm2711_pixelvalve_events_s *events)
{
  event(EV_VSYNC_EVENTS_UNINIT);
  if (events->armed || events->pending != 0u)
    {
      return -EBUSY;
    }
  memset(events, 0, sizeof(*events));
  return 0;
}

uint32_t bcm2711_pixelvalve_events_take(
  struct bcm2711_pixelvalve_events_s *events, uint32_t mask)
{
  uint32_t value = events->pending & mask;
  events->pending &= ~mask;
  return value;
}

int raspi4b_pixelvalve_irq_initialize(
  struct raspi4b_pixelvalve_irq_s *owner)
{
  event(EV_VSYNC_IRQ_INIT);
  memset(owner, 0, sizeof(*owner));
  owner->identity = owner;
  owner->ready = true;
  owner->router.identity = &owner->router;
  owner->router.ready = true;
  return 0;
}

int raspi4b_pixelvalve_irq_attach(
  struct raspi4b_pixelvalve_irq_s *owner,
  const struct raspi4b_pixelvalve_s *session,
  struct bcm2711_pixelvalve_events_s *events)
{
  event(EV_VSYNC_ATTACH);
  assert(owner != NULL && session != NULL && session->port == 3u &&
         events->pixelvalve == &session->controller);
  owner->router.active_ports |= UINT32_C(1) << 3;
  g_vsync_events = events;
  return 0;
}

int raspi4b_pixelvalve_irq_enable(struct raspi4b_pixelvalve_irq_s *owner)
{
  event(EV_VSYNC_ENABLE);
  if (g_fail_vsync_enable)
    {
      g_fail_vsync_enable = false;
      owner->router.fault = true;
      owner->router.last_error = -EIO;
      return -EIO;
    }
  return 0;
}

int raspi4b_pixelvalve_irq_disable(struct raspi4b_pixelvalve_irq_s *owner)
{
  event(EV_VSYNC_DISABLE);
  if (g_fail_vsync_disable)
    {
      g_fail_vsync_disable = false;
      owner->router.fault = true;
      owner->router.last_error = -EIO;
      return -EIO;
    }
  return 0;
}

int raspi4b_pixelvalve_irq_detach(
  struct raspi4b_pixelvalve_irq_s *owner,
  const struct raspi4b_pixelvalve_s *session)
{
  event(EV_VSYNC_DETACH);
  assert(session != NULL && session->port == 3u);
  owner->router.active_ports = 0u;
  return 0;
}

int raspi4b_pixelvalve_irq_close(struct raspi4b_pixelvalve_irq_s *owner)
{
  event(EV_VSYNC_IRQ_CLOSE);
  memset(owner, 0, sizeof(*owner));
  return 0;
}

int raspi4b_pixelvalve_irq_recover_close(
  struct raspi4b_pixelvalve_irq_s *owner)
{
  event(EV_VSYNC_IRQ_RECOVER);
  owner->router.fault = false;
  owner->router.active_ports = 0u;
  return 0;
}

uint32_t raspi4b_pixelvalve_irq_take(
  struct raspi4b_pixelvalve_irq_s *owner, unsigned int port, uint32_t mask)
{
  uint32_t value = g_vsync_pending & mask;

  assert(port == 3u);
  g_vsync_pending &= ~mask;
  if (g_vsync_events != NULL)
    {
      value |= bcm2711_pixelvalve_events_take(g_vsync_events, mask);
    }
  (void)owner;
  return value;
}

int bcm2835_framebuffer_surface_flush_all(
  struct bcm2835_framebuffer_surface_s *surface)
{
  assert(surface != NULL && surface->active);
  event(EV_FLUSH);
  return g_fail_flush ? -EIO : 0;
}

static struct bcm2711_vec_timing_s make_timing(bool pal)
{
  struct bcm2711_vec_timing_s timing =
  {
    pal ? 704u : 640u, pal ? 720u : 656u,
    pal ? 816u : 752u, pal ? 864u : 858u,
    pal ? 288u : 240u, pal ? 289u : 241u,
    pal ? 292u : 244u, pal ? 312u : 262u, false
  };
  return timing;
}

static struct bcm2711_hvs_framebuffer_s make_framebuffer(bool pal)
{
  struct bcm2711_hvs_framebuffer_s framebuffer =
  {
    UINT32_C(0x100000), pal ? 704u : 640u, pal ? 288u : 240u,
    pal ? 2816u : 2560u, BCM2711_HVS_FORMAT_ARGB8888
  };
  return framebuffer;
}

static struct raspi4b_vec_pipeline_config_s make_config(void)
{
  struct raspi4b_vec_pipeline_config_s config = { 1u, 32u };
  return config;
}

static void reset_model(void)
{
  g_event_count = 0u;
  g_fail = FAIL_NONE;
  g_interrupt = false;
  g_fail_flush = false;
  g_hvs_output = BCM2711_HVS_OUTPUT_0;
  g_hvs_channel = 0u;
  g_hvs_dlist = 0u;
  g_pv_port = 0u;
  g_pv_double = true;
  g_fb_format = BCM2711_HVS_FORMAT_XRGB8888;
  g_fb_dma = 0u;
  g_fb_width = 0u;
  g_fb_height = 0u;
  g_vsync_pending = 0u;
  g_fail_vsync_enable = false;
  g_fail_vsync_disable = false;
  g_vsync_events = NULL;
}

static void initialize_ok(struct raspi4b_vec_pipeline_s *pipeline)
{
  struct raspi4b_vec_pipeline_config_s config = make_config();

  reset_model();
  memset(pipeline, 0, sizeof(*pipeline));
  assert(raspi4b_vec_pipeline_initialize(pipeline, &config) == 0);
  assert(pipeline->identity == pipeline && pipeline->ready);
  assert(g_hvs_output == BCM2711_HVS_OUTPUT_1 &&
         g_hvs_channel == 1u && g_hvs_dlist == 32u &&
         g_pv_port == 3u && !g_pv_double);
  assert(g_event_count == 3u && g_events[0] == EV_HVS_INIT &&
         g_events[1] == EV_PV_INIT && g_events[2] == EV_VEC_INIT);
  clear_events();
}

static void test_initialize(void)
{
  struct raspi4b_vec_pipeline_config_s config = make_config();
  struct raspi4b_vec_pipeline_s pipeline;

  reset_model();
  memset(&pipeline, 0, sizeof(pipeline));
  assert(raspi4b_vec_pipeline_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_vec_pipeline_initialize(&pipeline, NULL) == -EINVAL);
  config.hvs_channel = 0u;
  assert(raspi4b_vec_pipeline_initialize(&pipeline, &config) == -EINVAL);
  config.hvs_channel = 2u;
  assert(raspi4b_vec_pipeline_initialize(&pipeline, &config) == -EINVAL);
  config.hvs_channel = 1u;
  g_fail = FAIL_HVS_INIT;
  assert(raspi4b_vec_pipeline_initialize(&pipeline, &config) == -EIO);
  assert(pipeline.identity == NULL);
  reset_model();
  g_fail = FAIL_PV_INIT;
  assert(raspi4b_vec_pipeline_initialize(&pipeline, &config) == -EIO);
  assert(pipeline.identity == NULL);
  reset_model();
  g_fail = FAIL_VEC_INIT;
  assert(raspi4b_vec_pipeline_initialize(&pipeline, &config) == -EIO);
  assert(pipeline.identity == NULL);
  reset_model();
  memset(&pipeline, 0, sizeof(pipeline));
  assert(raspi4b_vec_pipeline_initialize(&pipeline, &config) == 0);
  assert(raspi4b_vec_pipeline_initialize(&pipeline, &config) == -EBUSY);
  assert(raspi4b_vec_pipeline_close(&pipeline) == 0 &&
         pipeline.identity == NULL);
}

static void test_start_stop_order(void)
{
  struct bcm2711_vec_timing_s timing = make_timing(false);
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer(false);
  struct bcm2711_hvs_framebuffer_s bad = framebuffer;
  struct raspi4b_vec_pipeline_s pipeline;

  initialize_ok(&pipeline);
  assert(raspi4b_vec_pipeline_start(&pipeline, NULL,
                                    BCM2711_VEC_NTSC, &timing) == -EINVAL);
  assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                    BCM2711_VEC_NTSC, NULL) == -EINVAL);
  bad.width = 638u;
  assert(raspi4b_vec_pipeline_start(&pipeline, &bad,
                                    BCM2711_VEC_NTSC, &timing) == -EINVAL);
  bad = framebuffer;
  bad.height = 288u;
  assert(raspi4b_vec_pipeline_start(&pipeline, &bad,
                                    BCM2711_VEC_NTSC, &timing) == -EINVAL);
  timing.htotal = 864u;
  assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                    BCM2711_VEC_NTSC, &timing) == -EINVAL);
  assert(g_event_count == 0u);

  reset_model();
  memset(&pipeline, 0, sizeof(pipeline));
  {
    struct raspi4b_vec_pipeline_config_s config = make_config();

    assert(raspi4b_vec_pipeline_initialize(&pipeline, &config) == 0);
  }
  clear_events();
  timing = make_timing(false);
  assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                    BCM2711_VEC_NTSC, &timing) == 0);
  assert(g_event_count == 4u && g_events[0] == EV_HVS_START &&
         g_events[1] == EV_VEC_PREPARE && g_events[2] == EV_PV_START &&
         g_events[3] == EV_VEC_ENABLE);
  assert(pipeline.hvs_started && pipeline.vec_prepared &&
         pipeline.pixelvalve_started && pipeline.vec_enabled &&
         !pipeline.fault && pipeline.vec.controller.active);
  clear_events();
  assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                    BCM2711_VEC_NTSC, &timing) == -EBUSY);
  assert(g_event_count == 0u);
  assert(raspi4b_vec_pipeline_stop(&pipeline) == 0);
  assert(g_event_count == 4u && g_events[0] == EV_VEC_DISABLE &&
         g_events[1] == EV_PV_STOP && g_events[2] == EV_HVS_STOP &&
         g_events[3] == EV_VEC_RELEASE);
  assert(!pipeline.hvs_started && !pipeline.vec_prepared &&
         !pipeline.pixelvalve_started && !pipeline.vec_enabled &&
         !pipeline.fault);
  clear_events();
  assert(raspi4b_vec_pipeline_close(&pipeline) == 0);
  assert(g_event_count == 3u && g_events[0] == EV_VEC_CLOSE &&
         g_events[1] == EV_PV_CLOSE && g_events[2] == EV_HVS_CLOSE);
}

static void test_surface_adapter(void)
{
  struct bcm2711_vec_timing_s timing = make_timing(false);
  struct raspi4b_vec_pipeline_s pipeline;
  struct bcm2835_framebuffer_surface_s surface;

  memset(&surface, 0, sizeof(surface));
  surface.active = true;
  surface.bus_address = UINT32_C(0x200000);
  surface.width = 640u;
  surface.height = 240u;
  surface.pitch_bytes = 2560u;
  surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;

  initialize_ok(&pipeline);
  surface.active = false;
  assert(raspi4b_vec_pipeline_start_surface(&pipeline, &surface,
                                            BCM2711_VEC_NTSC, &timing) ==
         -ENODEV);
  surface.active = true;
  surface.width = 639u;
  assert(raspi4b_vec_pipeline_start_surface(&pipeline, &surface,
                                            BCM2711_VEC_NTSC, &timing) ==
         -EINVAL);
  surface.width = 640u;
  surface.pixel_order = BCM2835_FRAMEBUFFER_RGB;
  assert(raspi4b_vec_pipeline_start_surface(&pipeline, &surface,
                                            BCM2711_VEC_NTSC, &timing) ==
         -ENOTSUP);
  surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_REVERSED;
  assert(raspi4b_vec_pipeline_start_surface(&pipeline, &surface,
                                            BCM2711_VEC_NTSC, &timing) ==
         -ENOTSUP);
  assert(g_event_count == 0u);
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  g_fail_flush = true;
  assert(raspi4b_vec_pipeline_start_surface(&pipeline, &surface,
                                            BCM2711_VEC_NTSC, &timing) ==
         -EIO);
  assert(g_event_count == 1u && g_events[0] == EV_FLUSH);
  g_fail_flush = false;
  clear_events();
  assert(raspi4b_vec_pipeline_start_surface(&pipeline, &surface,
                                            BCM2711_VEC_NTSC, &timing) == 0);
  assert(g_event_count == 5u && g_events[0] == EV_FLUSH &&
         g_events[1] == EV_HVS_START && g_fb_format ==
         BCM2711_HVS_FORMAT_XRGB8888 && g_fb_dma == surface.bus_address &&
         g_fb_width == 640u && g_fb_height == 240u);
  assert(raspi4b_vec_pipeline_close(&pipeline) == 0);

  initialize_ok(&pipeline);
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_ENABLED;
  assert(raspi4b_vec_pipeline_start_surface(&pipeline, &surface,
                                            BCM2711_VEC_NTSC, &timing) == 0);
  assert(g_fb_format == BCM2711_HVS_FORMAT_ARGB8888);
  assert(raspi4b_vec_pipeline_close(&pipeline) == 0);
}

static void expect_recover(enum failure_e failure,
                           const enum event_e *events,
                           unsigned int count)
{
  struct bcm2711_vec_timing_s timing = make_timing(false);
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer(false);
  struct raspi4b_vec_pipeline_s pipeline;
  unsigned int index;

  initialize_ok(&pipeline);
  g_fail = failure;
  assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                    BCM2711_VEC_NTSC, &timing) == -EIO);
  assert(pipeline.fault);
  clear_events();
  assert(raspi4b_vec_pipeline_recover_close(&pipeline) == 0);
  assert(g_event_count == count);
  for (index = 0; index < count; index++)
    {
      assert(g_events[index] == events[index]);
    }
  assert(pipeline.identity == NULL && !pipeline.ready);
  assert(g_fail == FAIL_NONE);
}

static void test_start_failure_recovery(void)
{
  static const enum event_e hvs_only[] = { EV_HVS_RECOVER };
  static const enum event_e prepare_fail[] =
    { EV_HVS_RECOVER, EV_VEC_RECOVER };
  static const enum event_e pv_fail[] =
    { EV_PV_RECOVER, EV_HVS_RECOVER, EV_VEC_RECOVER };
  static const enum event_e vec_fail[] =
    { EV_VEC_RECOVER_OUTPUT, EV_PV_RECOVER, EV_HVS_RECOVER,
      EV_VEC_RECOVER };
  struct bcm2711_vec_timing_s timing = make_timing(false);
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer(false);
  struct raspi4b_vec_pipeline_s pipeline;

  expect_recover(FAIL_HVS_START, hvs_only, 1u);
  expect_recover(FAIL_VEC_PREPARE, prepare_fail, 2u);
  expect_recover(FAIL_PV_START, pv_fail, 3u);
  expect_recover(FAIL_VEC_ENABLE, vec_fail, 4u);

  initialize_ok(&pipeline);
  g_fail = FAIL_VEC_ENABLE;
  assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                    BCM2711_VEC_NTSC, &timing) == -EIO);
  g_fail = FAIL_HVS_RECOVER;
  assert(raspi4b_vec_pipeline_recover_close(&pipeline) == -EIO);
  assert(pipeline.fault);
  g_fail = FAIL_NONE;
  clear_events();
  assert(raspi4b_vec_pipeline_recover_close(&pipeline) == 0);
  assert(g_event_count == 2u && g_events[0] == EV_HVS_RECOVER &&
         g_events[1] == EV_VEC_RECOVER);
}

static void test_stop_failures(void)
{
  static const enum event_e disable_fail[] =
    { EV_VEC_RECOVER_OUTPUT, EV_PV_RECOVER, EV_HVS_RECOVER,
      EV_VEC_RECOVER };
  static const enum event_e pv_fail[] =
    { EV_PV_RECOVER, EV_HVS_RECOVER, EV_VEC_RECOVER };
  static const enum event_e hvs_fail[] =
    { EV_HVS_RECOVER, EV_VEC_RECOVER };
  static const enum event_e release_fail[] = { EV_VEC_RECOVER };
  struct bcm2711_vec_timing_s timing = make_timing(true);
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer(true);
  struct raspi4b_vec_pipeline_s pipeline;
  const enum event_e *expected[] =
  {
    disable_fail, pv_fail, hvs_fail, release_fail
  };
  const unsigned int counts[] = { 4u, 3u, 2u, 1u };
  const enum failure_e failures[] =
  {
    FAIL_VEC_DISABLE, FAIL_PV_STOP, FAIL_HVS_STOP, FAIL_VEC_RELEASE
  };
  unsigned int test;
  unsigned int index;

  for (test = 0; test < 4u; test++)
    {
      initialize_ok(&pipeline);
      assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                        BCM2711_VEC_PAL, &timing) == 0);
      g_fail = failures[test];
      assert(raspi4b_vec_pipeline_stop(&pipeline) == -EIO);
      assert(pipeline.fault);
      clear_events();
      assert(raspi4b_vec_pipeline_recover_close(&pipeline) == 0);
      assert(g_event_count == counts[test]);
      for (index = 0; index < counts[test]; index++)
        {
          assert(g_events[index] == expected[test][index]);
        }
      assert(pipeline.identity == NULL && g_fail == FAIL_NONE);
    }
}

static void test_interrupt_and_close_failures(void)
{
  struct bcm2711_vec_timing_s timing = make_timing(false);
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer(false);
  struct raspi4b_vec_pipeline_s pipeline;

  initialize_ok(&pipeline);
  g_interrupt = true;
  assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                    BCM2711_VEC_NTSC, &timing) == -EPERM);
  assert(g_event_count == 0u);
  g_interrupt = false;
  assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                    BCM2711_VEC_NTSC, &timing) == 0);
  g_interrupt = true;
  assert(raspi4b_vec_pipeline_stop(&pipeline) == -EPERM);
  assert(raspi4b_vec_pipeline_recover_close(&pipeline) == -EPERM);
  assert(raspi4b_vec_pipeline_close(&pipeline) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_vec_pipeline_stop(&pipeline) == 0);
  g_fail = FAIL_PV_CLOSE;
  assert(raspi4b_vec_pipeline_close(&pipeline) == -EIO);
  assert(pipeline.fault);
  g_fail = FAIL_NONE;
  clear_events();
  assert(raspi4b_vec_pipeline_recover_close(&pipeline) == 0);
  assert(g_event_count == 0u);

  initialize_ok(&pipeline);
  g_fail = FAIL_VEC_CLOSE;
  assert(raspi4b_vec_pipeline_close(&pipeline) == -EIO);
  g_fail = FAIL_NONE;
  clear_events();
  assert(raspi4b_vec_pipeline_recover_close(&pipeline) == 0);
  assert(g_event_count == 0u);
}

static void test_vsync_lifecycle(void)
{
  struct bcm2711_vec_timing_s timing = make_timing(false);
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer(false);
  struct raspi4b_vec_pipeline_s pipeline;
  static const enum event_e arm_events[] =
  {
    EV_VSYNC_EVENTS_INIT, EV_VSYNC_IRQ_INIT, EV_VSYNC_ARM,
    EV_VSYNC_ATTACH, EV_VSYNC_ENABLE
  };
  static const enum event_e disarm_events[] =
  {
    EV_VSYNC_DISABLE, EV_VSYNC_EVENTS_DISARM, EV_VSYNC_DETACH,
    EV_VSYNC_EVENTS_UNINIT, EV_VSYNC_IRQ_CLOSE
  };
  static const enum event_e recover_events[] =
  {
    EV_VSYNC_IRQ_RECOVER, EV_VSYNC_EVENTS_RECOVER,
    EV_VSYNC_EVENTS_UNINIT, EV_VEC_RECOVER_OUTPUT, EV_PV_RECOVER,
    EV_HVS_RECOVER, EV_VEC_RECOVER
  };
  unsigned int index;

  initialize_ok(&pipeline);
  assert(raspi4b_vec_pipeline_arm_vsync(&pipeline) == -EBUSY);
  assert(g_event_count == 0u);
  assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                    BCM2711_VEC_NTSC, &timing) == 0);
  clear_events();
  assert(raspi4b_vec_pipeline_arm_vsync(&pipeline) == 0);
  assert(pipeline.vsync_armed && g_event_count == 5u);
  for (index = 0; index < 5u; index++)
    {
      assert(g_events[index] == arm_events[index]);
    }
  assert(raspi4b_vec_pipeline_arm_vsync(&pipeline) == -EBUSY);
  g_vsync_pending = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(raspi4b_vec_pipeline_take_vsync(
           &pipeline, BCM2711_PIXELVALVE_EVENT_VFP_START) ==
         BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(g_vsync_pending == 0u);
  g_vsync_pending = BCM2711_PIXELVALVE_EVENT_VFP_START;
  pipeline.vsync_events.pending = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(raspi4b_vec_pipeline_disarm_vsync(&pipeline) == -EBUSY);
  assert(pipeline.vsync_armed && !pipeline.fault);
  assert(raspi4b_vec_pipeline_take_vsync(
           &pipeline, BCM2711_PIXELVALVE_EVENT_ALL) ==
         BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(pipeline.vsync_events.pending == 0u);
  clear_events();
  assert(raspi4b_vec_pipeline_disarm_vsync(&pipeline) == 0);
  assert(!pipeline.vsync_armed && g_event_count == 5u);
  for (index = 0; index < 5u; index++)
    {
      assert(g_events[index] == disarm_events[index]);
    }

  clear_events();
  assert(raspi4b_vec_pipeline_arm_vsync(&pipeline) == 0);
  clear_events();
  assert(raspi4b_vec_pipeline_stop(&pipeline) == 0);
  assert(g_event_count == 9u && g_events[0] == EV_VSYNC_DISABLE &&
         g_events[4] == EV_VSYNC_IRQ_CLOSE &&
         g_events[5] == EV_VEC_DISABLE && g_events[8] == EV_VEC_RELEASE);

  initialize_ok(&pipeline);
  assert(raspi4b_vec_pipeline_start(&pipeline, &framebuffer,
                                    BCM2711_VEC_NTSC, &timing) == 0);
  clear_events();
  g_fail_vsync_enable = true;
  assert(raspi4b_vec_pipeline_arm_vsync(&pipeline) == -EIO);
  assert(pipeline.fault && pipeline.vsync_armed &&
         pipeline.vsync_irq.router.fault);
  clear_events();
  assert(raspi4b_vec_pipeline_recover_close(&pipeline) == 0);
  assert(g_event_count == 7u);
  for (index = 0; index < 7u; index++)
    {
      assert(g_events[index] == recover_events[index]);
    }
  assert(pipeline.identity == NULL);
}

int main(void)
{
  reset_model();
  test_initialize();
  test_start_stop_order();
  test_surface_adapter();
  test_start_failure_recovery();
  test_stop_failures();
  test_interrupt_and_close_failures();
  test_vsync_lifecycle();
  puts("Pi 4B HVS/PV3/VEC pipeline tests passed.");
  return 0;
}
