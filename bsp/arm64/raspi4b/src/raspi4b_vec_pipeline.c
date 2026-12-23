/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_vec_pipeline.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_vec_pipeline.h"

#define VEC_PIPELINE_HVS_CHANNEL 1u

static bool pipeline_valid(const struct raspi4b_vec_pipeline_s *pipeline)
{
  return pipeline != NULL && pipeline->identity == pipeline &&
         pipeline->ready;
}

static int pipeline_fault(struct raspi4b_vec_pipeline_s *pipeline,
                          int error)
{
  pipeline->fault = true;
  pipeline->last_error = error;
  return error;
}

static bool pipeline_started(const struct raspi4b_vec_pipeline_s *pipeline)
{
  return pipeline->hvs_started || pipeline->vec_prepared ||
         pipeline->pixelvalve_started || pipeline->vec_enabled;
}

static bool pipeline_component_fault(
  const struct raspi4b_vec_pipeline_s *pipeline)
{
  return pipeline->hvs.fault || pipeline->hvs.controller.fault ||
         pipeline->pixelvalve.controller.fault || pipeline->vec.fault ||
         pipeline->vec.controller.fault || pipeline->vsync_irq.router.fault;
}

static void vec_timing_to_pixelvalve(
  const struct bcm2711_vec_timing_s *timing,
  struct bcm2711_pixelvalve_timing_s *pixelvalve)
{
  pixelvalve->hdisplay = timing->hdisplay;
  pixelvalve->hsync_start = timing->hsync_start;
  pixelvalve->hsync_end = timing->hsync_end;
  pixelvalve->htotal = timing->htotal;
  pixelvalve->vdisplay = timing->vdisplay;
  pixelvalve->vsync_start = timing->vsync_start;
  pixelvalve->vsync_end = timing->vsync_end;
  pixelvalve->vtotal = timing->vtotal;
  pixelvalve->interlaced = timing->interlaced;
}

int raspi4b_vec_pipeline_initialize(
  struct raspi4b_vec_pipeline_s *pipeline,
  const struct raspi4b_vec_pipeline_config_s *config)
{
  struct raspi4b_vec_pipeline_s local;
  int ret;

  if (pipeline == NULL || config == NULL ||
      config->hvs_channel != VEC_PIPELINE_HVS_CHANNEL)
    {
      return -EINVAL;
    }
  if (pipeline->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  ret = raspi4b_hvs_initialize(&local.hvs, BCM2711_HVS_OUTPUT_1,
                               VEC_PIPELINE_HVS_CHANNEL,
                               config->dlist_dword);
  if (ret == 0)
    {
      ret = raspi4b_pixelvalve_initialize(
        &local.pixelvalve, RASPI4B_PIXELVALVE_PORT3, false);
    }
  if (ret == 0)
    {
      ret = raspi4b_vec_initialize(&local.vec);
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

static int pipeline_validate(
  const struct raspi4b_vec_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  enum bcm2711_vec_mode_e mode,
  const struct bcm2711_vec_timing_s *timing)
{
  struct bcm2711_pixelvalve_timing_s pixelvalve;
  int ret;

  ret = bcm2711_hvs_validate_framebuffer(
    &pipeline->hvs.controller.config, framebuffer);
  if (ret == 0)
    {
      ret = bcm2711_vec_validate_timing(mode, timing);
    }
  if (ret == 0)
    {
      vec_timing_to_pixelvalve(timing, &pixelvalve);
      ret = bcm2711_pixelvalve_validate_timing(
        &pipeline->pixelvalve.controller.config, &pixelvalve);
    }
  if (ret == 0 && (framebuffer->width != timing->hdisplay ||
                   framebuffer->height != timing->vdisplay))
    {
      ret = -EINVAL;
    }
  return ret;
}

int raspi4b_vec_pipeline_start(
  struct raspi4b_vec_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  enum bcm2711_vec_mode_e mode,
  const struct bcm2711_vec_timing_s *timing)
{
  struct bcm2711_pixelvalve_timing_s pixelvalve_timing;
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
  if (pipeline_started(pipeline))
    {
      return -EBUSY;
    }
  ret = pipeline_validate(pipeline, framebuffer, mode, timing);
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

  pipeline->vec_prepared = true;
  ret = raspi4b_vec_prepare(&pipeline->vec, mode, timing);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }

  pipeline->pixelvalve_started = true;
  vec_timing_to_pixelvalve(timing, &pixelvalve_timing);
  ret = raspi4b_pixelvalve_start(&pipeline->pixelvalve,
                                 &pixelvalve_timing);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }

  pipeline->vec_enabled = true;
  ret = raspi4b_vec_enable(&pipeline->vec);
  if (ret < 0)
    {
      return pipeline_fault(pipeline, ret);
    }
  pipeline->last_error = 0;
  return 0;
}

int raspi4b_vec_pipeline_start_surface(
  struct raspi4b_vec_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  enum bcm2711_vec_mode_e mode,
  const struct bcm2711_vec_timing_s *timing)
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
  framebuffer.format =
    surface->alpha_mode == BCM2835_FRAMEBUFFER_ALPHA_IGNORED ?
    BCM2711_HVS_FORMAT_XRGB8888 : BCM2711_HVS_FORMAT_ARGB8888;
  ret = bcm2835_framebuffer_surface_flush_all(surface);
  if (ret < 0)
    {
      return ret;
    }
  return raspi4b_vec_pipeline_start(pipeline, &framebuffer, mode, timing);
}

int raspi4b_vec_pipeline_arm_vsync(
  struct raspi4b_vec_pipeline_s *pipeline)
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
  if (pipeline->vsync_armed || !pipeline->hvs_started ||
      !pipeline->pixelvalve_started || !pipeline->vec_enabled)
    {
      return -EBUSY;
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

int raspi4b_vec_pipeline_disarm_vsync(
  struct raspi4b_vec_pipeline_s *pipeline)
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

uint32_t raspi4b_vec_pipeline_take_vsync(
  struct raspi4b_vec_pipeline_s *pipeline, uint32_t mask)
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

int raspi4b_vec_pipeline_stop(struct raspi4b_vec_pipeline_s *pipeline)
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
  if (!pipeline_started(pipeline))
    {
      return -EINVAL;
    }

  if (pipeline->vsync_armed)
    {
      ret = raspi4b_vec_pipeline_disarm_vsync(pipeline);
      if (ret < 0)
        {
          return ret;
        }
    }

  if (pipeline->vec_enabled)
    {
      ret = raspi4b_vec_disable(&pipeline->vec);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->vec_enabled = false;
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
  if (pipeline->vec_prepared)
    {
      ret = raspi4b_vec_release(&pipeline->vec);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->vec_prepared = false;
    }
  pipeline->fault = false;
  pipeline->last_error = 0;
  return 0;
}

int raspi4b_vec_pipeline_recover_close(
  struct raspi4b_vec_pipeline_s *pipeline)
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
      return pipeline_started(pipeline) ?
             raspi4b_vec_pipeline_stop(pipeline) : 0;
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
  if (pipeline->vec_enabled || pipeline->vec.controller.active ||
      pipeline->vec.controller.fault)
    {
      ret = raspi4b_vec_recover_output(&pipeline->vec);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->vec_enabled = false;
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
  if (pipeline->vec_prepared || pipeline->vec.fault ||
      pipeline->vec.prepared || pipeline->vec.power_initialized ||
      pipeline->vec.clock_initialized || pipeline->vec.clock_acquired)
    {
      ret = raspi4b_vec_recover_close(&pipeline->vec);
      if (ret < 0)
        {
          return pipeline_fault(pipeline, ret);
        }
      pipeline->vec_prepared = false;
    }
  memset(pipeline, 0, sizeof(*pipeline));
  return 0;
}

int raspi4b_vec_pipeline_close(struct raspi4b_vec_pipeline_s *pipeline)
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
  if (pipeline_started(pipeline))
    {
      ret = raspi4b_vec_pipeline_stop(pipeline);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = raspi4b_vec_close(&pipeline->vec);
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
