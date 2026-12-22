/****************************************************************************
 * drivers/gpu/bcm2711_dsi_panel.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_dsi.h"

#define BCM2711_DSI_PANEL_MAX_COMMANDS 128u
#define BCM2711_DSI_PANEL_MAX_COMMAND_DELAY_US 1000000u
#define BCM2711_DSI_PANEL_MAX_TOTAL_DELAY_US 10000000u

/* A caller-owned MIPI DCS command. No panel command values are selected by
 * this layer; the board panel description supplies the ordered table and its
 * parameter storage. */
struct bcm2711_dsi_panel_command_s
{
  uint8_t command;
  const uint8_t *parameters;
  size_t length;
  uint32_t delay_after_us;
};

struct bcm2711_dsi_panel_config_s
{
  uint8_t channel;
  bool low_power;
  unsigned int reset_assert_us;
  unsigned int reset_release_us;
  unsigned int supply_settle_us;
  const struct bcm2711_dsi_panel_command_s *init;
  size_t init_count;
  const struct bcm2711_dsi_panel_command_s *off;
  size_t off_count;
};

/* dcs_write and delay_us are mandatory. Sideband callbacks are optional but
 * a non-NULL callback may return an error; the panel retains FAULT because a
 * failed edge can already have reached the pins. The caller owns and
 * serializes whatever reset, supply and backlight hardware those callbacks
 * drive. */
struct bcm2711_dsi_panel_ops_s
{
  int (*dcs_write)(void *context, uint8_t channel, bool low_power,
                   uint8_t command, const uint8_t *parameters,
                   size_t length);
  int (*reset)(void *context, bool asserted);
  int (*supply)(void *context, bool on);
  int (*backlight)(void *context, bool on);
  int (*delay_us)(void *context, unsigned int microseconds);
  void *context;
};

struct bcm2711_dsi_panel_s
{
  struct bcm2711_dsi_panel_s *identity;
  struct bcm2711_dsi_panel_ops_s ops;
  struct bcm2711_dsi_panel_config_s config;
  int last_error;
  bool supply_touched;
  bool reset_touched;
  bool backlight_touched;
  bool started;
  bool fault;
  bool ready;
};

/* Validate the injected operations and caller-owned sequences without
 * hardware access. Command, parameter and delay storage must remain valid
 * for the lifetime of the session. */
int bcm2711_dsi_panel_initialize(
  struct bcm2711_dsi_panel_s *panel,
  const struct bcm2711_dsi_panel_ops_s *ops,
  const struct bcm2711_dsi_panel_config_s *config);

/* Enable optional supply, pulse reset, execute the init sequence, then enable
 * the optional backlight. A failure latches FAULT and records which sideband
 * stages may have been touched for recover_close. */
int bcm2711_dsi_panel_start(struct bcm2711_dsi_panel_s *panel);

/* Healthy teardown turns off the backlight, sends the explicit off sequence,
 * asserts reset and removes supply in that order. The DSI video link must stay
 * active until this call and any fallback command transfer have completed.
 * The object remains initialized and may start again. */
int bcm2711_dsi_panel_stop(struct bcm2711_dsi_panel_s *panel);

/* Healthy close requires an already stopped session. */
int bcm2711_dsi_panel_close(struct bcm2711_dsi_panel_s *panel);

/* Forward-only cleanup after a failed start or stop: turn off any possibly
 * enabled backlight, assert reset, remove supply and clear the object. It
 * never retries off/init commands or re-enables power. */
int bcm2711_dsi_panel_recover_close(struct bcm2711_dsi_panel_s *panel);
