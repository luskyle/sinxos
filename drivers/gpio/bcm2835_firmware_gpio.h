/****************************************************************************
 * drivers/gpio/bcm2835_firmware_gpio.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

/* The VideoCore expgpio bank exposes eight lines at firmware GPIO 128..135.
 * The board owns the mailbox controller and validates the shared buffer.
 */

#define BCM2835_FIRMWARE_GPIO_FIRST 128u
#define BCM2835_FIRMWARE_GPIO_COUNT 8u

struct bcm2835_firmware_gpio_s
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
};

struct bcm2835_firmware_gpio_config_s
{
  unsigned int direction;
  unsigned int polarity;
  bool termination_enabled;
  bool termination_pull_up;
};

int bcm2835_firmware_gpio_initialize(struct bcm2835_firmware_gpio_s *gpio,
                                     uintptr_t mailbox_base,
                                     uint32_t mailbox_bus_address);
int bcm2835_firmware_gpio_get_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool *state);
int bcm2835_firmware_gpio_get_config(
  struct bcm2835_firmware_gpio_s *gpio, unsigned int line,
  struct bcm2835_firmware_gpio_config_s *config);
int bcm2835_firmware_gpio_set_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool state);
int bcm2835_firmware_gpio_set_config(
  struct bcm2835_firmware_gpio_s *gpio, unsigned int line,
  const struct bcm2835_firmware_gpio_config_s *config, bool state);
