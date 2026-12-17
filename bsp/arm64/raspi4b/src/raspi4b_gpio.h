/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"

/* Initialize once before use. BCM numbers 2 through 27 are accessible on
 * the 40-pin header. Callers must ensure pins are electrically safe and not
 * owned by another device; an input GPIO is not necessarily safe to drive.
 */

int raspi4b_gpio_initialize(void);
int raspi4b_gpio_function(unsigned int pin, unsigned int *function);
int raspi4b_gpio_read(unsigned int pin, bool *value);
int raspi4b_gpio_read_line(unsigned int pin, bool *value);
int raspi4b_gpio_input(unsigned int pin);
int raspi4b_gpio_output(unsigned int pin, bool value);
int raspi4b_gpio_write(unsigned int pin, bool value);
