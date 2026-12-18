/****************************************************************************
 * drivers/gpio/bcm2711_gpio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

/* The board owns the mapping and pin allocation. The driver never changes
 * an alternate-function pin and preloads the latch before selecting output.
 */

struct bcm2711_pinctrl_s;

struct bcm2711_gpio_s
{
  volatile uint32_t *base;
  size_t size;
  /* One object per controller, shared with pinctrl. Changed only under the
   * common GPIO lock. Board sets reserved before admitting any clients.
   */
  uint64_t claimed;
  uint64_t reserved;
  struct bcm2711_pinctrl_s *pinctrl;
};

int bcm2711_gpio_function(struct bcm2711_gpio_s *gpio, unsigned int pin,
                          unsigned int *function);
int bcm2711_gpio_read(struct bcm2711_gpio_s *gpio, unsigned int pin,
                      bool *value);
int bcm2711_gpio_input(struct bcm2711_gpio_s *gpio, unsigned int pin);
int bcm2711_gpio_output(struct bcm2711_gpio_s *gpio, unsigned int pin,
                        bool value);
int bcm2711_gpio_write(struct bcm2711_gpio_s *gpio, unsigned int pin,
                       bool value);
