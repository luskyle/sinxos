/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_display.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_display.h"
#include "raspi4b_hdmi_resources.h"

static bool display_valid(const struct raspi4b_hdmi_display_s *display)
{
  return display != NULL && display->identity == display && display->ready &&
         display->pipeline.identity == &display->pipeline &&
         display->pipeline.ready && display->hpd.identity == &display->hpd &&
         display->hpd.ready;
}

static int display_fault(struct raspi4b_hdmi_display_s *display, int error)
{
  display->fault = true;
  display->last_error = error;
  return error;
}

static bool display_component_fault(
  const struct raspi4b_hdmi_display_s *display)
{
  return display->pipeline.fault || display->hpd.fault ||
         display->l2.fault ||
         display->l2_controller.controller.fault ||
         display->pipeline.hdmi.fault ||
         display->pipeline.hdmi.controller.fault ||
         display->pipeline.hdmi.timing.fault ||
         display->pipeline.hdmi.phy.fault ||
         display->pipeline.hdmi.scheduler.fault ||
         display->pipeline.hdmi.audio.fault ||
         display->pipeline.hdmi.cec.fault ||
         display->pipeline.clocks.fault ||
         display->pipeline.hvs.fault ||
         display->pipeline.hvs.controller.fault ||
         display->pipeline.pixelvalve.controller.fault;
}

static int display_cleanup_initialized(
  struct raspi4b_hdmi_display_s *display)
{
  int ret = 0;
  int cleanup;

  if (display->hpd.identity != NULL)
    {
      cleanup = raspi4b_hdmi_hpd_close(&display->hpd);
      if (cleanup < 0 && ret == 0)
        {
          ret = cleanup;
        }
    }
  if (display->l2.identity != NULL)
    {
      cleanup = raspi4b_hdmi_l2_close(&display->l2);
      if (cleanup < 0 && ret == 0)
        {
          ret = cleanup;
        }
    }
  if (display->l2_controller.identity != NULL)
    {
      cleanup = raspi4b_hdmi_l2_controller_close(
        &display->l2_controller);
      if (cleanup < 0 && ret == 0)
        {
          ret = cleanup;
        }
    }
  if (display->pipeline.identity != NULL)
    {
      cleanup = raspi4b_hdmi_pipeline_close(&display->pipeline);
      if (cleanup < 0 && ret == 0)
        {
          ret = cleanup;
        }
    }
  return ret;
}

static int display_framebuffer_configure(
  const struct bcm2711_hdmi_timing_s *timing,
  struct bcm2835_framebuffer_config_s *config)
{
  uint64_t bytes;

  if (timing->hdisplay == 0u || timing->vdisplay == 0u ||
      timing->hdisplay > UINT32_MAX / 4u)
    {
      return -ERANGE;
    }
  bytes = (uint64_t)timing->hdisplay * 4u * timing->vdisplay;
  if (bytes > UINT32_MAX)
    {
      return -ERANGE;
    }
  memset(config, 0, sizeof(*config));
  config->physical_width = timing->hdisplay;
  config->physical_height = timing->vdisplay;
  config->virtual_width = timing->hdisplay;
  config->virtual_height = timing->vdisplay;
  config->pixel_order = BCM2835_FRAMEBUFFER_BGR;
  config->alpha_mode = BCM2835_FRAMEBUFFER_ALPHA_IGNORED;
  config->alignment = 4096u;
  config->maximum_bytes = (uint32_t)bytes;
  return 0;
}

static int display_start_video(struct raspi4b_hdmi_display_s *display,
                               struct bcm2835_framebuffer_surface_s *surface)
{
  int ret;

  if (display->video_started)
    {
      ret = raspi4b_hdmi_pipeline_stop(&display->pipeline);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->video_started = false;
    }
  ret = raspi4b_hdmi_pipeline_start_edid_surface(&display->pipeline,
                                                 surface, &display->edid);
  if (ret < 0)
    {
      display->edid_valid = false;
      return display_fault(display, ret);
    }
  display->edid_valid = true;
  display->video_started = true;
  display->last_error = 0;
  return 0;
}

static int display_stop_video(struct raspi4b_hdmi_display_s *display)
{
  int ret;

  if (display->video_started)
    {
      ret = raspi4b_hdmi_pipeline_stop(&display->pipeline);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->video_started = false;
    }
  if (display->flip_started)
    {
      ret = raspi4b_hdmi_flip_release_stopped(&display->flip);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->flip_started = false;
      display->flip_committed = false;
    }
  if (display->framebuffer_published)
    {
      ret = raspi4b_framebuffer_dev_unregister(&display->fbdev);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->framebuffer_published = false;
    }
  if (display->framebuffer_started)
    {
      ret = raspi4b_framebuffer_session_close(&display->framebuffer);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->framebuffer_started = false;
    }
  return 0;
}

int raspi4b_hdmi_display_initialize(
  struct raspi4b_hdmi_display_s *display,
  const struct raspi4b_hdmi_display_config_s *config)
{
  struct raspi4b_hdmi_resources_s resources;
  struct raspi4b_hdmi_pipeline_config_s pipeline;
  int ret;

  if (display == NULL || config == NULL || display->identity != NULL ||
      config->pipeline.port >= RASPI4B_HDMI_COUNT)
    {
      return -EINVAL;
    }
  memset(display, 0, sizeof(*display));
  display->flip_ops = config->flip_ops != NULL ?
                      config->flip_ops : &g_raspi4b_hdmi_flip_ops;
  pipeline = config->pipeline;
  ret = raspi4b_hdmi_pipeline_initialize(&display->pipeline, &pipeline);
  if (ret < 0)
    {
      int cleanup;

      cleanup = display_cleanup_initialized(display);
      memset(display, 0, sizeof(*display));
      return cleanup < 0 ? cleanup : ret;
    }
  ret = raspi4b_hdmi_resources_parse(fdt_get(), fdt_get_size(), &resources);
  if (ret == 0)
    {
      ret = raspi4b_hdmi_l2_controller_initialize(
        &display->l2_controller, &resources);
    }
  if (ret == 0)
    {
      ret = raspi4b_hdmi_l2_initialize(
        &display->l2, &display->l2_controller, pipeline.port);
    }
  if (ret == 0)
    {
      ret = raspi4b_hdmi_hpd_initialize(
        &display->hpd, &display->pipeline.hdmi, &display->l2);
    }
  if (ret < 0)
    {
      int cleanup;

      cleanup = display_cleanup_initialized(display);
      memset(display, 0, sizeof(*display));
      return cleanup < 0 ? cleanup : ret;
    }
  display->identity = display;
  display->ready = true;
  return 0;
}

int raspi4b_hdmi_display_start(
  struct raspi4b_hdmi_display_s *display,
  struct bcm2835_framebuffer_surface_s *surface,
  bool *connected)
{
  bool observed;
  uint32_t hotplug;
  int ret;

  if (!display_valid(display) || surface == NULL || connected == NULL)
    {
      return !display_valid(display) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault || display_component_fault(display))
    {
      return -EUCLEAN;
    }
  if (display->video_started)
    {
      return -EBUSY;
    }
  if (!display->hotplug_started)
    {
      ret = raspi4b_hdmi_l2_start(&display->l2);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      ret = raspi4b_hdmi_hpd_start(&display->hpd);
      if (ret < 0)
        {
          int cleanup = raspi4b_hdmi_l2_stop(&display->l2);

          return display_fault(display, cleanup < 0 ? cleanup : ret);
        }
      display->hotplug_started = true;
    }
  ret = raspi4b_hdmi_hpd_observe(&display->hpd, &observed, &hotplug);
  if (ret < 0)
    {
      int cleanup = raspi4b_hdmi_hpd_stop(&display->hpd);

      if (cleanup == 0)
        {
          display->hotplug_started = false;
          cleanup = raspi4b_hdmi_l2_stop(&display->l2);
        }
      return display_fault(display, cleanup < 0 ? cleanup : ret);
    }
  display->connected = observed;
  *connected = observed;
  if (!observed)
    {
      display->edid_valid = false;
      display->last_error = 0;
      return 0;
    }
  return display_start_video(display, surface);
}

int raspi4b_hdmi_display_start_edid(
  struct raspi4b_hdmi_display_s *display, bool *connected)
{
  struct bcm2711_hdmi_timing_s timing;
  struct bcm2835_framebuffer_config_s config;
  struct bcm2835_framebuffer_surface_s *surface;
  uint32_t pixel_hz;
  bool observed;
  uint32_t hotplug;
  int ret;

  if (!display_valid(display) || connected == NULL)
    {
      return !display_valid(display) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault || display_component_fault(display))
    {
      return -EUCLEAN;
    }
  if (display->video_started || display->framebuffer_started)
    {
      return -EBUSY;
    }
  if (!display->hotplug_started)
    {
      ret = raspi4b_hdmi_l2_start(&display->l2);
      if (ret == 0)
        {
          ret = raspi4b_hdmi_hpd_start(&display->hpd);
        }
      if (ret < 0)
        {
          int cleanup;

          display->identity = display;
          display->ready = true;
          cleanup = display_cleanup_initialized(display);
          display->identity = NULL;
          display->ready = false;
          return display_fault(display, cleanup < 0 ? cleanup : ret);
        }
      display->hotplug_started = true;
    }
  ret = raspi4b_hdmi_hpd_observe(&display->hpd, &observed, &hotplug);
  if (ret < 0)
    {
      return display_fault(display, ret);
    }
  display->connected = observed;
  *connected = observed;
  if (!observed)
    {
      display->edid_valid = false;
      display->last_error = 0;
      return 0;
    }
  ret = raspi4b_hdmi_read_edid(&display->pipeline.hdmi, &display->edid);
  if (ret == 0)
    {
      ret = raspberrypi_edid_preferred_timing(
        &display->edid, &pixel_hz, &timing);
    }
  display->edid_valid = ret == 0;
  if (ret == 0)
    {
      ret = display_framebuffer_configure(&timing, &config);
    }
  if (ret == 0)
    {
      ret = raspi4b_framebuffer_session_initialize(
        &display->framebuffer, &config);
      if (ret == 0)
        {
          display->framebuffer_started = true;
        }
    }
  if (ret == 0)
    {
      ret = raspi4b_framebuffer_session_get_surface(
        &display->framebuffer, &surface);
    }
  if (ret == 0)
    {
      ret = raspi4b_framebuffer_dev_attach(
        &display->fbdev, "/dev/fb0", &display->framebuffer);
      if (ret == 0)
        {
          display->framebuffer_published = true;
        }
    }
  if (ret == 0)
    {
      ret = raspi4b_hdmi_pipeline_start_surface(
        &display->pipeline, surface, &timing, pixel_hz);
      if (ret == 0)
        {
          display->video_started = true;
        }
    }
  if (ret < 0)
    {
      if (display->framebuffer_started)
        {
          if (display->framebuffer_published)
            {
              (void)raspi4b_framebuffer_dev_unregister(&display->fbdev);
              display->framebuffer_published = false;
            }
          (void)raspi4b_framebuffer_session_recover_close(
            &display->framebuffer);
          display->framebuffer_started = false;
        }
      return display_fault(display, ret);
    }
  display->last_error = 0;
  return 0;
}

int raspi4b_hdmi_display_arm_vsync(
  struct raspi4b_hdmi_display_s *display, bool confirm_shared_quiet)
{
  if (!display_valid(display) || !display->video_started ||
      !display->hpd.started)
    {
      return !display_valid(display) ? -ENODEV : -EBUSY;
    }
  if (display->fault || display_component_fault(display))
    {
      return -EUCLEAN;
    }
  return raspi4b_hdmi_pipeline_arm_vsync(&display->pipeline,
                                         confirm_shared_quiet);
}

int raspi4b_hdmi_display_disarm_vsync(
  struct raspi4b_hdmi_display_s *display)
{
  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (!display->pipeline.vsync_armed)
    {
      return -EINVAL;
    }
  return raspi4b_hdmi_pipeline_disarm_vsync(&display->pipeline);
}

uint32_t raspi4b_hdmi_display_take_vsync(
  struct raspi4b_hdmi_display_s *display, uint32_t mask)
{
  if (!display_valid(display) || !display->pipeline.vsync_armed)
    {
      return 0u;
    }
  return raspi4b_hdmi_pipeline_take_vsync(&display->pipeline, mask);
}

int raspi4b_hdmi_display_prepare_flip(
  struct raspi4b_hdmi_display_s *display, uint32_t dlist_dword)
{
  struct bcm2835_framebuffer_surface_s *surface;
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault || display_component_fault(display))
    {
      return -EUCLEAN;
    }
  if (!display->video_started || !display->framebuffer_started ||
      !display->pipeline.vsync_armed || display->flip_committed)
    {
      return -EBUSY;
    }
  if (!display->flip_started)
    {
      ret = raspi4b_framebuffer_session_get_surface(
        &display->framebuffer, &surface);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      ret = raspi4b_hdmi_flip_initialize(
        &display->flip, surface, display->flip_ops);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->flip_started = true;
    }
  surface = raspi4b_hdmi_flip_next_surface(&display->flip);
  if (surface == NULL)
    {
      return -EBUSY;
    }
  ret = raspi4b_hdmi_pipeline_prepare_flip_surface(
    &display->pipeline, surface, dlist_dword);
  if (ret < 0)
    {
      return display_fault(display, ret);
    }
  display->last_error = 0;
  return 0;
}

int raspi4b_hdmi_display_commit_flip(
  struct raspi4b_hdmi_display_s *display)
{
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault || display_component_fault(display))
    {
      return -EUCLEAN;
    }
  if (!display->flip_started || display->flip_committed ||
      !display->video_started)
    {
      return -EBUSY;
    }
  ret = raspi4b_hdmi_flip_commit(&display->flip);
  if (ret < 0)
    {
      return display_fault(display, ret);
    }
  display->flip_committed = true;
  ret = raspi4b_hdmi_pipeline_commit_flip(&display->pipeline);
  return ret < 0 ? display_fault(display, ret) : 0;
}

int raspi4b_hdmi_display_poll_flip(
  struct raspi4b_hdmi_display_s *display)
{
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault || display_component_fault(display))
    {
      return -EUCLEAN;
    }
  if (!display->flip_started || !display->flip_committed)
    {
      return -EBUSY;
    }
  ret = raspi4b_hdmi_pipeline_poll_flip(&display->pipeline);
  if (ret == 0)
    {
      ret = raspi4b_hdmi_flip_complete(&display->flip);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->flip_committed = false;
    }
  else if (ret != -EAGAIN)
    {
      return display_fault(display, ret);
    }
  return ret;
}

int raspi4b_hdmi_display_abort_flip(
  struct raspi4b_hdmi_display_s *display)
{
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault || display_component_fault(display))
    {
      return -EUCLEAN;
    }
  if (!display->flip_started || display->flip_committed)
    {
      return -EBUSY;
    }
  ret = raspi4b_hdmi_pipeline_abort_flip(&display->pipeline);
  return ret < 0 ? display_fault(display, ret) : 0;
}

int raspi4b_hdmi_display_service(
  struct raspi4b_hdmi_display_s *display,
  bool *connected, bool *reconnect_required)
{
  bool observed;
  uint32_t hotplug;
  int ret;

  if (!display_valid(display) || connected == NULL ||
      reconnect_required == NULL)
    {
      return !display_valid(display) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!display->hotplug_started)
    {
      return display->fault ? -EUCLEAN : -EBUSY;
    }
  if (bcm2711_hdmi_hpd_peek(&display->hpd.hpd) == 0)
    {
      return -ENOENT;
    }
  /* Observe the hotplug edge without a video clock lease active. */
  ret = display_stop_video(display);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_hdmi_hpd_service(&display->hpd, &observed, &hotplug);
  if (ret < 0)
    {
      return display_fault(display, ret);
    }
  display->connected = observed;
  *connected = observed;
  if (!observed)
    {
      display->edid_valid = false;
      *reconnect_required = false;
      display->last_error = 0;
      return 0;
    }
  display->edid_valid = false;
  *reconnect_required = true;
  display->last_error = 0;
  return 0;
}

int raspi4b_hdmi_display_stop(struct raspi4b_hdmi_display_s *display)
{
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault || display_component_fault(display))
    {
      return -EUCLEAN;
    }
  ret = display_stop_video(display);
  if (ret < 0)
    {
      return ret;
    }
  if (display->hotplug_started)
    {
      ret = raspi4b_hdmi_hpd_stop(&display->hpd);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->hotplug_started = false;
    }
  if (display->l2.identity != NULL && display->l2.session.active)
    {
      ret = raspi4b_hdmi_l2_stop(&display->l2);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
    }
  display->connected = false;
  display->edid_valid = false;
  display->last_error = 0;
  return 0;
}

int raspi4b_hdmi_display_recover_close(
  struct raspi4b_hdmi_display_s *display)
{
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!display->fault && !display_component_fault(display))
    {
      return display->video_started || display->framebuffer_started ||
             display->hotplug_started || display->l2.session.active ?
             raspi4b_hdmi_display_stop(display) : 0;
    }
  if (display->video_started || display->pipeline.fault ||
      display->pipeline.hdmi.fault ||
      display->pipeline.hdmi.controller.fault ||
      display->pipeline.hdmi.timing.fault ||
      display->pipeline.hdmi.phy.fault ||
      display->pipeline.hdmi.scheduler.fault ||
      display->pipeline.hdmi.audio.fault ||
      display->pipeline.hdmi.cec.fault ||
      display->pipeline.clocks.fault ||
      display->pipeline.hvs.fault ||
      display->pipeline.hvs.controller.fault ||
      display->pipeline.pixelvalve.controller.fault)
    {
      ret = raspi4b_hdmi_pipeline_recover_close(&display->pipeline);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->video_started = false;
    }
  if (display->flip_started)
    {
      ret = raspi4b_hdmi_flip_release_stopped(&display->flip);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->flip_started = false;
      display->flip_committed = false;
    }
  if (display->framebuffer_started)
    {
      if (display->framebuffer_published)
        {
          ret = raspi4b_framebuffer_dev_unregister(&display->fbdev);
          if (ret < 0)
            {
              return display_fault(display, ret);
            }
          display->framebuffer_published = false;
        }
      ret = raspi4b_framebuffer_session_recover_close(
        &display->framebuffer);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->framebuffer_started = false;
    }
  if (display->hpd.fault)
    {
      ret = raspi4b_hdmi_hpd_recover_close(&display->hpd);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->hotplug_started = false;
    }
  else if (display->hotplug_started || display->hpd.started ||
           display->hpd.parent_held)
    {
      ret = raspi4b_hdmi_hpd_stop(&display->hpd);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->hotplug_started = false;
    }
  if (display->l2.fault)
    {
      ret = raspi4b_hdmi_l2_recover_close(&display->l2);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
    }
  else if (display->l2.session.active)
    {
      ret = raspi4b_hdmi_l2_stop(&display->l2);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
    }
  display->connected = false;
  display->edid_valid = false;
  display->fault = false;
  display->last_error = 0;
  return 0;
}

int raspi4b_hdmi_display_close(struct raspi4b_hdmi_display_s *display)
{
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault || display_component_fault(display))
    {
      return -EUCLEAN;
    }
  ret = raspi4b_hdmi_display_stop(display);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_hdmi_hpd_close(&display->hpd);
  if (ret == 0)
    {
      ret = raspi4b_hdmi_l2_close(&display->l2);
    }
  if (ret == 0)
    {
      ret = raspi4b_hdmi_l2_controller_close(&display->l2_controller);
    }
  if (ret == 0)
    {
      ret = raspi4b_hdmi_pipeline_close(&display->pipeline);
    }
  if (ret < 0)
    {
      return display_fault(display, ret);
    }
  memset(display, 0, sizeof(*display));
  return 0;
}
