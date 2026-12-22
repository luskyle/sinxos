/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_display.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_dsi.h"
#include "raspi4b_dsi_irq.h"
#include "raspi4b_dsi_panel.h"
#include "raspi4b_dsi_panel_backlight.h"
#include "raspi4b_dsi_panel_gpio.h"

struct raspi4b_dsi_display_s
{
  struct raspi4b_dsi_display_s *identity;
  struct raspi4b_dsi_s dsi;
  struct raspi4b_dsi_irq_s irq;
  struct raspi4b_dsi_panel_s panel;
  struct raspi4b_dsi_panel_gpio_s gpio;
  struct raspi4b_dsi_panel_backlight_s backlight;
  struct raspi4b_dsi_panel_resources_s resources;
  int last_error;
  bool panel_owned;
  bool gpio_owned;
  bool backlight_owned;
  bool fault;
  bool ready;
};

/* Discover the runtime DTB and bind one matching active panel/DSI graph plus
 * caller-supplied panel commands, latch assertions and validated providers.
 * No GPIO, MMIO, GIC, panel, clock or power operation occurs here. */
int raspi4b_dsi_display_initialize(
  struct raspi4b_dsi_display_s *display, const char *panel_compatible,
  enum bcm2711_dsi_format_e format,
  const struct bcm2711_dsi_panel_config_s *panel_config,
  const struct raspi4b_dsi_panel_gpio_config_s *gpio_config,
  uint32_t backlight_max_clock_hz);

/* Acquire the panel GPIO lease first, then run DSI video -> panel commands ->
 * optional IRQ. Failure retains each reached stage for recover_close. */
int raspi4b_dsi_display_start(
  struct raspi4b_dsi_display_s *display,
  const struct raspi4b_dsi_clock_limits_s *limits, bool enable_irq);

/* Healthy stop drains IRQ/panel/DSI through the lifecycle owner and restores
 * the pinctrl lease last. */
int raspi4b_dsi_display_stop(struct raspi4b_dsi_display_s *display);
int raspi4b_dsi_display_close(struct raspi4b_dsi_display_s *display);

/* Forward-only recovery completes panel/IRQ/DSI cleanup before restoring the
 * pin lease, and can resume at the remaining stage after a later failure. */
int raspi4b_dsi_display_recover_close(
  struct raspi4b_dsi_display_s *display);
