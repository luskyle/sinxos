/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_dsi_pipeline.h"

enum event_e
{
  EV_HVS_INIT,
  EV_PV_INIT,
  EV_DISPLAY_INIT,
  EV_FLUSH,
  EV_HVS_START,
  EV_DISPLAY_START,
  EV_BL_OFF,
  EV_BL_ON,
  EV_PV_START,
  EV_PV_STOP,
  EV_HVS_STOP,
  EV_DISPLAY_STOP,
  EV_PV_RECOVER,
  EV_HVS_RECOVER,
  EV_DISPLAY_RECOVER,
  EV_PV_CLOSE,
  EV_HVS_CLOSE,
  EV_DISPLAY_CLOSE,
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
  EV_VSYNC_IRQ_RECOVER
};

enum failure_e
{
  FAIL_NONE = 0,
  FAIL_HVS_INIT,
  FAIL_PV_INIT,
  FAIL_DISPLAY_INIT,
  FAIL_HVS_START,
  FAIL_DISPLAY_START,
  FAIL_BL_OFF,
  FAIL_PV_START,
  FAIL_BL_ON,
  FAIL_PV_STOP,
  FAIL_HVS_STOP,
  FAIL_DISPLAY_STOP,
  FAIL_PV_RECOVER,
  FAIL_HVS_RECOVER,
  FAIL_DISPLAY_RECOVER,
  FAIL_PV_CLOSE,
  FAIL_HVS_CLOSE,
  FAIL_DISPLAY_CLOSE
};

static enum event_e g_events[64];
static unsigned int g_event_count;
static enum failure_e g_fail;
static bool g_interrupt;
static bool g_fail_flush;
static bool g_fail_vsync_enable;
static uint32_t g_vsync_pending;
static struct bcm2711_pixelvalve_events_s *g_vsync_events;
static uint32_t g_initialized_channel;
static enum bcm2711_hvs_output_e g_initialized_output;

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
  g_initialized_output = output;
  g_initialized_channel = channel;
  if (fail(FAIL_HVS_INIT))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->core_clock = RASPI4B_HVS_CORE_CLOCK;
  session->controller.config.channel = channel;
  session->controller.config.dlist_dword = dlist_dword;
  session->controller.config.output = output;
  session->controller.identity = &session->controller;
  session->controller.ready = true;
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_hvs_start(struct raspi4b_hvs_s *session,
                      const struct bcm2711_hvs_framebuffer_s *framebuffer)
{
  (void)framebuffer;
  event(EV_HVS_START);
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
  if (fail(FAIL_PV_INIT))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->controller.config.variant = port == 0u ?
    BCM2711_PIXELVALVE_DSI0 : BCM2711_PIXELVALVE_DSI1;
  session->controller.config.double_clock = double_clock;
  session->port = (uint8_t)port;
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

int raspi4b_pixelvalve_recover_close(struct raspi4b_pixelvalve_s *session)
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

int raspi4b_dsi_display_initialize(
  struct raspi4b_dsi_display_s *display, const char *panel_compatible,
  enum bcm2711_dsi_format_e format,
  const struct bcm2711_dsi_panel_config_s *panel_config,
  const struct raspi4b_dsi_panel_gpio_config_s *gpio_config,
  uint32_t backlight_max_clock_hz)
{
  (void)panel_compatible;
  (void)format;
  (void)panel_config;
  (void)gpio_config;
  (void)backlight_max_clock_hz;
  event(EV_DISPLAY_INIT);
  if (fail(FAIL_DISPLAY_INIT))
    {
      return -EIO;
    }
  memset(display, 0, sizeof(*display));
  display->identity = display;
  display->ready = true;
  display->backlight.identity = &display->backlight;
  display->backlight.ready = true;
  return 0;
}

int raspi4b_dsi_display_start(
  struct raspi4b_dsi_display_s *display,
  const struct raspi4b_dsi_clock_limits_s *limits, bool enable_irq)
{
  (void)limits;
  (void)enable_irq;
  event(EV_DISPLAY_START);
  if (fail(FAIL_DISPLAY_START))
    {
      display->fault = true;
      return -EIO;
    }
  display->panel_owned = true;
  display->backlight_owned = true;
  return 0;
}

int raspi4b_dsi_display_stop(struct raspi4b_dsi_display_s *display)
{
  event(EV_DISPLAY_STOP);
  if (fail(FAIL_DISPLAY_STOP))
    {
      display->fault = true;
      return -EIO;
    }
  display->panel_owned = false;
  display->backlight_owned = false;
  return 0;
}

int raspi4b_dsi_display_recover_close(
  struct raspi4b_dsi_display_s *display)
{
  event(EV_DISPLAY_RECOVER);
  if (fail(FAIL_DISPLAY_RECOVER))
    {
      display->fault = true;
      return -EIO;
    }
  display->panel_owned = false;
  display->backlight_owned = false;
  display->fault = false;
  return 0;
}

int raspi4b_dsi_display_close(struct raspi4b_dsi_display_s *display)
{
  event(EV_DISPLAY_CLOSE);
  if (fail(FAIL_DISPLAY_CLOSE))
    {
      return -EIO;
    }
  memset(display, 0, sizeof(*display));
  return 0;
}

int raspi4b_dsi_panel_backlight_set(
  struct raspi4b_dsi_panel_backlight_s *backlight, bool on)
{
  assert(backlight != NULL && backlight->ready);
  event(on ? EV_BL_ON : EV_BL_OFF);
  if (fail(on ? FAIL_BL_ON : FAIL_BL_OFF))
    {
      return -EIO;
    }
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

int raspi4b_pixelvalve_irq_cover_quiet(
  struct raspi4b_pixelvalve_irq_s *owner, unsigned int port)
{
  owner->router.quiet_ports |= UINT32_C(1) << port;
  return 0;
}

int raspi4b_pixelvalve_irq_attach(
  struct raspi4b_pixelvalve_irq_s *owner,
  const struct raspi4b_pixelvalve_s *session,
  struct bcm2711_pixelvalve_events_s *events)
{
  (void)session;
  (void)events;
  event(EV_VSYNC_ATTACH);
  owner->router.active_ports |= 1u;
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
  (void)owner;
  event(EV_VSYNC_DISABLE);
  return 0;
}

int raspi4b_pixelvalve_irq_detach(
  struct raspi4b_pixelvalve_irq_s *owner,
  const struct raspi4b_pixelvalve_s *session)
{
  (void)session;
  event(EV_VSYNC_DETACH);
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
  return 0;
}

uint32_t raspi4b_pixelvalve_irq_take(
  struct raspi4b_pixelvalve_irq_s *owner, unsigned int port, uint32_t mask)
{
  uint32_t value = g_vsync_pending & mask;
  g_vsync_pending &= ~mask;
  if (g_vsync_events != NULL)
    {
      value |= bcm2711_pixelvalve_events_take(g_vsync_events, mask);
    }
  (void)owner;
  (void)port;
  return value;
}

int bcm2835_framebuffer_surface_flush_all(
  struct bcm2835_framebuffer_surface_s *surface)
{
  assert(surface != NULL && surface->active);
  event(EV_FLUSH);
  return g_fail_flush ? -EIO : 0;
}

static struct raspi4b_dsi_pipeline_config_s make_config(unsigned int dsi,
                                                         uint32_t channel)
{
  static const struct bcm2711_dsi_panel_config_s panel_config = { 0 };
  static const struct raspi4b_dsi_panel_gpio_config_s gpio_config = { 0 };
  struct raspi4b_dsi_pipeline_config_s config =
  {
    dsi, channel, 32u, false, "generic,panel-dsi",
    BCM2711_DSI_FORMAT_RGB888, &panel_config, &gpio_config, 500000000u
  };

  return config;
}

static struct bcm2711_hvs_framebuffer_s make_framebuffer(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer =
  {
    UINT32_C(0x100000), 640u, 480u, 2560u,
    BCM2711_HVS_FORMAT_ARGB8888
  };

  return framebuffer;
}

static struct bcm2711_pixelvalve_timing_s make_timing(void)
{
  struct bcm2711_pixelvalve_timing_s timing =
  {
    640u, 656u, 752u, 800u, 480u, 490u, 492u, 525u, false
  };

  return timing;
}

static struct raspi4b_dsi_clock_limits_s make_limits(void)
{
  struct raspi4b_dsi_clock_limits_s limits =
  {
    100000000u, 600000000u, 1000000u, 300000000u
  };

  return limits;
}

static void initialize_ok(struct raspi4b_dsi_pipeline_s *pipeline,
                          unsigned int dsi, uint32_t channel,
                          bool double_clock)
{
  struct raspi4b_dsi_pipeline_config_s config = make_config(dsi, channel);

  config.double_clock = double_clock;
  clear_events();
  memset(pipeline, 0, sizeof(*pipeline));
  assert(raspi4b_dsi_pipeline_initialize(pipeline, &config) == 0);
  assert(pipeline->identity == pipeline && pipeline->ready);
}

static void test_initialize(void)
{
  struct raspi4b_dsi_pipeline_config_s config = make_config(0u, 0u);
  struct raspi4b_dsi_pipeline_s pipeline;

  clear_events();
  memset(&pipeline, 0, sizeof(pipeline));
  assert(raspi4b_dsi_pipeline_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_dsi_pipeline_initialize(&pipeline, NULL) == -EINVAL);
  config.dsi_index = 2u;
  assert(raspi4b_dsi_pipeline_initialize(&pipeline, &config) == -EINVAL);
  config = make_config(0u, 1u);
  assert(raspi4b_dsi_pipeline_initialize(&pipeline, &config) == -EINVAL);
  assert(g_event_count == 0u);

  initialize_ok(&pipeline, 0u, 0u, false);
  assert(g_event_count == 3u && g_events[0] == EV_HVS_INIT &&
         g_events[1] == EV_PV_INIT && g_events[2] == EV_DISPLAY_INIT);
  assert(g_initialized_output == BCM2711_HVS_OUTPUT_0 &&
         g_initialized_channel == 0u);
  assert(pipeline.pixelvalve.controller.config.variant ==
         BCM2711_PIXELVALVE_DSI0);
  config = make_config(0u, 0u);
  assert(raspi4b_dsi_pipeline_initialize(&pipeline, &config) == -EBUSY);

  clear_events();
  memset(&pipeline, 0, sizeof(pipeline));
  config = make_config(1u, 2u);
  config.double_clock = true;
  assert(raspi4b_dsi_pipeline_initialize(&pipeline, &config) == 0);
  assert(g_initialized_output == BCM2711_HVS_OUTPUT_3 &&
         g_initialized_channel == 2u &&
         pipeline.pixelvalve.controller.config.variant ==
           BCM2711_PIXELVALVE_DSI1 &&
         pipeline.pixelvalve.controller.config.double_clock);

  g_fail = FAIL_PV_INIT;
  clear_events();
  memset(&pipeline, 0, sizeof(pipeline));
  config = make_config(0u, 0u);
  assert(raspi4b_dsi_pipeline_initialize(&pipeline, &config) == -EIO);
  assert(pipeline.identity == NULL && g_event_count == 2u);
}

static void test_start_stop_order(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  struct bcm2711_pixelvalve_timing_s timing = make_timing();
  struct raspi4b_dsi_clock_limits_s limits = make_limits();
  struct raspi4b_dsi_pipeline_s pipeline;

  initialize_ok(&pipeline, 0u, 0u, false);
  clear_events();
  assert(raspi4b_dsi_pipeline_start(&pipeline, NULL, &timing, &limits,
                                    false) == -EINVAL);
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, NULL,
                                    false) == -EINVAL);
  timing.hdisplay = 641u;
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == -EINVAL);
  timing = make_timing();
  g_interrupt = true;
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == -EPERM);
  g_interrupt = false;
  assert(g_event_count == 0u);

  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    true) == 0);
  assert(g_event_count == 5u && g_events[0] == EV_HVS_START &&
         g_events[1] == EV_DISPLAY_START && g_events[2] == EV_BL_OFF &&
         g_events[3] == EV_PV_START && g_events[4] == EV_BL_ON);
  assert(pipeline.hvs_started && pipeline.display_started &&
         pipeline.pixelvalve_started && !pipeline.fault);
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == -EBUSY);

  clear_events();
  assert(raspi4b_dsi_pipeline_stop(&pipeline) == 0);
  assert(g_event_count == 4u && g_events[0] == EV_BL_OFF &&
         g_events[1] == EV_PV_STOP && g_events[2] == EV_HVS_STOP &&
         g_events[3] == EV_DISPLAY_STOP);
  assert(!pipeline.hvs_started && !pipeline.pixelvalve_started &&
         !pipeline.display_started && !pipeline.fault);

  clear_events();
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == 0);
  clear_events();
  assert(raspi4b_dsi_pipeline_close(&pipeline) == 0);
  assert(g_event_count == 7u && g_events[0] == EV_BL_OFF &&
         g_events[1] == EV_PV_STOP && g_events[2] == EV_HVS_STOP &&
         g_events[3] == EV_DISPLAY_STOP && g_events[4] == EV_PV_CLOSE &&
         g_events[5] == EV_HVS_CLOSE && g_events[6] == EV_DISPLAY_CLOSE);
  assert(pipeline.identity == NULL);
}

static void test_start_failures_and_recovery(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  struct bcm2711_pixelvalve_timing_s timing = make_timing();
  struct raspi4b_dsi_clock_limits_s limits = make_limits();
  struct raspi4b_dsi_pipeline_s pipeline;

  initialize_ok(&pipeline, 0u, 0u, false);
  clear_events();
  g_fail = FAIL_PV_START;
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == -EIO);
  assert(pipeline.fault && pipeline.hvs_started &&
         pipeline.display_started && pipeline.pixelvalve_started);
  assert(g_event_count == 4u && g_events[3] == EV_PV_START);
  clear_events();
  g_fail = FAIL_PV_RECOVER;
  assert(raspi4b_dsi_pipeline_recover_close(&pipeline) == -EIO);
  assert(g_event_count == 2u && g_events[0] == EV_BL_OFF &&
         g_events[1] == EV_PV_RECOVER);
  assert(pipeline.pixelvalve_started && pipeline.hvs_started &&
         pipeline.display_started && pipeline.fault);
  clear_events();
  assert(raspi4b_dsi_pipeline_recover_close(&pipeline) == 0);
  assert(g_event_count == 4u && g_events[0] == EV_BL_OFF &&
         g_events[1] == EV_PV_RECOVER && g_events[2] == EV_HVS_RECOVER &&
         g_events[3] == EV_DISPLAY_RECOVER);
  assert(pipeline.identity == NULL);

  initialize_ok(&pipeline, 1u, 1u, true);
  clear_events();
  g_fail = FAIL_DISPLAY_START;
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == -EIO);
  assert(pipeline.hvs_started && pipeline.display_started &&
         !pipeline.pixelvalve_started);
  clear_events();
  assert(raspi4b_dsi_pipeline_recover_close(&pipeline) == 0);
  assert(g_event_count == 2u && g_events[0] == EV_HVS_RECOVER &&
         g_events[1] == EV_DISPLAY_RECOVER);
}

static void test_surface_adapter(void)
{
  struct bcm2835_framebuffer_surface_s surface;
  struct bcm2711_pixelvalve_timing_s timing = make_timing();
  struct raspi4b_dsi_clock_limits_s limits = make_limits();
  struct raspi4b_dsi_pipeline_s pipeline;

  memset(&surface, 0, sizeof(surface));
  surface.active = true;
  surface.bus_address = UINT32_C(0xc0100000);
  surface.width = timing.hdisplay;
  surface.height = timing.vdisplay;
  surface.pitch_bytes = 2560u;
  surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  initialize_ok(&pipeline, 0u, 0u, false);
  clear_events();
  g_fail_flush = false;

  surface.active = false;
  assert(raspi4b_dsi_pipeline_start_surface(
           &pipeline, &surface, &timing, &limits, false) == -ENODEV);
  surface.active = true;
  surface.pixel_order = BCM2835_FRAMEBUFFER_RGB;
  assert(raspi4b_dsi_pipeline_start_surface(
           &pipeline, &surface, &timing, &limits, false) == -ENOTSUP);
  surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_REVERSED;
  assert(raspi4b_dsi_pipeline_start_surface(
           &pipeline, &surface, &timing, &limits, false) == -ENOTSUP);
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  surface.width++;
  assert(raspi4b_dsi_pipeline_start_surface(
           &pipeline, &surface, &timing, &limits, false) == -EINVAL);
  surface.width = timing.hdisplay;
  assert(g_event_count == 0u);

  g_fail_flush = true;
  assert(raspi4b_dsi_pipeline_start_surface(
           &pipeline, &surface, &timing, &limits, false) == -EIO);
  assert(g_event_count == 1u && g_events[0] == EV_FLUSH &&
         !pipeline.fault && !pipeline.hvs_started);
  g_fail_flush = false;
  clear_events();
  assert(raspi4b_dsi_pipeline_start_surface(
           &pipeline, &surface, &timing, &limits, false) == 0);
  assert(g_event_count == 6u && g_events[0] == EV_FLUSH &&
         g_events[1] == EV_HVS_START && g_events[2] == EV_DISPLAY_START &&
         g_events[3] == EV_BL_OFF && g_events[4] == EV_PV_START &&
         g_events[5] == EV_BL_ON);
  assert(pipeline.hvs.controller.framebuffer.format ==
         BCM2711_HVS_FORMAT_XRGB8888 &&
         pipeline.hvs.controller.framebuffer.dma_address ==
           surface.bus_address &&
         pipeline.hvs.controller.framebuffer.stride == surface.pitch_bytes);
  assert(raspi4b_dsi_pipeline_stop(&pipeline) == 0);

  clear_events();
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_ENABLED;
  assert(raspi4b_dsi_pipeline_start_surface(
           &pipeline, &surface, &timing, &limits, false) == 0);
  assert(pipeline.hvs.controller.framebuffer.format ==
         BCM2711_HVS_FORMAT_ARGB8888);
  assert(raspi4b_dsi_pipeline_stop(&pipeline) == 0);
}

static void test_vsync_lifecycle(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  struct bcm2711_pixelvalve_timing_s timing = make_timing();
  struct raspi4b_dsi_clock_limits_s limits = make_limits();
  struct raspi4b_dsi_pipeline_s pipeline;

  initialize_ok(&pipeline, 0u, 0u, false);
  clear_events();
  g_vsync_events = NULL;
  g_vsync_pending = 0u;
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == 0);
  clear_events();
  assert(raspi4b_dsi_pipeline_arm_vsync(&pipeline, false) == 0);
  assert(pipeline.vsync_armed && g_event_count == 5u &&
         g_events[0] == EV_VSYNC_EVENTS_INIT &&
         g_events[1] == EV_VSYNC_IRQ_INIT && g_events[2] == EV_VSYNC_ARM &&
         g_events[3] == EV_VSYNC_ATTACH && g_events[4] == EV_VSYNC_ENABLE);
  assert(raspi4b_dsi_pipeline_arm_vsync(&pipeline, false) == -EBUSY);
  g_vsync_pending = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(raspi4b_dsi_pipeline_take_vsync(&pipeline, 0xffu) ==
         BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(raspi4b_dsi_pipeline_take_vsync(&pipeline, 0xffu) == 0u);
  clear_events();
  assert(raspi4b_dsi_pipeline_stop(&pipeline) == 0);
  assert(g_event_count == 9u && g_events[0] == EV_VSYNC_DISABLE &&
         g_events[1] == EV_VSYNC_EVENTS_DISARM &&
         g_events[2] == EV_VSYNC_DETACH &&
         g_events[3] == EV_VSYNC_EVENTS_UNINIT &&
         g_events[4] == EV_VSYNC_IRQ_CLOSE && g_events[5] == EV_BL_OFF &&
         g_events[6] == EV_PV_STOP && g_events[7] == EV_HVS_STOP &&
         g_events[8] == EV_DISPLAY_STOP);
  assert(!pipeline.vsync_armed && !pipeline.fault);

  initialize_ok(&pipeline, 1u, 1u, true);
  clear_events();
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == 0);
  clear_events();
  assert(raspi4b_dsi_pipeline_arm_vsync(&pipeline, false) == -EPERM);
  assert(g_event_count == 0u);
  assert(raspi4b_dsi_pipeline_arm_vsync(&pipeline, true) == 0);
  assert((pipeline.vsync_irq.router.quiet_ports & UINT32_C(0x10)) != 0u);
  pipeline.vsync_events.pending = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(raspi4b_dsi_pipeline_stop(&pipeline) == -EBUSY);
  assert(!pipeline.fault && pipeline.pixelvalve_started);
  assert(raspi4b_dsi_pipeline_take_vsync(&pipeline, 0xffu) ==
         BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(raspi4b_dsi_pipeline_stop(&pipeline) == 0);

  initialize_ok(&pipeline, 0u, 0u, false);
  clear_events();
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == 0);
  g_fail_vsync_enable = true;
  assert(raspi4b_dsi_pipeline_arm_vsync(&pipeline, false) == -EIO);
  assert(pipeline.fault && pipeline.vsync_armed);
  clear_events();
  assert(raspi4b_dsi_pipeline_recover_close(&pipeline) == 0);
  assert(g_events[0] == EV_BL_OFF && g_events[1] == EV_VSYNC_IRQ_RECOVER &&
         g_events[2] == EV_VSYNC_EVENTS_UNINIT &&
         g_events[3] == EV_PV_RECOVER && g_events[4] == EV_HVS_RECOVER &&
         g_events[5] == EV_DISPLAY_RECOVER && pipeline.identity == NULL);
}

static void test_stop_failures_and_interrupt(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  struct bcm2711_pixelvalve_timing_s timing = make_timing();
  struct raspi4b_dsi_clock_limits_s limits = make_limits();
  struct raspi4b_dsi_pipeline_s pipeline;

  initialize_ok(&pipeline, 0u, 0u, false);
  clear_events();
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == 0);
  clear_events();
  g_fail = FAIL_HVS_STOP;
  assert(raspi4b_dsi_pipeline_stop(&pipeline) == -EIO);
  assert(!pipeline.pixelvalve_started && pipeline.hvs_started &&
         pipeline.display_started && pipeline.fault);
  assert(g_event_count == 3u && g_events[0] == EV_BL_OFF &&
         g_events[1] == EV_PV_STOP && g_events[2] == EV_HVS_STOP);
  clear_events();
  assert(raspi4b_dsi_pipeline_recover_close(&pipeline) == 0);
  assert(g_event_count == 3u && g_events[0] == EV_BL_OFF &&
         g_events[1] == EV_HVS_RECOVER &&
         g_events[2] == EV_DISPLAY_RECOVER);

  initialize_ok(&pipeline, 0u, 0u, false);
  clear_events();
  assert(raspi4b_dsi_pipeline_start(&pipeline, &framebuffer, &timing, &limits,
                                    false) == 0);
  g_interrupt = true;
  clear_events();
  assert(raspi4b_dsi_pipeline_stop(&pipeline) == -EPERM);
  assert(raspi4b_dsi_pipeline_recover_close(&pipeline) == -EPERM);
  assert(raspi4b_dsi_pipeline_close(&pipeline) == -EPERM);
  assert(g_event_count == 0u);
  g_interrupt = false;
  clear_events();
  assert(raspi4b_dsi_pipeline_stop(&pipeline) == 0);
  assert(g_event_count == 4u);
}

int main(void)
{
  clear_events();
  test_initialize();
  test_start_stop_order();
  test_start_failures_and_recovery();
  test_surface_adapter();
  test_vsync_lifecycle();
  test_stop_failures_and_interrupt();
  puts("Pi 4B HVS/PixelValve/DSI pipeline composition tests passed.");
  return 0;
}
