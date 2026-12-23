/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_vec_pipeline.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/video/bcm2835_framebuffer_surface.h"

#include "raspi4b_hvs.h"
#include "raspi4b_pixelvalve.h"
#include "raspi4b_pixelvalve_irq.h"
#include "raspi4b_vec.h"

struct raspi4b_vec_pipeline_config_s
{
  uint32_t hvs_channel;
  uint32_t dlist_dword;
};

struct raspi4b_vec_pipeline_s
{
  struct raspi4b_vec_pipeline_s *identity;
  struct raspi4b_hvs_s hvs;
  struct raspi4b_pixelvalve_s pixelvalve;
  struct raspi4b_vec_s vec;
  struct bcm2711_pixelvalve_events_s vsync_events;
  struct raspi4b_pixelvalve_irq_s vsync_irq;
  int last_error;
  bool ready;
  bool fault;
  bool hvs_started;
  bool vec_prepared;
  bool pixelvalve_started;
  bool vec_enabled;
  bool vsync_armed;
};

/* Bind HVS output1/channel1, PV3/VEC timing and the VEC runtime session.
 * Configuration and initialization perform no MMIO, clock or power access. */
int raspi4b_vec_pipeline_initialize(
  struct raspi4b_vec_pipeline_s *pipeline,
  const struct raspi4b_vec_pipeline_config_s *config);

/* Validate one framebuffer, VEC mode/timing and translated PV3 timing. Start
 * HVS, prepare the VEC power/clock without enabling its DAC, start PV3 timing,
 * then enable the VEC encoder and DAC last. */
int raspi4b_vec_pipeline_start(
  struct raspi4b_vec_pipeline_s *pipeline,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  enum bcm2711_vec_mode_e mode,
  const struct bcm2711_vec_timing_s *timing);

/* Adapt a mapped firmware framebuffer surface using the same BGR/alpha rules
 * as the DSI pipeline, flush its complete DMA range before hardware access,
 * and start the composite pipeline. Surface allocation remains caller-owned. */
int raspi4b_vec_pipeline_start_surface(
  struct raspi4b_vec_pipeline_s *pipeline,
  struct bcm2835_framebuffer_surface_s *surface,
  enum bcm2711_vec_mode_e mode,
  const struct bcm2711_vec_timing_s *timing);

/* After a fully active composite pipeline, own PV3 VFP_START and enable its
 * exclusive GIC IRQ138 line. Stop and recovery always disarm VSync before
 * disabling VEC or PV3. */
int raspi4b_vec_pipeline_arm_vsync(
  struct raspi4b_vec_pipeline_s *pipeline);
int raspi4b_vec_pipeline_disarm_vsync(
  struct raspi4b_vec_pipeline_s *pipeline);
uint32_t raspi4b_vec_pipeline_take_vsync(
  struct raspi4b_vec_pipeline_s *pipeline, uint32_t mask);

/* Healthy stop disables VEC, PV3 and HVS in that order, then releases VEC
 * clock/power ownership. */
int raspi4b_vec_pipeline_stop(struct raspi4b_vec_pipeline_s *pipeline);

/* Forward-only cleanup follows VEC output, PV3, HVS, then VEC clock/power. */
int raspi4b_vec_pipeline_recover_close(
  struct raspi4b_vec_pipeline_s *pipeline);
int raspi4b_vec_pipeline_close(struct raspi4b_vec_pipeline_s *pipeline);
