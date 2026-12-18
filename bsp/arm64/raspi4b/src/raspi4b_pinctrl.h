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
