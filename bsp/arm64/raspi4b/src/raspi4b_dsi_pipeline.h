/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_pipeline.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_dsi_display.h"
#include "raspi4b_hvs.h"
#include "raspi4b_pixelvalve.h"
#include "raspi4b_pixelvalve_irq.h"
#include "drivers/video/bcm2835_framebuffer_surface.h"

struct raspi4b_dsi_pipeline_config_s
{
  unsigned int dsi_index;
  uint32_t hvs_channel;
  uint32_t dlist_dword;
  bool double_clock;
  const char *panel_compatible;
  enum bcm2711_dsi_format_e dsi_format;
  const struct bcm2711_dsi_panel_config_s *panel_config;
  const struct raspi4b_dsi_panel_gpio_config_s *gpio_config;
  uint32_t backlight_max_clock_hz;
};

struct raspi4b_dsi_pipeline_s
{
  struct raspi4b_dsi_pipeline_s *identity;
  struct raspi4b_hvs_s hvs;
  struct raspi4b_pixelvalve_s pixelvalve;
  struct raspi4b_dsi_display_s display;
  struct bcm2711_pixelvalve_events_s vsync_events;
  struct raspi4b_pixelvalve_irq_s vsync_irq;
  int last_error;
  bool ready;
  bool fault;
  bool hvs_started;
  bool pixelvalve_started;
  bool display_started;
  bool vsync_armed;
};

/* Bind HVS5, DSI PV0/PV1, and the existing DSI/panel/backlight lifecycle.
 * DSI0 forces HVS output0/channel0; DSI1 uses output3 and the caller's 0..2
 * channel. Initialization performs no MMIO, clock, power or panel action. */
int raspi4b_dsi_pipeline_initialize(
  struct raspi4b_dsi_pipeline_s *pipeline,
  const struct raspi4b_dsi_pipeline_config_s *config);

/* Start HVS, then DSI/panel, extinguish the just-enabled backlight, start
 * PixelValve timing and finally re-enable the backlight. Framebuffer size must
 * equal the PixelValve active timing. The caller supplies DSI clock limits
 * consistent with the chosen timing/panel; no implicit pixel-clock conversion
 * is performed. Failures retain every reached stage for recovery. */
int raspi4b_dsi_pipeline_start(
  struct raspi4b_dsi_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  const struct bcm2711_pixelvalve_timing_s *timing,
  const struct raspi4b_dsi_clock_limits_s *limits, bool enable_irq);

/* Adapt a mapped firmware framebuffer surface to pipeline_start. Only BGR
 * byte order is currently representable by the HVS core: ignored alpha maps
 * to XRGB8888 and enabled alpha to ARGB8888; RGB order and reversed alpha are
 * rejected. The complete surface is flushed before any display access. The
 * pipeline does not own or later release the surface allocation. */
int raspi4b_dsi_pipeline_start_surface(
  struct raspi4b_dsi_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  const struct bcm2711_pixelvalve_timing_s *timing,
  const struct raspi4b_dsi_clock_limits_s *limits, bool enable_irq);

/* After a fully active pipeline, own VFP_START and enable the VSync GIC line.
 * DSI1 shares IRQ142 with PV4, so confirm_shared_quiet must be true only after
 * the caller independently proved PV4 INTEN/pending are clear. DSI0 ignores
 * that confirmation. Stop/recovery always disarm VSync before PixelValve. */
int raspi4b_dsi_pipeline_arm_vsync(
  struct raspi4b_dsi_pipeline_s *pipeline, bool confirm_shared_quiet);
int raspi4b_dsi_pipeline_disarm_vsync(
  struct raspi4b_dsi_pipeline_s *pipeline);

/* Return and clear pending VSync events. An ISR-detected router fault is
 * propagated into the pipeline on this deferred service path. */
uint32_t raspi4b_dsi_pipeline_take_vsync(
  struct raspi4b_dsi_pipeline_s *pipeline, uint32_t mask);

/* Healthy stop turns the backlight off, stops PixelValve with its 20 ms
 * settle, stops HVS and finally stops DSI/panel. Completed stages are not
 * replayed after a later failure. */
int raspi4b_dsi_pipeline_stop(struct raspi4b_dsi_pipeline_s *pipeline);

/* Forward-only final cleanup in the same safety order. A successful recovery
 * clears the pipeline binding; failures retain every unfinished stage. */
int raspi4b_dsi_pipeline_recover_close(
  struct raspi4b_dsi_pipeline_s *pipeline);
int raspi4b_dsi_pipeline_close(struct raspi4b_dsi_pipeline_s *pipeline);
