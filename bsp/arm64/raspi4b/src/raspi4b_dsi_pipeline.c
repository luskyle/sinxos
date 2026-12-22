/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_pipeline.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_dsi_pipeline.h"

static bool pipeline_valid(const struct raspi4b_dsi_pipeline_s *pipeline)
{
  return pipeline != NULL && pipeline->identity == pipeline &&
         pipeline->ready;
}

static int pipeline_fault(struct raspi4b_dsi_pipeline_s *pipeline,
                          int error)
{
  pipeline->fault = true;
  pipeline->last_error = error;
  return error;
}

static bool pipeline_backlight_ready(
  const struct raspi4b_dsi_pipeline_s *pipeline)
{
  return pipeline->display.backlight_owned &&
         pipeline->display.backlight.ready && !pipeline->display.fault;
}

int raspi4b_dsi_pipeline_initialize(
  struct raspi4b_dsi_pipeline_s *pipeline,
  const struct raspi4b_dsi_pipeline_config_s *config)
{
  struct raspi4b_dsi_pipeline_s local;
  enum bcm2711_hvs_output_e output;
  int ret;

  if (pipeline == NULL || config == NULL || config->dsi_index >= 2u ||
      config->panel_compatible == NULL || config->panel_config == NULL ||
      config->gpio_config == NULL)
    {
      return -EINVAL;
    }
  if (pipeline->identity != NULL)
    {
      return -EBUSY;
    }
  if (config->dsi_index == 0u && config->hvs_channel != 0u)
    {
      return -EINVAL;
    }

  memset(&local, 0, sizeof(local));
  output = config->dsi_index == 0u ? BCM2711_HVS_OUTPUT_0 :
                                     BCM2711_HVS_OUTPUT_3;
  ret = raspi4b_hvs_initialize(&local.hvs, output, config->hvs_channel,
                               config->dlist_dword);
  if (ret == 0)
    {
      ret = raspi4b_pixelvalve_initialize(
        &local.pixelvalve, config->dsi_index, config->double_clock);
    }
  if (ret == 0)
    {
      ret = raspi4b_dsi_display_initialize(
        &local.display, config->panel_compatible, config->dsi_format,
        config->panel_config, config->gpio_config,
        config->backlight_max_clock_hz);
    }
  if (ret < 0)
    {
      memset(&local, 0, sizeof(local));
      return ret;
    }
  local.identity = pipeline;
  local.ready = true;
  *pipeline = local;
  return 0;
}

int raspi4b_dsi_pipeline_start(
  struct raspi4b_dsi_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  const struct bcm2711_pixelvalve_timing_s *timing,
  const struct raspi4b_dsi_clock_limits_s *limits, bool enable_irq)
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
      pipeline->pixelvalve.controller.fault || pipeline->display.fault)
    {
      return -EUCLEAN;
    }
  if (pipeline->hvs_started || pipeline->pixelvalve_started ||
      pipeline->display_started)
    {
      return -EBUSY;
    }
  if (limits == NULL)
    {
      return -EINVAL;
    }
  ret = bcm2711_hvs_validate_framebuffer(
    &pipeline->hvs.controller.config, framebuffer);
  if (ret == 0)
    {
      ret = bcm2711_pixelvalve_validate_timing(
        &pipeline->pixelvalve.controller.config, timing);
    }
  if (ret == 0 && (framebuffer->width != timing->hdisplay ||
                   framebuffer->height != timing->vdisplay))
    {
      ret = -EINVAL;
    }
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

  pipeline->display_started = true;
  ret = raspi4b_dsi_display_start(&pipeline->display, limits, enable_irq);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  if (pipeline_backlight_ready(pipeline))
    {
      ret = raspi4b_dsi_panel_backlight_set(&pipeline->display.backlight,
                                             false);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
    }

  pipeline->pixelvalve_started = true;
  ret = raspi4b_pixelvalve_start(&pipeline->pixelvalve, timing);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  if (pipeline_backlight_ready(pipeline))
    {
      ret = raspi4b_dsi_panel_backlight_set(&pipeline->display.backlight,
                                             true);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
    }
  pipeline->last_error = 0;
  return 0;
}

int raspi4b_dsi_pipeline_start_surface(
  struct raspi4b_dsi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  const struct bcm2711_pixelvalve_timing_s *timing,
  const struct raspi4b_dsi_clock_limits_s *limits, bool enable_irq)
{
  struct bcm2711_hvs_framebuffer_s framebuffer;
  int ret;

  if (!pipeline_valid(pipeline) || surface == NULL || timing == NULL)
    {
      return -EINVAL;
    }
  if (!surface->active)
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
  if (surface->width != timing->hdisplay ||
      surface->height != timing->vdisplay)
    {
      return -EINVAL;
    }
  framebuffer.dma_address = surface->bus_address;
  framebuffer.width = surface->width;
  framebuffer.height = surface->height;
  framebuffer.stride = surface->pitch_bytes;
  framebuffer.format = surface->alpha_mode == BCM2835_FRAMEBUFFER_ALPHA_IGNORED ?
                       BCM2711_HVS_FORMAT_XRGB8888 :
                       BCM2711_HVS_FORMAT_ARGB8888;
  ret = bcm2835_framebuffer_surface_flush_all(surface);
  if (ret < 0)
    {
      return ret;
    }
  return raspi4b_dsi_pipeline_start(pipeline, &framebuffer, timing, limits,
                                    enable_irq);
}

int raspi4b_dsi_pipeline_arm_vsync(
  struct raspi4b_dsi_pipeline_s *pipeline, bool confirm_shared_quiet)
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
      pipeline->pixelvalve.controller.fault || pipeline->display.fault ||
      pipeline->vsync_irq.router.fault)
    {
      return -EUCLEAN;
    }
  if (pipeline->vsync_armed || !pipeline->hvs_started ||
      !pipeline->pixelvalve_started || !pipeline->display_started)
    {
      return -EBUSY;
    }
  if (pipeline->pixelvalve.port == 1u && !confirm_shared_quiet)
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
  if (pipeline->pixelvalve.port == 1u)
    {
      ret = raspi4b_pixelvalve_irq_cover_quiet(&pipeline->vsync_irq, 4u);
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

int raspi4b_dsi_pipeline_disarm_vsync(
  struct raspi4b_dsi_pipeline_s *pipeline)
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

uint32_t raspi4b_dsi_pipeline_take_vsync(
  struct raspi4b_dsi_pipeline_s *pipeline, uint32_t mask)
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

int raspi4b_dsi_pipeline_stop(struct raspi4b_dsi_pipeline_s *pipeline)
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
      pipeline->pixelvalve.controller.fault || pipeline->display.fault ||
      pipeline->vsync_irq.router.fault)
    {
      return pipeline->vsync_irq.router.fault ?
             pipeline_fault(pipeline, pipeline->vsync_irq.router.last_error) :
             -EUCLEAN;
    }
  if (!pipeline->hvs_started && !pipeline->pixelvalve_started &&
      !pipeline->display_started)
    {
      return -EINVAL;
    }
  if (pipeline->vsync_armed)
    {
      ret = raspi4b_dsi_pipeline_disarm_vsync(pipeline);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (pipeline->display_started && pipeline_backlight_ready(pipeline))
    {
      ret = raspi4b_dsi_panel_backlight_set(&pipeline->display.backlight,
                                             false);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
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
  if (pipeline->hvs_started)
    {
      ret = raspi4b_hvs_stop(&pipeline->hvs);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->hvs_started = false;
    }
  if (pipeline->display_started)
    {
      ret = raspi4b_dsi_display_stop(&pipeline->display);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->display_started = false;
    }
  pipeline->fault = false;
  pipeline->last_error = 0;
  return 0;
}

int raspi4b_dsi_pipeline_recover_close(
  struct raspi4b_dsi_pipeline_s *pipeline)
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
  if (!pipeline->fault && !pipeline->hvs.controller.fault &&
      !pipeline->pixelvalve.controller.fault && !pipeline->display.fault &&
      !pipeline->vsync_irq.router.fault)
    {
      return (pipeline->hvs_started || pipeline->pixelvalve_started ||
              pipeline->display_started) ?
             raspi4b_dsi_pipeline_stop(pipeline) : 0;
    }

  if (pipeline->display_started && pipeline_backlight_ready(pipeline))
    {
      ret = raspi4b_dsi_panel_backlight_set(&pipeline->display.backlight,
                                             false);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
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
      pipeline->vsync_armed = false;
    }
  if (pipeline->pixelvalve_started)
    {
      ret = raspi4b_pixelvalve_recover_close(&pipeline->pixelvalve);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->pixelvalve_started = false;
    }
  if (pipeline->hvs_started)
    {
      ret = raspi4b_hvs_recover_close(&pipeline->hvs);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->hvs_started = false;
    }
  if (pipeline->display_started)
    {
      ret = raspi4b_dsi_display_recover_close(&pipeline->display);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->display_started = false;
    }
  memset(pipeline, 0, sizeof(*pipeline));
  return 0;
}

int raspi4b_dsi_pipeline_close(struct raspi4b_dsi_pipeline_s *pipeline)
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
      pipeline->pixelvalve.controller.fault || pipeline->display.fault)
    {
      return -EUCLEAN;
    }
  if (pipeline->hvs_started || pipeline->pixelvalve_started ||
      pipeline->display_started)
    {
      ret = raspi4b_dsi_pipeline_stop(pipeline);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = raspi4b_pixelvalve_close(&pipeline->pixelvalve);
  if (ret == 0)
    {
      ret = raspi4b_hvs_close(&pipeline->hvs);
    }
  if (ret == 0)
    {
      ret = raspi4b_dsi_display_close(&pipeline->display);
    }
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  memset(pipeline, 0, sizeof(*pipeline));
  return 0;
}
