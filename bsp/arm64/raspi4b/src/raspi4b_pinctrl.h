/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pinctrl.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/pinctrl/bcm2711_pinctrl.h"
#include "raspi4b_gpio_window.h"

#define RASPI4B_PIN_FIRST 2u
#define RASPI4B_PIN_LAST 27u
#define RASPI4B_PIN_COUNT (RASPI4B_PIN_LAST - RASPI4B_PIN_FIRST + 1)

struct raspi4b_pinctrl_snapshot_s
{
  struct raspi4b_gpio_window_s window;
  struct bcm2711_pin_state_s pins[RASPI4B_PIN_COUNT];
  unsigned int count;
};

/* Read-only board adapter: explicitly validates/prepares the GPIO window,
 * preserves original DTB provenance in snapshots, binds it once and
 * rejects all writes. This is not permission to claim or drive header pins.
 */
int raspi4b_pinctrl_initialize(void);
int raspi4b_pinctrl_read(unsigned int pin, struct bcm2711_pin_state_s *state);
int raspi4b_pinctrl_snapshot(struct raspi4b_pinctrl_snapshot_s *snapshot);

/* Explicitly promote the resident read-only adapter to controlled writes.
 * The adapter must have been prepared through the validated GPIO window
 * (including the explicit 0xb4 -> 0xf4 BCM2711 pull policy), have no active
 * lease, and no GPIO claims/reservations. The operation is one-way for this
 * object lifetime and idempotent after success. Only FSEL, SET/CLR and
 * PUP_PDN registers within the original validated GPIO mapping are writable;
 * callers must still acquire an explicit pin lease before changing a pin.
 */
int raspi4b_pinctrl_enable_writes(void);
/* Return the unique bound provider only after successful initialization.
 * A pointer alone grants no writes; enable_writes above is still required.
 * The BSP must uninitialize it only after all leases and callbacks finish.
 */
int raspi4b_pinctrl_controller(struct bcm2711_pinctrl_s **controller);
