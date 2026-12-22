/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/power/raspi_firmware_power.h"
#include "drivers/power/raspi_firmware_power_session.h"
#include "raspi4b_csi_dsi_resources.h"
#include "raspi4b_dsi_native.h"

struct raspi4b_dsi_clock_limits_s
{
  uint32_t phy_minimum_hz;
  uint32_t phy_maximum_hz;
  uint32_t escape_minimum_hz;
  uint32_t escape_maximum_hz;
};

struct raspi4b_dsi_s
{
  struct raspi4b_dsi_s *identity;
  struct raspi4b_dsi_native_s native;
  struct raspi_firmware_power_s *power;
  struct bcm2711_cprman_s *cprman;
  struct raspi_firmware_power_session_s power_session;
  struct bcm2711_cprman_dsi_clock_s dsi_clock;
  uint32_t phy_clock_hz;
  uint32_t escape_clock_hz;
  uint32_t pixel_clock_hz;
  uint32_t phy_clock_id;
  uint32_t escape_clock_id;
  uint32_t pixel_clock_id;
  uint8_t power_domain;
  unsigned int dsi_index;
  unsigned int irq;
  bool power_initialized;
  bool clock_initialized;
  bool clocks_acquired;
  bool video_enabled;
  bool fault;
  bool ready;
};

/* Bind one active DSI0/DSI1 resource without touching hardware. format selects
 * the exact generic-controller divider; the resource supplies variant, lane
 * count and clock-continuity policy. */
int raspi4b_dsi_bind(
  struct raspi4b_dsi_s *session,
  const struct raspi4b_csi_dsi_resources_s *resources,
  unsigned int dsi_index, enum bcm2711_dsi_format_e format,
  struct raspi_firmware_power_s *power,
  struct bcm2711_cprman_s *cprman);

/* Discover the current runtime DTB and bind one explicitly selected active
 * DSI0/DSI1 controller to the board PM/CPRMAN providers. Initialization
 * performs no hardware access. */
int raspi4b_dsi_initialize(struct raspi4b_dsi_s *session,
                           unsigned int dsi_index,
                           enum bcm2711_dsi_format_e format);

/* Explicit transaction: snapshot and enable the DSI power domain, acquire the
 * PLLD-DSI, escape and pixel clocks, identify the controller and optionally
 * enable its video port using the measured PHY clock. An unsuccessful call
 * latches FAULT and retains any acquired ownership for recover_close. */
int raspi4b_dsi_start(struct raspi4b_dsi_s *session,
                      const struct raspi4b_dsi_clock_limits_s *limits,
                      bool enable_video);

/* Delegate one MIPI DCS transaction while video is enabled. A controller
 * fault is propagated to the board session; the underlying allocator's
 * persistent FAULT remains the authority for recovery. */
int raspi4b_dsi_dcs_write(struct raspi4b_dsi_s *session, uint8_t channel,
                          bool low_power, uint8_t command,
                          const uint8_t *parameters, size_t length);
int raspi4b_dsi_dcs_read(struct raspi4b_dsi_s *session, uint8_t channel,
                         bool low_power, uint8_t command, uint8_t *data,
                         size_t length);

/* Healthy stop disables an active video port, restores the three CPRMAN
 * clocks and finally restores the original power-domain state. The session
 * remains bound and can start again after success. */
int raspi4b_dsi_stop(struct raspi4b_dsi_s *session);

/* Healthy close stops any active transaction and releases the generic
 * controller. */
int raspi4b_dsi_close(struct raspi4b_dsi_s *session);

/* Forward-only recovery after a fault or interrupted stop. It never replays a
 * power-on or clock-acquire request; after verified cleanup the session is
 * cleared and may be bound again. */
int raspi4b_dsi_recover_close(struct raspi4b_dsi_s *session);
