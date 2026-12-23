/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_vec.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/firmware_clock.h"
#include "drivers/gpu/bcm2711_vec.h"
#include "drivers/power/raspi_firmware_power.h"
#include "drivers/power/raspi_firmware_power_session.h"

#include "raspi4b_vec_resources.h"

struct raspi4b_vec_s
{
  struct raspi4b_vec_s *identity;
  struct bcm2711_vec_s controller;
  struct firmware_clock_session_s clock_session;
  struct firmware_clock_s firmware_clock;
  struct raspi_firmware_power_s *power;
  struct raspi_firmware_power_session_s power_session;
  uintptr_t base;
  size_t size;
  unsigned int irq;
  uint32_t clock_id;
  uint32_t clock_minimum_hz;
  uint32_t clock_maximum_hz;
  uint32_t clock_target_hz;
  uint32_t clock_original_hz;
  unsigned int power_domain;
  int last_error;
  bool ready;
  bool power_initialized;
  bool clock_initialized;
  bool clock_acquired;
  bool clock_state_known;
  bool clock_touched;
  bool clock_original_enabled;
  bool clock_enabled;
  bool fault;
};

/* Bind one active validated VEC resource to the VEC core, firmware clock rate
 * session and explicit PM power provider. Binding performs no hardware access. */
int raspi4b_vec_bind(struct raspi4b_vec_s *session,
                     const struct raspi4b_vec_resources_s *resources,
                     const struct firmware_clock_s *firmware_clock,
                     struct raspi_firmware_power_s *power);

/* Parse the current DTB and require an active VEC node before copying the
 * validated firmware clock and PM providers. No hardware access occurs. */
int raspi4b_vec_initialize(struct raspi4b_vec_s *session);

/* Validate timing, snapshot power and clock state, acquire exclusive ownership
 * of clocks, power domain 7, program the VEC at 108 MHz and enable output last.
 * Any failure after timing validation latches FAULT and retains ownership for
 * recover_close. */
int raspi4b_vec_start(struct raspi4b_vec_s *session,
                      enum bcm2711_vec_mode_e mode,
                      const struct bcm2711_vec_timing_s *timing);

/* Healthy stop restores VEC registers, the original clock rate/state and the
 * original power state in that order. */
int raspi4b_vec_stop(struct raspi4b_vec_s *session);

/* Forward-only recovery quiesces and restores VEC, clock and power. It never
 * replays composite output enablement. */
int raspi4b_vec_recover_close(struct raspi4b_vec_s *session);

/* Close a healthy session, stopping an active output first. */
int raspi4b_vec_close(struct raspi4b_vec_s *session);
