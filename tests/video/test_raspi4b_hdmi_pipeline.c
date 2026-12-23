/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_hdmi_pipeline.h"

enum event_e
{
  EV_HDMI_INIT,
  EV_CLOCK_INIT,
  EV_HVS_INIT,
  EV_PV_INIT,
  EV_HVS_START,
  EV_CLOCK_START,
  EV_TIMING_APPLY,
  EV_PHY_APPLY,
  EV_PV_START,
  EV_SCHED_START,
  EV_SCHED_STOP,
  EV_PV_STOP,
  EV_PHY_STOP,
  EV_TIMING_STOP,
  EV_HVS_STOP,
  EV_CLOCK_STOP,
  EV_SCHED_RECOVER,
  EV_PV_RECOVER,
  EV_PHY_RECOVER,
  EV_TIMING_RECOVER,
  EV_HVS_RECOVER,
  EV_CLOCK_RECOVER,
  EV_HDMI_CLOSE,
  EV_CLOCK_CLOSE,
  EV_HVS_CLOSE,
  EV_PV_CLOSE
};

enum failure_e
{
  FAIL_NONE = 0,
  FAIL_HDMI_INIT,
  FAIL_CLOCK_INIT,
  FAIL_HVS_INIT,
  FAIL_PV_INIT,
  FAIL_HVS_START,
  FAIL_CLOCK_START,
  FAIL_TIMING_APPLY,
  FAIL_PHY_APPLY,
  FAIL_PV_START,
  FAIL_SCHED_START,
  FAIL_SCHED_STOP,
  FAIL_PV_STOP,
  FAIL_PHY_STOP,
  FAIL_TIMING_STOP,
  FAIL_HVS_STOP,
  FAIL_CLOCK_STOP,
  FAIL_SCHED_RECOVER,
  FAIL_PV_RECOVER,
  FAIL_PHY_RECOVER,
  FAIL_TIMING_RECOVER,
  FAIL_HVS_RECOVER,
  FAIL_CLOCK_RECOVER
};

static enum event_e g_events[128];
static unsigned int g_event_count;
static enum failure_e g_fail;
static bool g_interrupt;
static enum bcm2711_hvs_output_e g_hvs_output;
static uint32_t g_hvs_channel;
static unsigned int g_pv_port;
static unsigned int g_hdmi_port;
static uint32_t g_pixel;
static bool g_fail_edid_read;
static bool g_fail_edid_timing;
static bool g_fail_vsync_enable;
static uint32_t g_vsync_pending;
static uint32_t g_vsync_consumed;
static struct bcm2711_pixelvalve_events_s *g_vsync_events;
static unsigned int g_vsync_quiet_port;
static uint64_t g_vsync_services;
static unsigned int g_hvs_prepare;
static unsigned int g_hvs_commit;
static unsigned int g_hvs_complete;
static unsigned int g_hvs_abort;
static uint32_t g_flip_dlist;
static uint64_t g_service_at_commit;
static unsigned int g_surface_flushes;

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

int raspi4b_hdmi_initialize(struct raspi4b_hdmi_s *session,
                            unsigned int port)
{
  event(EV_HDMI_INIT);
  g_hdmi_port = port;
  if (fail(FAIL_HDMI_INIT))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->identity = session;
  session->ready = true;
  session->port = port;
  session->controller.identity = &session->controller;
  session->controller.ready = true;
  session->clock_initialized = false;
  session->clock_acquired = false;
  return 0;
}

int raspi4b_hdmi_clocks_initialize(
  struct raspi4b_hdmi_clocks_s *clocks, unsigned int port,
  const struct firmware_clock_s *clock)
{
  (void)clock;
  event(EV_CLOCK_INIT);
  assert(port == g_hdmi_port);
  if (fail(FAIL_CLOCK_INIT))
    {
      return -EIO;
    }
  memset(clocks, 0, sizeof(*clocks));
  clocks->identity = clocks;
  clocks->ready = true;
  clocks->port = port;
  return 0;
}

bool raspi4b_hdmi_clocks_owned(const struct raspi4b_hdmi_clocks_s *clocks)
{
  return clocks != NULL && clocks->ready && clocks->rate_acquired[0] &&
         clocks->rate_acquired[1] && clocks->original_enabled[0] == false;
}

int raspi4b_hdmi_clocks_start(struct raspi4b_hdmi_clocks_s *clocks,
                              uint32_t pixel_hz)
{
  event(EV_CLOCK_START);
  if (fail(FAIL_CLOCK_START))
    {
      clocks->fault = true;
      return -EIO;
    }
  g_pixel = pixel_hz;
  clocks->rate_acquired[0] = true;
  clocks->rate_acquired[1] = true;
  clocks->enabled_known[0] = true;
  clocks->enabled_known[1] = true;
  clocks->original_enabled[0] = false;
  clocks->original_enabled[1] = false;
  clocks->current_enabled[0] = true;
  clocks->current_enabled[1] = true;
  return 0;
}

int raspi4b_hdmi_clocks_stop(struct raspi4b_hdmi_clocks_s *clocks)
{
  event(EV_CLOCK_STOP);
  if (fail(FAIL_CLOCK_STOP))
    {
      clocks->fault = true;
      return -EIO;
    }
  memset(clocks->rate_acquired, 0, sizeof(clocks->rate_acquired));
  memset(clocks->enabled_known, 0, sizeof(clocks->enabled_known));
  return 0;
}

int raspi4b_hdmi_clocks_recover_close(struct raspi4b_hdmi_clocks_s *clocks)
{
  event(EV_CLOCK_RECOVER);
  if (fail(FAIL_CLOCK_RECOVER))
    {
      clocks->fault = true;
      return -EIO;
    }
  clocks->fault = false;
  memset(clocks->rate_acquired, 0, sizeof(clocks->rate_acquired));
  memset(clocks->enabled_known, 0, sizeof(clocks->enabled_known));
  return 0;
}

int raspi4b_hdmi_clocks_close(struct raspi4b_hdmi_clocks_s *clocks)
{
  event(EV_CLOCK_CLOSE);
  memset(clocks, 0, sizeof(*clocks));
  return 0;
}

int raspi4b_hdmi_read_edid(struct raspi4b_hdmi_s *session,
                           struct raspberrypi_edid_s *edid)
{
  (void)session;
  (void)edid;
  return g_fail_edid_read ? -EIO :
         edid == NULL ? -EINVAL : 0;
}

int raspberrypi_edid_preferred_timing(
  const struct raspberrypi_edid_s *edid, uint32_t *pixel_hz,
  struct bcm2711_hdmi_timing_s *timing)
{
  if (edid == NULL || pixel_hz == NULL || timing == NULL ||
      g_fail_edid_timing)
    {
      return -EINVAL;
    }
  memset(timing, 0, sizeof(*timing));
  timing->hdisplay = 640u;
  timing->hsync_start = 656u;
  timing->hsync_end = 752u;
  timing->htotal = 800u;
  timing->vdisplay = 480u;
  timing->vsync_start = 490u;
  timing->vsync_end = 492u;
  timing->vtotal = 525u;
  *pixel_hz = 25000000u;
  return 0;
}

int raspi4b_hvs_initialize(struct raspi4b_hvs_s *session,
                           enum bcm2711_hvs_output_e output,
                           uint32_t channel, uint32_t dlist_dword)
{
  event(EV_HVS_INIT);
  g_hvs_output = output;
  g_hvs_channel = channel;
  if (fail(FAIL_HVS_INIT))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->identity = session;
  session->ready = true;
  session->controller.identity = &session->controller;
  session->controller.ready = true;
  session->controller.config.output = output;
  session->controller.config.channel = channel;
  session->controller.config.dlist_dword = dlist_dword;
  return 0;
}

int raspi4b_hvs_start(struct raspi4b_hvs_s *session,
                      const struct bcm2711_hvs_framebuffer_s *framebuffer)
{
  (void)framebuffer;
  event(EV_HVS_START);
  if (fail(FAIL_HVS_START))
    {
      session->fault = true;
      session->controller.fault = true;
      return -EIO;
    }
  session->controller.active = true;
  return 0;
}

int raspi4b_hvs_prepare_flip(
  struct raspi4b_hvs_s *session,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  uint32_t dlist_dword)
{
  (void)framebuffer;
  g_hvs_prepare++;
  session->controller.flip_pending = true;
  session->controller.flip_to_dlist_dword = dlist_dword;
  g_flip_dlist = dlist_dword;
  return 0;
}

int raspi4b_hvs_commit_flip(struct raspi4b_hvs_s *session)
{
  g_hvs_commit++;
  g_service_at_commit = g_vsync_services;
  session->controller.flip_committed = true;
  return 0;
}

int raspi4b_hvs_complete_flip(struct raspi4b_hvs_s *session)
{
  g_hvs_complete++;
  if (session->controller.flip_committed == false)
    {
      return -EAGAIN;
    }
  session->controller.flip_pending = false;
  session->controller.flip_committed = false;
  session->controller.flip_sequence++;
  return 0;
}

int raspi4b_hvs_abort_flip(struct raspi4b_hvs_s *session)
{
  g_hvs_abort++;
  if (session->controller.flip_committed)
    {
      return -EBUSY;
    }
  session->controller.flip_pending = false;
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
  session->fault = false;
  session->controller.fault = false;
  session->controller.active = false;
  return 0;
}

int raspi4b_hvs_close(struct raspi4b_hvs_s *session)
{
  event(EV_HVS_CLOSE);
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_pixelvalve_initialize(
  struct raspi4b_pixelvalve_s *session, unsigned int port,
  bool double_clock)
{
  event(EV_PV_INIT);
  g_pv_port = port;
  assert(!double_clock);
  if (fail(FAIL_PV_INIT))
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->identity = session;
  session->ready = true;
  session->port = (uint8_t)port;
  session->controller.identity = &session->controller;
  session->controller.ready = true;
  session->controller.config.variant = port == 2u ?
    BCM2711_PIXELVALVE_HDMI0 : BCM2711_PIXELVALVE_HDMI1;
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
  session->controller.fault = false;
  session->controller.active = false;
  return 0;
}

int raspi4b_pixelvalve_close(struct raspi4b_pixelvalve_s *session)
{
  event(EV_PV_CLOSE);
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_pixelvalve_events_initialize(
  struct bcm2711_pixelvalve_events_s *events,
  struct bcm2711_pixelvalve_s *pixelvalve, uint32_t mask)
{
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
  assert(events->identity == events && events->ready);
  events->armed = true;
  return 0;
}

int bcm2711_pixelvalve_events_disarm(
  struct bcm2711_pixelvalve_events_s *events)
{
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

uint64_t bcm2711_pixelvalve_events_service_count(
  const struct bcm2711_pixelvalve_events_s *events)
{
  (void)events;
  return g_vsync_services;
}

int raspi4b_pixelvalve_irq_initialize(
  struct raspi4b_pixelvalve_irq_s *owner)
{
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
  g_vsync_quiet_port = port;
  return 0;
}

int raspi4b_pixelvalve_irq_attach(
  struct raspi4b_pixelvalve_irq_s *owner,
  const struct raspi4b_pixelvalve_s *session,
  struct bcm2711_pixelvalve_events_s *events)
{
  (void)session;
  owner->router.active_ports |= 1u;
  g_vsync_events = events;
  return 0;
}

int raspi4b_pixelvalve_irq_enable(
  struct raspi4b_pixelvalve_irq_s *owner)
{
  if (g_fail_vsync_enable)
    {
      g_fail_vsync_enable = false;
      owner->router.fault = true;
      owner->router.last_error = -EIO;
      return -EIO;
    }
  return 0;
}

int raspi4b_pixelvalve_irq_disable(
  struct raspi4b_pixelvalve_irq_s *owner)
{
  (void)owner;
  return 0;
}

int raspi4b_pixelvalve_irq_detach(
  struct raspi4b_pixelvalve_irq_s *owner,
  const struct raspi4b_pixelvalve_s *session)
{
  (void)session;
  owner->router.active_ports = 0u;
  return 0;
}

int raspi4b_pixelvalve_irq_close(
  struct raspi4b_pixelvalve_irq_s *owner)
{
  memset(owner, 0, sizeof(*owner));
  return 0;
}

int raspi4b_pixelvalve_irq_recover_close(
  struct raspi4b_pixelvalve_irq_s *owner)
{
  owner->router.fault = false;
  return 0;
}

uint32_t raspi4b_pixelvalve_irq_take(
  struct raspi4b_pixelvalve_irq_s *owner, unsigned int port, uint32_t mask)
{
  uint32_t value;
  if (g_vsync_events != NULL && g_vsync_events->pending != 0u)
    {
      g_vsync_consumed = g_vsync_pending;
      g_vsync_pending = 0u;
    }
  value = g_vsync_consumed & mask;
  g_vsync_consumed &= ~mask;
  g_vsync_pending &= ~mask;
  if (g_vsync_events != NULL)
    {
      value |= bcm2711_pixelvalve_events_take(g_vsync_events, mask);
    }
  (void)owner;
  (void)port;
  return value;
}

int bcm2711_hvs_validate_framebuffer(
  const struct bcm2711_hvs_config_s *config,
  const struct bcm2711_hvs_framebuffer_s *framebuffer)
{
  (void)config;
  return framebuffer != NULL && framebuffer->width != 0u &&
         framebuffer->height != 0u ? 0 : -EINVAL;
}

int bcm2711_pixelvalve_validate_timing(
  const struct bcm2711_pixelvalve_config_s *config,
  const struct bcm2711_pixelvalve_timing_s *timing)
{
  (void)config;
  return timing != NULL && timing->htotal != 0u ? 0 : -EINVAL;
}

int bcm2711_hdmi_clock_plan(unsigned int port, uint32_t pixel_hz,
                            struct bcm2711_hdmi_clock_plan_s *plan)
{
  (void)port;
  if (plan == NULL || pixel_hz == 0u)
    {
      return -EINVAL;
    }
  memset(plan, 0, sizeof(*plan));
  plan->pixel_hz = pixel_hz;
  return 0;
}

int raspi4b_hdmi_apply_timing_owned(
  struct raspi4b_hdmi_s *session,
  const struct bcm2711_hdmi_timing_s *timing,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  (void)timing;
  event(EV_TIMING_APPLY);
  assert(raspi4b_hdmi_clocks_owned(clocks));
  if (fail(FAIL_TIMING_APPLY))
    {
      session->timing.fault = true;
      return -EIO;
    }
  session->timing.applied = true;
  return 0;
}

int raspi4b_hdmi_apply_phy_owned(
  struct raspi4b_hdmi_s *session, uint32_t tmds_hz,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  assert(tmds_hz == g_pixel);
  event(EV_PHY_APPLY);
  assert(raspi4b_hdmi_clocks_owned(clocks));
  if (fail(FAIL_PHY_APPLY))
    {
      session->phy.fault = true;
      return -EIO;
    }
  session->phy.applied = true;
  return 0;
}

int raspi4b_hdmi_start_scheduler_owned(
  struct raspi4b_hdmi_s *session, bool hsync_positive,
  bool vsync_positive, const struct raspi4b_hdmi_clocks_s *clocks)
{
  (void)hsync_positive;
  (void)vsync_positive;
  event(EV_SCHED_START);
  assert(raspi4b_hdmi_clocks_owned(clocks));
  if (fail(FAIL_SCHED_START))
    {
      session->scheduler.fault = true;
      return -EIO;
    }
  session->scheduler.enabled = true;
  return 0;
}

int raspi4b_hdmi_stop_scheduler_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  event(EV_SCHED_STOP);
  assert(raspi4b_hdmi_clocks_owned(clocks));
  if (fail(FAIL_SCHED_STOP))
    {
      session->scheduler.fault = true;
      return -EIO;
    }
  session->scheduler.enabled = false;
  return 0;
}

int raspi4b_hdmi_stop_phy_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  event(EV_PHY_STOP);
  assert(raspi4b_hdmi_clocks_owned(clocks));
  if (fail(FAIL_PHY_STOP))
    {
      session->phy.fault = true;
      return -EIO;
    }
  session->phy.applied = false;
  return 0;
}

int raspi4b_hdmi_stop_timing_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  event(EV_TIMING_STOP);
  assert(raspi4b_hdmi_clocks_owned(clocks));
  if (fail(FAIL_TIMING_STOP))
    {
      session->timing.fault = true;
      return -EIO;
    }
  session->timing.applied = false;
  return 0;
}

int raspi4b_hdmi_recover_scheduler_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  event(EV_SCHED_RECOVER);
  assert(raspi4b_hdmi_clocks_owned(clocks));
  if (fail(FAIL_SCHED_RECOVER))
    {
      session->scheduler.fault = true;
      return -EIO;
    }
  session->scheduler.fault = false;
  session->scheduler.enabled = false;
  return 0;
}

int raspi4b_hdmi_recover_phy_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  event(EV_PHY_RECOVER);
  assert(raspi4b_hdmi_clocks_owned(clocks));
  if (fail(FAIL_PHY_RECOVER))
    {
      session->phy.fault = true;
      return -EIO;
    }
  session->phy.fault = false;
  session->phy.applied = false;
  return 0;
}

int raspi4b_hdmi_recover_timing_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  event(EV_TIMING_RECOVER);
  assert(raspi4b_hdmi_clocks_owned(clocks));
  if (fail(FAIL_TIMING_RECOVER))
    {
      session->timing.fault = true;
      return -EIO;
    }
  session->timing.fault = false;
  session->timing.applied = false;
  return 0;
}

int raspi4b_hdmi_recover_close(struct raspi4b_hdmi_s *session)
{
  event(EV_HDMI_CLOSE);
  (void)session;
  return 0;
}

int raspi4b_hdmi_close(struct raspi4b_hdmi_s *session)
{
  event(EV_HDMI_CLOSE);
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2835_framebuffer_surface_flush_all(
  struct bcm2835_framebuffer_surface_s *surface)
{
  g_surface_flushes++;
  return surface->pixel_order == BCM2835_FRAMEBUFFER_BGR ? 0 : -EINVAL;
}

static struct raspi4b_hdmi_pipeline_config_s make_config(unsigned int port)
{
  struct raspi4b_hdmi_pipeline_config_s config =
  {
    port, port == 0u ? 0u : 1u, 40u
  };

  return config;
}

static struct bcm2711_hdmi_timing_s make_timing(void)
{
  struct bcm2711_hdmi_timing_s timing =
  {
    640u, 656u, 752u, 800u,
    480u, 490u, 492u, 525u,
    true, true, false, false
  };

  return timing;
}

static struct bcm2711_hvs_framebuffer_s make_framebuffer(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer =
  {
    UINT32_C(0x100000), 640u, 480u, 2560u,
    BCM2711_HVS_FORMAT_XRGB8888
  };

  return framebuffer;
}

static void reset_model(void)
{
  memset(g_events, 0, sizeof(g_events));
  g_event_count = 0u;
  g_fail = FAIL_NONE;
  g_interrupt = false;
  g_hvs_output = BCM2711_HVS_OUTPUT_0;
  g_hvs_channel = 0u;
  g_pv_port = 0u;
  g_hdmi_port = 0u;
  g_pixel = 0u;
  g_fail_vsync_enable = false;
  g_vsync_pending = 0u;
  g_vsync_consumed = 0u;
  g_vsync_events = NULL;
  g_vsync_quiet_port = 0u;
  g_vsync_services = 0u;
  g_hvs_prepare = g_hvs_commit = g_hvs_complete = g_hvs_abort = 0u;
  g_flip_dlist = 0u;
  g_service_at_commit = 0u;
  g_surface_flushes = 0u;
}

static void initialize_ok(struct raspi4b_hdmi_pipeline_s *pipeline,
                          unsigned int port)
{
  struct raspi4b_hdmi_pipeline_config_s config = make_config(port);

  memset(pipeline, 0, sizeof(*pipeline));
  assert(raspi4b_hdmi_pipeline_initialize(pipeline, &config) == 0);
}

static void test_initialize(void)
{
  struct raspi4b_hdmi_pipeline_config_s config;
  struct raspi4b_hdmi_pipeline_s pipeline;

  reset_model();
  config = make_config(0u);
  assert(raspi4b_hdmi_pipeline_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_hdmi_pipeline_initialize(&pipeline, NULL) == -EINVAL);
  config.port = 2u;
  assert(raspi4b_hdmi_pipeline_initialize(&pipeline, &config) == -EINVAL);
  config = make_config(0u);
  memset(&pipeline, 0, sizeof(pipeline));
  g_fail = FAIL_HDMI_INIT;
  assert(raspi4b_hdmi_pipeline_initialize(&pipeline, &config) == -EIO);
  reset_model();
  g_fail = FAIL_CLOCK_INIT;
  assert(raspi4b_hdmi_pipeline_initialize(&pipeline, &config) == -EIO);
  reset_model();
  g_fail = FAIL_HVS_INIT;
  assert(raspi4b_hdmi_pipeline_initialize(&pipeline, &config) == -EIO);
  reset_model();
  g_fail = FAIL_PV_INIT;
  assert(raspi4b_hdmi_pipeline_initialize(&pipeline, &config) == -EIO);
  reset_model();
  initialize_ok(&pipeline, 0u);
  assert(g_hdmi_port == 0u && g_hvs_output == BCM2711_HVS_OUTPUT_4 &&
         g_hvs_channel == 0u && g_pv_port == 2u);
  assert(raspi4b_hdmi_pipeline_initialize(&pipeline, &config) == -EBUSY);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
  assert(pipeline.identity == NULL &&
         raspi4b_hdmi_pipeline_close(&pipeline) == -ENODEV);
  reset_model();
  initialize_ok(&pipeline, 1u);
  assert(g_hdmi_port == 1u && g_hvs_output == BCM2711_HVS_OUTPUT_5 &&
         g_hvs_channel == 1u && g_pv_port == 4u);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
}

static void test_start_stop_order(void)
{
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct bcm2711_hdmi_timing_s timing = make_timing();
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();

  reset_model();
  initialize_ok(&pipeline, 0u);
  clear_events();
  assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                     UINT32_C(25000000)) == 0);
  assert(g_event_count == 6u);
  assert(g_events[0] == EV_HVS_START &&
         g_events[1] == EV_CLOCK_START &&
         g_events[2] == EV_TIMING_APPLY &&
         g_events[3] == EV_PHY_APPLY &&
         g_events[4] == EV_PV_START &&
         g_events[5] == EV_SCHED_START);
  assert(pipeline.hvs_started && pipeline.clocks_started &&
         pipeline.timing_applied && pipeline.phy_applied &&
         pipeline.pixelvalve_started && pipeline.scheduler_started &&
         !pipeline.fault);
  clear_events();
  assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                     UINT32_C(25000000)) == -EBUSY);
  assert(g_event_count == 0u);
  assert(raspi4b_hdmi_pipeline_stop(&pipeline) == 0);
  assert(g_event_count == 6u);
  assert(g_events[0] == EV_SCHED_STOP &&
         g_events[1] == EV_PV_STOP &&
         g_events[2] == EV_PHY_STOP &&
         g_events[3] == EV_TIMING_STOP &&
         g_events[4] == EV_CLOCK_STOP &&
         g_events[5] == EV_HVS_STOP);
  assert(!pipeline.hvs_started && !pipeline.clocks_started &&
         !pipeline.timing_applied && !pipeline.phy_applied &&
         !pipeline.pixelvalve_started && !pipeline.scheduler_started);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
}

static void test_failure_recovery(void)
{
  const enum failure_e failures[] =
  {
    FAIL_HVS_START, FAIL_CLOCK_START, FAIL_TIMING_APPLY,
    FAIL_PHY_APPLY, FAIL_PV_START, FAIL_SCHED_START
  };
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct bcm2711_hdmi_timing_s timing = make_timing();
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  unsigned int index;

  for (index = 0; index < sizeof(failures) / sizeof(failures[0]); index++)
    {
      reset_model();
      initialize_ok(&pipeline, 0u);
      g_fail = failures[index];
      assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                         UINT32_C(25000000)) == -EIO);
      assert(pipeline.fault);
      assert(raspi4b_hdmi_pipeline_recover_close(&pipeline) == 0);
      assert(!pipeline.fault && pipeline.identity == &pipeline);
      assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                         UINT32_C(25000000)) == 0);
      assert(raspi4b_hdmi_pipeline_stop(&pipeline) == 0);
      assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
    }
}

static void test_stop_failure_recovery(void)
{
  const enum failure_e failures[] =
  {
    FAIL_SCHED_STOP, FAIL_PV_STOP, FAIL_PHY_STOP,
    FAIL_TIMING_STOP, FAIL_HVS_STOP, FAIL_CLOCK_STOP
  };
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct bcm2711_hdmi_timing_s timing = make_timing();
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  unsigned int index;

  for (index = 0; index < sizeof(failures) / sizeof(failures[0]); index++)
    {
      reset_model();
      initialize_ok(&pipeline, 0u);
      assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                         UINT32_C(25000000)) == 0);
      g_fail = failures[index];
      assert(raspi4b_hdmi_pipeline_stop(&pipeline) == -EIO);
      assert(pipeline.fault);
      assert(raspi4b_hdmi_pipeline_recover_close(&pipeline) == 0);
      assert(!pipeline.fault);
      assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                         UINT32_C(25000000)) == 0);
      assert(raspi4b_hdmi_pipeline_stop(&pipeline) == 0);
      assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
    }
}

static void test_surface_and_validation(void)
{
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct bcm2711_hdmi_timing_s timing = make_timing();
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  struct bcm2835_framebuffer_surface_s surface;

  reset_model();
  initialize_ok(&pipeline, 0u);
  memset(&surface, 0, sizeof(surface));
  surface.active = true;
  surface.bus_address = UINT32_C(0x200000);
  surface.width = timing.hdisplay;
  surface.height = timing.vdisplay;
  surface.pitch_bytes = 2560u;
  surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  assert(raspi4b_hdmi_pipeline_start_surface(
    &pipeline, &surface, &timing, UINT32_C(25000000)) == 0);
  assert(raspi4b_hdmi_pipeline_stop(&pipeline) == 0);
  surface.active = false;
  assert(raspi4b_hdmi_pipeline_start_surface(
    &pipeline, &surface, &timing, UINT32_C(25000000)) == -ENODEV);
  surface.active = true;
  surface.pixel_order = BCM2835_FRAMEBUFFER_RGB;
  assert(raspi4b_hdmi_pipeline_start_surface(
    &pipeline, &surface, &timing, UINT32_C(25000000)) == -ENOTSUP);
  surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_REVERSED;
  assert(raspi4b_hdmi_pipeline_start_surface(
    &pipeline, &surface, &timing, UINT32_C(25000000)) == -ENOTSUP);
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  surface.width = timing.hdisplay - 1u;
  assert(raspi4b_hdmi_pipeline_start_surface(
    &pipeline, &surface, &timing, UINT32_C(25000000)) == -EINVAL);
  framebuffer.width = timing.hdisplay - 1u;
  assert(raspi4b_hdmi_pipeline_start(
    &pipeline, &framebuffer, &timing, UINT32_C(25000000)) == -EINVAL);
  assert(raspi4b_hdmi_pipeline_start(
    &pipeline, &framebuffer, &timing, 0u) == -EINVAL);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
}

static void test_edid_start(void)
{
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct raspberrypi_edid_s edid;
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();

  reset_model();
  initialize_ok(&pipeline, 0u);
  g_fail_edid_read = true;
  assert(raspi4b_hdmi_pipeline_start_edid(
    &pipeline, &framebuffer, &edid) == -EIO);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
  g_fail_edid_read = false;
  reset_model();
  initialize_ok(&pipeline, 0u);
  g_fail_edid_timing = true;
  assert(raspi4b_hdmi_pipeline_start_edid(
    &pipeline, &framebuffer, &edid) == -EINVAL);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
  g_fail_edid_timing = false;
  reset_model();
  initialize_ok(&pipeline, 0u);
  assert(raspi4b_hdmi_pipeline_start_edid(
    &pipeline, &framebuffer, &edid) == 0);
  assert(raspi4b_hdmi_pipeline_stop(&pipeline) == 0);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
}

static void test_edid_surface_start(void)
{
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct raspberrypi_edid_s edid;
  struct bcm2835_framebuffer_surface_s surface = {0};

  reset_model();
  initialize_ok(&pipeline, 0u);
  surface.active = true;
  surface.bus_address = UINT32_C(0x200000);
  surface.width = 640u;
  surface.height = 480u;
  surface.pitch_bytes = 2560u;
  surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  assert(raspi4b_hdmi_pipeline_start_edid_surface(
    &pipeline, NULL, &edid) == -EINVAL);
  assert(raspi4b_hdmi_pipeline_start_edid_surface(
    &pipeline, &surface, &edid) == 0);
  assert(raspi4b_hdmi_pipeline_stop(&pipeline) == 0);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
}

static void test_interrupt_and_close(void)
{
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct bcm2711_hdmi_timing_s timing = make_timing();
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();

  reset_model();
  initialize_ok(&pipeline, 0u);
  g_interrupt = true;
  assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                     UINT32_C(25000000)) == -EPERM);
  assert(raspi4b_hdmi_pipeline_stop(&pipeline) == -EPERM);
  assert(raspi4b_hdmi_pipeline_recover_close(&pipeline) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
}

static void test_vsync_lifecycle(void)
{
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct bcm2711_hdmi_timing_s timing = make_timing();
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();

  reset_model();
  initialize_ok(&pipeline, 0u);
  assert(raspi4b_hdmi_pipeline_arm_vsync(&pipeline, false) == -EBUSY);
  assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                     UINT32_C(25000000)) == 0);
  assert(raspi4b_hdmi_pipeline_arm_vsync(&pipeline, false) == 0);
  assert(pipeline.vsync_armed && g_vsync_events != NULL);
  g_vsync_pending = BCM2711_PIXELVALVE_EVENT_VFP_START;
  pipeline.vsync_events.pending = g_vsync_pending;
  assert(raspi4b_hdmi_pipeline_take_vsync(
    &pipeline, BCM2711_PIXELVALVE_EVENT_ALL) ==
    BCM2711_PIXELVALVE_EVENT_VFP_START);
  assert(raspi4b_hdmi_pipeline_disarm_vsync(&pipeline) == 0);
  assert(!pipeline.vsync_armed);
  assert(raspi4b_hdmi_pipeline_stop(&pipeline) == 0);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);

  reset_model();
  initialize_ok(&pipeline, 1u);
  assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                     UINT32_C(25000000)) == 0);
  assert(raspi4b_hdmi_pipeline_arm_vsync(&pipeline, false) == -EPERM);
  assert(raspi4b_hdmi_pipeline_arm_vsync(&pipeline, true) == 0);
  assert(g_vsync_quiet_port == 1u);
  assert(raspi4b_hdmi_pipeline_stop(&pipeline) == 0);
  assert(!pipeline.vsync_armed);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);

  reset_model();
  initialize_ok(&pipeline, 0u);
  assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                     UINT32_C(25000000)) == 0);
  g_fail_vsync_enable = true;
  assert(raspi4b_hdmi_pipeline_arm_vsync(&pipeline, false) == -EIO);
  assert(pipeline.fault);
  assert(raspi4b_hdmi_pipeline_recover_close(&pipeline) == 0);
  assert(!pipeline.fault && !pipeline.vsync_armed);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
}

static void test_flip_lifecycle(void)
{
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct bcm2711_hdmi_timing_s timing = make_timing();
  struct bcm2711_hvs_framebuffer_s first = make_framebuffer();
  struct bcm2711_hvs_framebuffer_s second = first;

  second.dma_address = UINT32_C(0x200000);
  reset_model();
  initialize_ok(&pipeline, 0u);
  assert(raspi4b_hdmi_pipeline_start(&pipeline, &first, &timing,
                                     UINT32_C(25000000)) == 0);
  assert(raspi4b_hdmi_pipeline_prepare_flip(&pipeline, &second, 64u) ==
         -EBUSY);
  assert(raspi4b_hdmi_pipeline_arm_vsync(&pipeline, false) == 0);
  assert(raspi4b_hdmi_pipeline_prepare_flip(&pipeline, &second, 64u) == 0 &&
         g_hvs_prepare == 1u && g_flip_dlist == 64u);
  assert(raspi4b_hdmi_pipeline_poll_flip(&pipeline) == -EBUSY);
  pipeline.vsync_events.pending |= BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(raspi4b_hdmi_pipeline_commit_flip(&pipeline) == 0 &&
         g_hvs_commit == 1u && g_service_at_commit == g_vsync_services);
  assert(pipeline.vsync_events.pending == 0u);

  /* A new service count without VFP_START is not a completion signal. */
  pipeline.vsync_events.pending = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(raspi4b_hdmi_pipeline_poll_flip(&pipeline) == -EAGAIN);
  assert(g_hvs_complete == 0u &&
         pipeline.vsync_events.pending ==
           BCM2711_PIXELVALVE_EVENT_VFP_START);
  g_vsync_services++;
  assert(raspi4b_hdmi_pipeline_poll_flip(&pipeline) == 0);
  assert(g_hvs_complete == 1u && !pipeline.hvs.controller.flip_pending &&
         pipeline.hvs.controller.flip_sequence == 1u);

  /* A post-commit service with no event remains waiting. */
  assert(raspi4b_hdmi_pipeline_prepare_flip(&pipeline, &first, 32u) == 0);
  assert(raspi4b_hdmi_pipeline_commit_flip(&pipeline) == 0);
  g_vsync_services++;
  assert(raspi4b_hdmi_pipeline_poll_flip(&pipeline) == -EAGAIN);
  assert(g_hvs_complete == 1u);
  pipeline.vsync_events.pending = BCM2711_PIXELVALVE_EVENT_VFP_START;
  assert(raspi4b_hdmi_pipeline_poll_flip(&pipeline) == 0);
  assert(g_hvs_complete == 2u);

  assert(raspi4b_hdmi_pipeline_prepare_flip(&pipeline, &first, 32u) == 0);
  assert(raspi4b_hdmi_pipeline_abort_flip(&pipeline) == 0 &&
         g_hvs_abort == 1u);
  assert(raspi4b_hdmi_pipeline_stop(&pipeline) == 0);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
}

static void test_flip_surface_flush(void)
{
  struct raspi4b_hdmi_pipeline_s pipeline;
  struct bcm2711_hdmi_timing_s timing = make_timing();
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  struct bcm2835_framebuffer_surface_s surface = {0};

  surface.active = true;
  surface.bus_address = UINT32_C(0x200000);
  surface.width = 640u;
  surface.height = 480u;
  surface.pitch_bytes = 2560u;
  surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  surface.alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  reset_model();
  initialize_ok(&pipeline, 0u);
  assert(raspi4b_hdmi_pipeline_start(&pipeline, &framebuffer, &timing,
                                     UINT32_C(25000000)) == 0);
  assert(raspi4b_hdmi_pipeline_arm_vsync(&pipeline, false) == 0);
  surface.pixel_order = BCM2835_FRAMEBUFFER_RGB;
  assert(raspi4b_hdmi_pipeline_prepare_flip_surface(
    &pipeline, &surface, 64u) == -ENOTSUP);
  assert(g_surface_flushes == 0u && g_hvs_prepare == 0u);
  surface.pixel_order = BCM2835_FRAMEBUFFER_BGR;
  assert(raspi4b_hdmi_pipeline_prepare_flip_surface(
    &pipeline, &surface, 64u) == 0);
  assert(g_surface_flushes == 1u && g_hvs_prepare == 1u &&
         g_flip_dlist == 64u);
  assert(raspi4b_hdmi_pipeline_abort_flip(&pipeline) == 0);
  assert(raspi4b_hdmi_pipeline_stop(&pipeline) == 0);
  assert(raspi4b_hdmi_pipeline_close(&pipeline) == 0);
}

int main(void)
{
  test_initialize();
  test_start_stop_order();
  test_failure_recovery();
  test_stop_failure_recovery();
  test_surface_and_validation();
  test_edid_start();
  test_edid_surface_start();
  test_interrupt_and_close();
  test_vsync_lifecycle();
  test_flip_lifecycle();
  test_flip_surface_flush();
  puts("Pi 4B HVS/PV/HDMI pipeline tests passed.");
  return 0;
}
