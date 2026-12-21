/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_firmware_internal.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/leds/gpio_led.h"
#include "raspi4b_led.h"

/* BSP-private bridge between the firmware discovery object and the explicit
 * LED control module.  These functions do not change pin state themselves.
 */
int raspi4b_firmware_led_entry(unsigned int led, struct gpio_led_s *entry);
int raspi4b_firmware_led_check_writable(const struct gpio_led_s *entry);
int raspi4b_firmware_leds_claim(void);
void raspi4b_firmware_leds_release(void);
