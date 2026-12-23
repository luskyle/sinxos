/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi_pipeline.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_hdmi_pipeline.h"

static bool pipeline_valid(const struct raspi4b_hdmi_pipeline_s *pipeline)
{
  return pipeline != NULL && pipeline->identity == pipeline &&
         pipeline->ready && pipeline->hdmi.identity == &pipeline->hdmi &&
         pipeline->hdmi.ready && pipeline->clocks.identity == &pipeline->clocks &&
         pipeline->clocks.ready && pipeline->hvs.identity == &pipeline->hvs &&
         pipeline->hvs.ready && pipeline->pixelvalve.identity ==
         &pipeline->pixelvalve && pipeline->pixelvalve.ready;
}

static int pipeline_fault(struct raspi4b_hdmi_pipeline_s *pipeline,
                          int error)
{
  pipeline->fault = true;
  pipeline->last_error = error;
  return error;
}

static bool pipeline_component_fault(
  const struct raspi4b_hdmi_pipeline_s *pipeline)
{
  return pipeline->hdmi.fault || pipeline->hdmi.controller.fault ||
         pipeline->hdmi.timing.fault || pipeline->hdmi.phy.fault ||
         pipeline->hdmi.scheduler.fault || pipeline->hdmi.audio.fault ||
         pipeline->clocks.fault ||
         pipeline->hvs.fault || pipeline->hvs.controller.fault ||
         pipeline->pixelvalve.controller.fault ||
         pipeline->vsync_irq.router.fault;
}

int raspi4b_hdmi_pipeline_arm_vsync(
  struct raspi4b_hdmi_pipeline_s *pipeline, bool confirm_shared_quiet)
{
  int ret;

  if (!pipeline_valid(pipeline))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (pipeline->fault || pipeline->hvs.controller.fault ||
      pipeline->pixelvalve.controller.fault ||
      pipeline->vsync_irq.router.fault)
    {
      return -EUCLEAN;
    }
  if (pipeline->vsync_armed || !pipeline->hvs_started ||
      !pipeline->pixelvalve_started || !pipeline->scheduler_started)
    {
      return -EBUSY;
    }
  if (pipeline->pixelvalve.port == 4u && !confirm_shared_quiet)
    {
      return -EPERM;
    }
  ret = bcm2711_pixelvalve_events_initialize(
    &pipeline->vsync_events, &pipeline->pixelvalve.controller,
    BCM2711_PIXELVALVE_EVENT_VFP_START);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_pixelvalve_irq_initialize(&pipeline->vsync_irq);
  if (ret < 0)
    {
      memset(&pipeline->vsync_events, 0, sizeof(pipeline->vsync_events));
      return ret;
    }
  if (pipeline->pixelvalve.port == 4u)
    {
      ret = raspi4b_pixelvalve_irq_cover_quiet(&pipeline->vsync_irq, 1u);
      if (ret < 0)
        {
          (void)raspi4b_pixelvalve_irq_close(&pipeline->vsync_irq);
          memset(&pipeline->vsync_events, 0, sizeof(pipeline->vsync_events));
          return ret;
        }
    }
  pipeline->vsync_armed = true;
  ret = bcm2711_pixelvalve_events_arm(&pipeline->vsync_events);
  if (ret == 0)
    {
      ret = raspi4b_pixelvalve_irq_attach(
        &pipeline->vsync_irq, &pipeline->pixelvalve,
        &pipeline->vsync_events);
    }
  if (ret == 0)
    {
      ret = raspi4b_pixelvalve_irq_enable(&pipeline->vsync_irq);
    }
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  return 0;
}

int raspi4b_hdmi_pipeline_disarm_vsync(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  int ret;

  if (!pipeline_valid(pipeline))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (pipeline->fault || pipeline->vsync_irq.router.fault)
    {
      return -EUCLEAN;
    }
  if (!pipeline->vsync_armed)
    {
      return -EINVAL;
    }
  if (pipeline->vsync_events.pending != 0u)
    {
      return -EBUSY;
    }
  ret = raspi4b_pixelvalve_irq_disable(&pipeline->vsync_irq);
  if (ret == 0)
    {
      ret = bcm2711_pixelvalve_events_disarm(&pipeline->vsync_events);
    }
  if (ret == 0)
    {
      ret = raspi4b_pixelvalve_irq_detach(&pipeline->vsync_irq,
                                          &pipeline->pixelvalve);
    }
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  ret = bcm2711_pixelvalve_events_uninitialize(&pipeline->vsync_events);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  ret = raspi4b_pixelvalve_irq_close(&pipeline->vsync_irq);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  pipeline->vsync_armed = false;
  return 0;
}

uint32_t raspi4b_hdmi_pipeline_take_vsync(
  struct raspi4b_hdmi_pipeline_s *pipeline, uint32_t mask)
{
  uint32_t value;

  if (!pipeline_valid(pipeline))
    {
      return 0u;
    }
  value = raspi4b_pixelvalve_irq_take(
    &pipeline->vsync_irq, pipeline->pixelvalve.port, mask);
  if (pipeline->vsync_irq.router.fault)
    {
      (void)pipeline_fault(pipeline,
                           pipeline->vsync_irq.router.last_error);
    }
  return value;
}

static bool pipeline_flip_ready(
  const struct raspi4b_hdmi_pipeline_s *pipeline)
{
  return pipeline->vsync_armed && pipeline->vsync_events.identity != NULL &&
         pipeline->vsync_events.armed &&
         !pipeline->vsync_events.fault &&
         !pipeline->vsync_irq.router.fault;
}

static int pipeline_surface_framebuffer(
  struct bcm2835_framebuffer_surface_s *surface,
  struct bcm2711_hvs_framebuffer_s *framebuffer)
{
  if (surface == NULL || !surface->active)
    {
      return -ENODEV;
    }
  if (surface->pixel_order != BCM2835_FRAMEBUFFER_BGR)
    {
      return -ENOTSUP;
    }
  if (surface->alpha_mode == BCM2835_FRAMEBUFFER_ALPHA_REVERSED)
    {
      return -ENOTSUP;
    }
  framebuffer->dma_address = surface->bus_address;
  framebuffer->width = surface->width;
  framebuffer->height = surface->height;
  framebuffer->stride = surface->pitch_bytes;
  framebuffer->format =
    surface->alpha_mode == BCM2835_FRAMEBUFFER_ALPHA_IGNORED ?
    BCM2711_HVS_FORMAT_XRGB8888 : BCM2711_HVS_FORMAT_ARGB8888;
  return 0;
}

static int pipeline_flip_error(
  struct raspi4b_hdmi_pipeline_s *pipeline, int error)
{
  if (error == 0)
    {
      pipeline->last_error = 0;
      return 0;
    }
  if (error == -EAGAIN)
    {
      return error;
    }
  return pipeline->fault || pipeline_component_fault(pipeline) ?
         pipeline_fault(pipeline, error) : error;
}

int raspi4b_hdmi_pipeline_prepare_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  uint32_t dlist_dword)
{
  int ret;

  if (!pipeline_valid(pipeline))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (pipeline->fault || pipeline_component_fault(pipeline))
    {
      return -EUCLEAN;
    }
  if (!pipeline->hvs_started || !pipeline->pixelvalve_started ||
      !pipeline->scheduler_started || !pipeline_flip_ready(pipeline))
    {
      return -EBUSY;
    }
  ret = raspi4b_hvs_prepare_flip(&pipeline->hvs, framebuffer,
                                 dlist_dword);
  return pipeline_flip_error(pipeline, ret);
}

int raspi4b_hdmi_pipeline_prepare_flip_surface(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  uint32_t dlist_dword)
{
  struct bcm2711_hvs_framebuffer_s framebuffer;
  int ret;

  ret = pipeline_surface_framebuffer(surface, &framebuffer);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2835_framebuffer_surface_flush_all(surface);
  if (ret < 0)
    {
      return ret;
    }
  return raspi4b_hdmi_pipeline_prepare_flip(
    pipeline, &framebuffer, dlist_dword);
}

int raspi4b_hdmi_pipeline_commit_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  irqstate_t flags;
  int ret;

  if (!pipeline_valid(pipeline))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (pipeline->fault || pipeline_component_fault(pipeline))
    {
      return -EUCLEAN;
    }
  if (!pipeline_flip_ready(pipeline) || !pipeline->hvs.controller.flip_pending ||
      pipeline->hvs.controller.flip_committed)
    {
      return -EBUSY;
    }

  /* Commit and establish the post-commit event baseline as one IRQ-disabled
   * step. Any event already pending is from an older frame and is discarded. */
  flags = enter_critical_section();
  ret = raspi4b_hvs_commit_flip(&pipeline->hvs);
  if (ret == 0)
    {
      (void)bcm2711_pixelvalve_events_take(
        &pipeline->vsync_events, BCM2711_PIXELVALVE_EVENT_VFP_START);
      pipeline->flip_vsync_service =
        bcm2711_pixelvalve_events_service_count(&pipeline->vsync_events);
      if (pipeline->vsync_irq.router.fault)
        {
          ret = pipeline->vsync_irq.router.last_error;
        }
    }
  leave_critical_section(flags);
  return pipeline_flip_error(pipeline, ret);
}

int raspi4b_hdmi_pipeline_poll_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  uint64_t services;
  uint32_t events;
  int ret;

  if (!pipeline_valid(pipeline))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (pipeline->fault || pipeline_component_fault(pipeline))
    {
      return -EUCLEAN;
    }
  if (!pipeline_flip_ready(pipeline) ||
      !pipeline->hvs.controller.flip_pending ||
      !pipeline->hvs.controller.flip_committed)
    {
      return -EBUSY;
    }

  services = bcm2711_pixelvalve_events_service_count(
    &pipeline->vsync_events);
  if (services == pipeline->flip_vsync_service)
    {
      return -EAGAIN;
    }
  events = raspi4b_hdmi_pipeline_take_vsync(
    pipeline, BCM2711_PIXELVALVE_EVENT_VFP_START);
  if (pipeline->fault)
    {
      return pipeline->last_error;
    }
  if (events == 0u)
    {
      return -EAGAIN;
    }

  ret = raspi4b_hvs_complete_flip(&pipeline->hvs);
  return pipeline_flip_error(pipeline, ret);
}

int raspi4b_hdmi_pipeline_abort_flip(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  int ret;

  if (!pipeline_valid(pipeline))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (pipeline->fault || pipeline_component_fault(pipeline))
    {
      return -EUCLEAN;
    }
  ret = raspi4b_hvs_abort_flip(&pipeline->hvs);
  return pipeline_flip_error(pipeline, ret);
}

int raspi4b_hdmi_pipeline_initialize(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct raspi4b_hdmi_pipeline_config_s *config)
{
  enum bcm2711_hvs_output_e output;
  unsigned int pv_port;
  int ret;

  if (pipeline == NULL || config == NULL || config->port >= 2u)
    {
      return -EINVAL;
    }
  if (pipeline->identity != NULL)
    {
      return -EBUSY;
    }
  if (config->port == 0u && config->hvs_channel != 0u)
    {
      return -EINVAL;
    }
  memset(pipeline, 0, sizeof(*pipeline));
  output = config->port == 0u ? BCM2711_HVS_OUTPUT_4 :
                                BCM2711_HVS_OUTPUT_5;
  pv_port = config->port == 0u ? 2u : 4u;
  ret = raspi4b_hdmi_initialize(&pipeline->hdmi, config->port);
  if (ret == 0)
    {
      ret = raspi4b_hdmi_clocks_initialize(
        &pipeline->clocks, config->port, &pipeline->hdmi.firmware_clock);
    }
  if (ret == 0)
    {
      ret = raspi4b_hvs_initialize(&pipeline->hvs, output,
                                   config->hvs_channel, config->dlist_dword);
    }
  if (ret == 0)
    {
      ret = raspi4b_pixelvalve_initialize(&pipeline->pixelvalve,
                                          pv_port, false);
    }
  if (ret < 0)
    {
      memset(pipeline, 0, sizeof(*pipeline));
      return ret;
    }
  pipeline->identity = pipeline;
  pipeline->ready = true;
  return 0;
}

static int pipeline_validate(
  const struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  const struct bcm2711_hdmi_timing_s *timing, uint32_t pixel_hz)
{
  struct bcm2711_pixelvalve_timing_s pv_timing;
  struct bcm2711_hdmi_clock_plan_s plan;
  int ret;

  ret = bcm2711_hvs_validate_framebuffer(
    &pipeline->hvs.controller.config, framebuffer);
  if (ret == 0)
    {
      pv_timing.hdisplay = timing->hdisplay;
      pv_timing.hsync_start = timing->hsync_start;
      pv_timing.hsync_end = timing->hsync_end;
      pv_timing.htotal = timing->htotal;
      pv_timing.vdisplay = timing->vdisplay;
      pv_timing.vsync_start = timing->vsync_start;
      pv_timing.vsync_end = timing->vsync_end;
      pv_timing.vtotal = timing->vtotal;
      pv_timing.interlaced = timing->interlaced;
      ret = bcm2711_pixelvalve_validate_timing(
        &pipeline->pixelvalve.controller.config, &pv_timing);
    }
  if (ret == 0 && (framebuffer->width != timing->hdisplay ||
                   framebuffer->height != timing->vdisplay))
    {
      ret = -EINVAL;
    }
  if (ret == 0)
    {
      ret = bcm2711_hdmi_clock_plan(pipeline->hdmi.port, pixel_hz, &plan);
    }
  return ret;
}

int raspi4b_hdmi_pipeline_start(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  const struct bcm2711_hdmi_timing_s *timing, uint32_t pixel_hz)
{
  int ret;

  if (!pipeline_valid(pipeline))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (pipeline->fault || pipeline_component_fault(pipeline))
    {
      return -EUCLEAN;
    }
  if (pipeline->hvs_started || pipeline->clocks_started ||
      pipeline->timing_applied || pipeline->phy_applied ||
      pipeline->scheduler_started || pipeline->pixelvalve_started)
    {
      return -EBUSY;
    }
  if (framebuffer == NULL || timing == NULL)
    {
      return -EINVAL;
    }
  ret = pipeline_validate(pipeline, framebuffer, timing, pixel_hz);
  if (ret < 0)
    {
      return ret;
    }

  pipeline->hvs_started = true;
  ret = raspi4b_hvs_start(&pipeline->hvs, framebuffer);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  pipeline->clocks_started = true;
  ret = raspi4b_hdmi_clocks_start(&pipeline->clocks, pixel_hz);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  pipeline->timing_applied = true;
  ret = raspi4b_hdmi_apply_timing_owned(
    &pipeline->hdmi, timing, &pipeline->clocks);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  pipeline->phy_applied = true;
  ret = raspi4b_hdmi_apply_phy_owned(
    &pipeline->hdmi, pixel_hz, &pipeline->clocks);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  pipeline->pixelvalve_started = true;
  {
    struct bcm2711_pixelvalve_timing_s pv_timing =
    {
      timing->hdisplay, timing->hsync_start, timing->hsync_end,
      timing->htotal, timing->vdisplay, timing->vsync_start,
      timing->vsync_end, timing->vtotal, timing->interlaced
    };

    ret = raspi4b_pixelvalve_start(&pipeline->pixelvalve, &pv_timing);
  }
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  pipeline->scheduler_started = true;
  ret = raspi4b_hdmi_start_scheduler_owned(
    &pipeline->hdmi, timing->hsync_positive, timing->vsync_positive,
    &pipeline->clocks);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  pipeline->last_error = 0;
  return 0;
}

int raspi4b_hdmi_pipeline_start_surface(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  const struct bcm2711_hdmi_timing_s *timing, uint32_t pixel_hz)
{
  struct bcm2711_hvs_framebuffer_s framebuffer;
  int ret;

  if (!pipeline_valid(pipeline) || surface == NULL || timing == NULL)
    {
      return -EINVAL;
    }
  if (surface->width != timing->hdisplay ||
      surface->height != timing->vdisplay)
    {
      return -EINVAL;
    }
  ret = pipeline_surface_framebuffer(surface, &framebuffer);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2835_framebuffer_surface_flush_all(surface);
  if (ret < 0)
    {
      return ret;
    }
  return raspi4b_hdmi_pipeline_start(pipeline, &framebuffer, timing,
                                     pixel_hz);
}

int raspi4b_hdmi_pipeline_start_edid(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  struct raspberrypi_edid_s *edid)
{
  struct bcm2711_hdmi_timing_s timing;
  uint32_t pixel_hz;
  int ret;

  if (!pipeline_valid(pipeline) || framebuffer == NULL || edid == NULL)
    {
      return -EINVAL;
    }
  ret = raspi4b_hdmi_read_edid(&pipeline->hdmi, edid);
  if (ret == 0)
    {
      ret = raspberrypi_edid_preferred_timing(edid, &pixel_hz, &timing);
    }
  if (ret == 0)
    {
      ret = raspi4b_hdmi_pipeline_start(pipeline, framebuffer, &timing,
                                        pixel_hz);
    }
  return ret;
}

int raspi4b_hdmi_pipeline_start_edid_surface(
  struct raspi4b_hdmi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  struct raspberrypi_edid_s *edid)
{
  struct bcm2711_hdmi_timing_s timing;
  uint32_t pixel_hz;
  int ret;

  if (!pipeline_valid(pipeline) || surface == NULL || edid == NULL)
    {
      return !pipeline_valid(pipeline) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (pipeline->fault || pipeline_component_fault(pipeline))
    {
      return -EUCLEAN;
    }
  if (pipeline->hvs_started || pipeline->clocks_started ||
      pipeline->timing_applied || pipeline->phy_applied ||
      pipeline->scheduler_started || pipeline->pixelvalve_started)
    {
      return -EBUSY;
    }
  ret = raspi4b_hdmi_read_edid(&pipeline->hdmi, edid);
  if (ret == 0)
    {
      ret = raspberrypi_edid_preferred_timing(edid, &pixel_hz, &timing);
    }
  if (ret == 0)
    {
      ret = raspi4b_hdmi_pipeline_start_surface(pipeline, surface, &timing,
                                                pixel_hz);
    }
  return ret;
}

int raspi4b_hdmi_pipeline_stop(struct raspi4b_hdmi_pipeline_s *pipeline)
{
  int ret;

  if (!pipeline_valid(pipeline))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (pipeline->fault || pipeline_component_fault(pipeline))
    {
      return -EUCLEAN;
    }
  if (!pipeline->hvs_started && !pipeline->clocks_started &&
      !pipeline->timing_applied && !pipeline->phy_applied &&
      !pipeline->scheduler_started && !pipeline->pixelvalve_started)
    {
      return -EINVAL;
    }
  if (pipeline->vsync_armed)
    {
      ret = raspi4b_hdmi_pipeline_disarm_vsync(pipeline);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
    }
  if (pipeline->scheduler_started)
    {
      ret = raspi4b_hdmi_stop_scheduler_owned(&pipeline->hdmi,
                                              &pipeline->clocks);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->scheduler_started = false;
    }
  if (pipeline->pixelvalve_started)
    {
      ret = raspi4b_pixelvalve_stop(&pipeline->pixelvalve);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->pixelvalve_started = false;
    }
  if (pipeline->phy_applied)
    {
      ret = raspi4b_hdmi_stop_phy_owned(&pipeline->hdmi,
                                        &pipeline->clocks);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->phy_applied = false;
    }
  if (pipeline->timing_applied)
    {
      ret = raspi4b_hdmi_stop_timing_owned(&pipeline->hdmi,
                                           &pipeline->clocks);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->timing_applied = false;
    }
  if (pipeline->clocks_started)
    {
      ret = raspi4b_hdmi_clocks_stop(&pipeline->clocks);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->clocks_started = false;
    }
  if (pipeline->hvs_started)
    {
      ret = raspi4b_hvs_stop(&pipeline->hvs);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->hvs_started = false;
    }
  pipeline->last_error = 0;
  return 0;
}

int raspi4b_hdmi_pipeline_recover_close(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  int ret;

  if (!pipeline_valid(pipeline))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!pipeline->fault && !pipeline_component_fault(pipeline))
    {
      return pipeline->hvs_started || pipeline->clocks_started ||
             pipeline->timing_applied || pipeline->phy_applied ||
             pipeline->scheduler_started || pipeline->pixelvalve_started ||
             pipeline->vsync_armed ?
             raspi4b_hdmi_pipeline_stop(pipeline) : 0;
    }
  if (pipeline->vsync_armed || pipeline->vsync_irq.router.fault)
    {
      ret = raspi4b_pixelvalve_irq_recover_close(&pipeline->vsync_irq);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      if (pipeline->vsync_events.identity != NULL)
        {
          (void)bcm2711_pixelvalve_events_take(
            &pipeline->vsync_events, BCM2711_PIXELVALVE_EVENT_ALL);
        }
      if (pipeline->vsync_events.identity != NULL &&
          (pipeline->vsync_events.armed || pipeline->vsync_events.fault))
        {
          ret = bcm2711_pixelvalve_events_recover_close(
            &pipeline->vsync_events);
          if (ret < 0)
            {
              return pipeline_fault(pipeline, ret);
            }
        }
      if (pipeline->vsync_events.identity != NULL)
        {
          ret = bcm2711_pixelvalve_events_uninitialize(
            &pipeline->vsync_events);
          if (ret < 0)
            {
              return pipeline_fault(pipeline, ret);
            }
        }
      ret = raspi4b_pixelvalve_irq_close(&pipeline->vsync_irq);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->vsync_armed = false;
    }
  if (pipeline->scheduler_started || pipeline->hdmi.scheduler.fault)
    {
      if (pipeline->hdmi.scheduler.fault ||
          pipeline->scheduler_started)
        {
          ret = raspi4b_hdmi_recover_scheduler_owned(&pipeline->hdmi,
                                                     &pipeline->clocks);
          if (ret < 0)
            {
              return pipeline_fault(pipeline, ret);
            }
        }
      pipeline->scheduler_started = false;
    }
  if (pipeline->pixelvalve_started ||
      pipeline->pixelvalve.controller.active ||
      pipeline->pixelvalve.controller.fault)
    {
      ret = raspi4b_pixelvalve_recover_close(&pipeline->pixelvalve);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->pixelvalve_started = false;
    }
  if (pipeline->phy_applied || pipeline->hdmi.phy.fault)
    {
      ret = raspi4b_hdmi_recover_phy_owned(&pipeline->hdmi,
                                           &pipeline->clocks);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->phy_applied = false;
    }
  if (pipeline->timing_applied || pipeline->hdmi.timing.fault)
    {
      ret = raspi4b_hdmi_recover_timing_owned(&pipeline->hdmi,
                                              &pipeline->clocks);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->timing_applied = false;
    }
  if (pipeline->hdmi.controller.fault)
    {
      ret = raspi4b_hdmi_recover_close(&pipeline->hdmi);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
    }
  if (pipeline->clocks_started || pipeline->clocks.fault)
    {
      ret = raspi4b_hdmi_clocks_recover_close(&pipeline->clocks);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->clocks_started = false;
    }
  if (pipeline->hvs_started || pipeline->hvs.controller.active ||
      pipeline->hvs.controller.fault || pipeline->hvs.fault)
    {
      ret = raspi4b_hvs_recover_close(&pipeline->hvs);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->hvs_started = false;
    }
  pipeline->fault = false;
  pipeline->last_error = 0;
  return 0;
}

int raspi4b_hdmi_pipeline_close(
  struct raspi4b_hdmi_pipeline_s *pipeline)
{
  int ret;

  if (!pipeline_valid(pipeline))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (pipeline->fault || pipeline_component_fault(pipeline))
    {
      return -EUCLEAN;
    }
  if (pipeline->hvs_started || pipeline->clocks_started ||
      pipeline->timing_applied || pipeline->phy_applied ||
      pipeline->scheduler_started || pipeline->pixelvalve_started ||
      pipeline->vsync_armed)
    {
      ret = raspi4b_hdmi_pipeline_stop(pipeline);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = raspi4b_hdmi_clocks_close(&pipeline->clocks);
  if (ret == 0)
    {
      ret = raspi4b_hdmi_close(&pipeline->hdmi);
    }
  if (ret == 0)
    {
      ret = raspi4b_pixelvalve_close(&pipeline->pixelvalve);
    }
  if (ret == 0)
    {
      ret = raspi4b_hvs_close(&pipeline->hvs);
    }
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  memset(pipeline, 0, sizeof(*pipeline));
  return 0;
}
