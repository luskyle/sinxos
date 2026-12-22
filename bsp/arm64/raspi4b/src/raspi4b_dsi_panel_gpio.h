/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_panel_gpio.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/pinctrl/bcm2711_pinctrl.h"
#include "raspi4b_dsi_panel.h"
#include "raspi4b_dsi_panel_resources.h"

struct raspi4b_dsi_panel_gpio_latch_s
{
  bool known;
  bool value;
};

struct raspi4b_dsi_panel_gpio_config_s
{
  struct raspi4b_dsi_panel_gpio_latch_s reset;
  struct raspi4b_dsi_panel_gpio_latch_s enable;
};

struct raspi4b_dsi_panel_gpio_s
{
  struct raspi4b_dsi_panel_gpio_s *identity;
  struct raspi4b_dsi_panel_resources_s resources;
  struct raspi4b_dsi_panel_gpio_config_s config;
  struct bcm2711_pinctrl_s *controller;
  struct bcm2711_pin_lease_s pins;
  int last_error;
  bool ready;
  bool active;
  bool fault;
};

/* Snapshot the validated DTB description and caller-asserted hidden output
 * latches without hardware access. At least one reset/enable pin is required
 * and only pins present in the resource description need a latch assertion. */
int raspi4b_dsi_panel_gpio_initialize(
  struct raspi4b_dsi_panel_gpio_s *binding,
  const struct raspi4b_dsi_panel_resources_s *resources,
  const struct raspi4b_dsi_panel_gpio_config_s *config);

/* Explicitly enable board pinctrl writes, verify and acquire every present
 * pin as one lease, then preload and select safe outputs: reset asserted and
 * supply enable off according to each DT polarity. Failure restores the
 * original mux/pull/latches or retains FAULT for recover_close. */
int raspi4b_dsi_panel_gpio_acquire(
  struct raspi4b_dsi_panel_gpio_s *binding);

int raspi4b_dsi_panel_gpio_set_reset(
  struct raspi4b_dsi_panel_gpio_s *binding, bool asserted);
int raspi4b_dsi_panel_gpio_set_enable(
  struct raspi4b_dsi_panel_gpio_s *binding, bool on);

/* Fill sideband callbacks for whichever reset/enable pins are present. The
 * backlight callback remains NULL because a backlight driver is not bound. */
int raspi4b_dsi_panel_gpio_sideband(
  struct raspi4b_dsi_panel_gpio_s *binding,
  struct raspi4b_dsi_panel_sideband_s *sideband);

/* Restore and release the complete pin lease in original order. Healthy
 * restore refuses FAULT; recover_close is the explicit retry path. */
int raspi4b_dsi_panel_gpio_restore(
  struct raspi4b_dsi_panel_gpio_s *binding);
int raspi4b_dsi_panel_gpio_close(struct raspi4b_dsi_panel_gpio_s *binding);
int raspi4b_dsi_panel_gpio_recover_close(
  struct raspi4b_dsi_panel_gpio_s *binding);
