/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "raspi4b_gpio_window.h"

/* Initialize once before use. BCM numbers 2 through 27 are accessible on
 * the 40-pin header. Callers must ensure pins are electrically safe and not
 * owned by another device; an input GPIO is not necessarily safe to drive.
 */

int raspi4b_gpio_initialize(void);
int raspi4b_gpio_function(unsigned int pin, unsigned int *function);
int raspi4b_gpio_read(unsigned int pin, bool *value);
int raspi4b_gpio_read_line(unsigned int pin, bool *value);
/* Dedicated on-board lines only (for example the ACT LED on GPIO42).  These
 * do not grant general header-pin control: callers still need a board owner
 * and a known electrical purpose; write_line rejects claimed/reserved lines
 * and any line not already configured as GPIO output.
 */
int raspi4b_gpio_line_function(unsigned int pin, unsigned int *function);
int raspi4b_gpio_write_line(unsigned int pin, bool value);
int raspi4b_gpio_input(unsigned int pin);
int raspi4b_gpio_output(unsigned int pin, bool value);
int raspi4b_gpio_write(unsigned int pin, bool value);

/* BSP-private registration interface. Use one physical controller object for
 * GPIO and pinctrl; serialize registration before clients start.
 */
struct bcm2711_gpio_s;
struct bcm2711_gpio_s *raspi4b_gpio_controller(void);

/* Before registering pinctrl and before admitting any GPIO clients, validate
 * and publish the explicit GPIO register window. No MMIO or DTB mutation.
 * Reject active pinctrl/claims/reservations; retain original DTB provenance.
 * Repeated preparation requires the same validated mapping and policy.
 */
int raspi4b_gpio_pinctrl_prepare(struct raspi4b_gpio_window_s *window);
