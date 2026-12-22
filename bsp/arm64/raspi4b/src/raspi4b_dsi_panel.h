/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_panel.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_dsi_panel.h"
#include "raspi4b_dsi.h"
#include "raspi4b_dsi_irq.h"

struct raspi4b_dsi_panel_sideband_s
{
  int (*reset)(void *context, bool asserted);
  int (*supply)(void *context, bool on);
  int (*backlight)(void *context, bool on);
  void *context;
};

struct raspi4b_dsi_panel_s
{
  struct raspi4b_dsi_panel_s *identity;
  struct bcm2711_dsi_panel_s panel;
  struct raspi4b_dsi_s *dsi;
  struct raspi4b_dsi_irq_s *irq;
  struct raspi4b_dsi_panel_sideband_s sideband;
  int last_error;
  bool irq_touched;
  bool panel_touched;
  bool video_touched;
  bool fault;
  bool ready;
};

/* Bind a ready DSI session, its initialized IRQ binding and caller-owned
 * sideband callbacks. No MMIO, panel command or GIC operation occurs here. */
int raspi4b_dsi_panel_bind(
  struct raspi4b_dsi_panel_s *binding, struct raspi4b_dsi_s *dsi,
  struct raspi4b_dsi_irq_s *irq,
  const struct bcm2711_dsi_panel_config_s *config,
  const struct raspi4b_dsi_panel_sideband_s *sideband);

/* Start video first, then supply/reset/init/backlight, then optionally arm the
 * exclusive DSI IRQ. A failure retains the completed stages for recover_close. */
int raspi4b_dsi_panel_start(
  struct raspi4b_dsi_panel_s *binding,
  const struct raspi4b_dsi_clock_limits_s *limits, bool enable_irq);

/* Healthy stop disarms IRQ, sends panel off commands and turns off sideband,
 * then stops DSI video and releases clocks/power. */
int raspi4b_dsi_panel_stop(struct raspi4b_dsi_panel_s *binding);
int raspi4b_dsi_panel_close(struct raspi4b_dsi_panel_s *binding);

/* Forward-only recovery disarms IRQ first, then removes panel sideband
 * without replaying DCS commands, and finally stops DSI/releases clocks/power. */
int raspi4b_dsi_panel_recover_close(
  struct raspi4b_dsi_panel_s *binding);
