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
  enum bcm2711_vec_mode_e mode;
  struct bcm2711_vec_timing_s timing;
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
  bool prepared;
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

/* Acquire power/clock ownership and prepare 108 MHz without enabling the VEC
 * encoder or DAC. This permits a composed output path to start HVS and
 * PixelValve timing before the final encoder enable. */
int raspi4b_vec_prepare(struct raspi4b_vec_s *session,
                        enum bcm2711_vec_mode_e mode,
                        const struct bcm2711_vec_timing_s *timing);

/* Enable the already prepared VEC encoder and DAC. */
int raspi4b_vec_enable(struct raspi4b_vec_s *session);

/* Healthy output-only stop restores VEC state while retaining prepared clock
 * and power ownership for a later enable or explicit release. */
int raspi4b_vec_disable(struct raspi4b_vec_s *session);

/* Release prepared clock and power after output is inactive. */
int raspi4b_vec_release(struct raspi4b_vec_s *session);

/* Healthy stop restores VEC registers, the original clock rate/state and the
 * original power state in that order. */
int raspi4b_vec_stop(struct raspi4b_vec_s *session);

/* Forward-only recovery quiesces and restores VEC, clock and power. It never
 * replays composite output enablement. */
int raspi4b_vec_recover_close(struct raspi4b_vec_s *session);

/* Forward-only VEC-only recovery used by composed pipelines before they
 * quiesce timing and data sources. Clock/power ownership remains retained. */
int raspi4b_vec_recover_output(struct raspi4b_vec_s *session);

/* Close a healthy session, stopping an active output first. */
int raspi4b_vec_close(struct raspi4b_vec_s *session);
