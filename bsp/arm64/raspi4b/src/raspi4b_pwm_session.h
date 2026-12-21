/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_session.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_pwm_device.h"

struct raspi4b_pwm_session_s
{
  struct raspi4b_pwm_session_s *identity;
  struct raspi4b_pwm_device_s device;
  struct bcm2711_pwm_config_s config; /* Last accepted full configuration. */
  unsigned int instance;
  uint32_t max_clock_hz;
  int last_error;
  bool ready;
  bool configured;
  bool fault;
};

struct raspi4b_pwm_session_status_s
{
  struct bcm2711_pwm_config_s config;
  uint32_t max_clock_hz;
  uint32_t parent_hz;
  unsigned int instance;
  int last_error;
  bool open;
  bool ready;
  bool configured;
  bool fault;
};

/* Claim the board's one explicit PWM control session.  Initialization uses the
 * composed Pi 4B board provider, snapshots the original pins/PWM registers and
 * acquires the fixed CPRMAN PWM clock.  Both channels are initially disabled
 * in the software model.  No output edge occurs until session_apply succeeds.
 * A second session is rejected before touching hardware.  If initialization
 * retains board resources after a failed cleanup, the session remains claimed
 * with fault set so recover_close can be used after repairing the cause.
 */
int raspi4b_pwm_session_open(struct raspi4b_pwm_session_s *session,
                             unsigned int instance,
                             uint32_t max_clock_hz);

/* Update one channel while retaining the last accepted configuration of the
 * other channel, then program both channels through the composed device.
 * channel is 0 or 1, range is 2..UINT32_MAX and duty is 0..range.  Invalid
 * arguments make no hardware access.  A completed failure restores the
 * original quiescent hardware state when possible and marks configured false;
 * an uncertain/faulting result retains the session for explicit recovery.
 */
int raspi4b_pwm_session_apply(struct raspi4b_pwm_session_s *session,
                              unsigned int channel, uint32_t range,
                              uint32_t duty, bool inverted, bool idle_high,
                              bool enabled);

/* Stop both outputs, restore the original PWM snapshot and keep the session,
 * pins and clock lease open for another apply.  A failure retains the session
 * with fault set for explicit recover_close.
 */
int raspi4b_pwm_session_restore(struct raspi4b_pwm_session_s *session);

/* Normal close: reject a fault-retained session, otherwise restore PWM, pins
 * and the CPRMAN clock in the composed device's safe order.  Failure retains
 * the session for recovery.
 */
int raspi4b_pwm_session_close(struct raspi4b_pwm_session_s *session);

/* Explicit recovery-close, only after fault repair and ownership recheck.
 * Restores and releases resources without replaying the last PWM request.
 */
int raspi4b_pwm_session_recover_close(struct raspi4b_pwm_session_s *session);

/* Return a software snapshot without hardware access.  Output changes only on
 * success and the configured values describe the last accepted request.  When
 * fault is set those values must not be treated as current hardware state.
 */
int raspi4b_pwm_session_status(
  const struct raspi4b_pwm_session_s *session,
  struct raspi4b_pwm_session_status_s *status);
