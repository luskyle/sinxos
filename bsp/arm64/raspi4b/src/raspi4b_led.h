/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_led.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"

#define RASPI4B_LED_ACT 0u
#define RASPI4B_LED_PWR 1u
#define RASPI4B_LED_COUNT 2u

struct raspi4b_leds_s
{
  bool active;
  bool original[RASPI4B_LED_COUNT];
};

/* Read one logical ACT/PWR LED state after firmware discovery. */
int raspi4b_led_get(unsigned int led, bool *on);

/* Open one explicit, zero-initialized session for the on-board LEDs.  Both
 * LEDs must already be configured as GPIO outputs; this never changes mux,
 * direction or firmware polarity.  It snapshots original logical states and
 * rejects a second session or rediscovery while active.  Task context only;
 * the BSP owner must serialize every call for this session.
 */
int raspi4b_leds_open(struct raspi4b_leds_s *session);

/* Set one LED and verify readback.  A failed or mismatched write keeps the
 * session active so close can restore both original states. */
int raspi4b_leds_set(struct raspi4b_leds_s *session, unsigned int led,
                     bool on);

/* Attempt to restore both original states.  Both writes run even if one
 * fails; any failure keeps the session active and retryable. */
int raspi4b_leds_close(struct raspi4b_leds_s *session);
