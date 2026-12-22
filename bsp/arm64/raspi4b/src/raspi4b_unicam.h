/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_unicam.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/clock/firmware_clock.h"
#include "drivers/media/bcm2835_unicam_device.h"
#include "drivers/power/raspi_firmware_power.h"
#include "drivers/power/raspi_firmware_power_session.h"
#include "raspi4b_csi_dsi_resources.h"
#include "raspi4b_unicam_native.h"

struct raspi4b_unicam_s
{
  struct raspi4b_unicam_s *identity;
  struct bcm2835_unicam_device_s device;
  struct raspi4b_unicam_native_s native;
  struct raspi_firmware_power_s *power;
  struct firmware_clock_s firmware_clock;
  struct bcm2711_cprman_s *cprman;
  struct raspi_firmware_power_session_s power_session;
  struct firmware_clock_state_session_s vpu_session;
  uint32_t csi_clock_hz;
  uint32_t vpu_clock_hz;
  uint32_t csi_clock_id;
  uint8_t power_domain;
  unsigned int csi_index;
  unsigned int irq;
  bool power_initialized;
  bool vpu_initialized;
  bool vpu_acquired;
  bool csi_clock_acquired;
  bool ready;
};

/* Discover the current runtime DTB and bind one explicitly selected active
 * CSI0/CSI1 controller to the board firmware power/VPU clock, CPRMAN CAM clock,
 * direct MMIO and cache callbacks. Initialization performs no hardware access. */
int raspi4b_unicam_initialize(struct raspi4b_unicam_s *session,
                              unsigned int csi_index);

/* Dependency-injected binding used by board composition and host models. */
int raspi4b_unicam_bind(
  struct raspi4b_unicam_s *session,
  const struct raspi4b_csi_dsi_resources_s *resources, unsigned int csi_index,
  struct raspi_firmware_power_s *power,
  const struct firmware_clock_s *firmware_clock,
  struct bcm2711_cprman_s *cprman);

/* Explicit hardware transaction. start claims the VPU-clock owner, powers
 * domain12/13, enables VPU clock4, requires a measured rate of at least
 * 250 MHz under the caller's continuous-clock contract, acquires CAM0/1 from
 * the oscillator at no more than 100 MHz, then starts bounded Unicam receive.
 * The caller must stream a configured sensor and manage its pins/regulator. */
int raspi4b_unicam_start(struct raspi4b_unicam_s *session,
                         const struct bcm2835_unicam_capture_config_s *config);
int raspi4b_unicam_wait(struct raspi4b_unicam_s *session,
                        unsigned int poll_limit,
                        struct bcm2835_unicam_frame_s *frame);
int raspi4b_unicam_complete(struct raspi4b_unicam_s *session,
                            struct bcm2835_unicam_frame_s *frame);
int raspi4b_unicam_stop(struct raspi4b_unicam_s *session);
int raspi4b_unicam_close(struct raspi4b_unicam_s *session);
int raspi4b_unicam_recover_close(struct raspi4b_unicam_s *session);
