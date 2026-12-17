/****************************************************************************
 * tests/firmware/test_firmware_gpio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/gpio/bcm2835_firmware_gpio.h"
#include "drivers/mailbox/bcm2835_mailbox.h"

static uint32_t request_tag;
static uint32_t request_words;
static uint32_t request_value[8];
static uint32_t response_value[8];
static unsigned int response_words;
static int property_ret;
static int calls;

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words_out)
{
  assert(base == 0xfe00b880u);
  assert(bus_address == 0xc0100000u);
  assert(value_words <= 8);
  request_tag = tag;
  request_words = value_words;
  memcpy(request_value, value, value_words * sizeof(uint32_t));
  calls++;
  if (property_ret < 0)
    {
      return property_ret;
    }

  memcpy(value, response_value, value_words * sizeof(uint32_t));
  *response_words_out = response_words;
  return 0;
}

int main(void)
{
  struct bcm2835_firmware_gpio_config_s config;
  struct bcm2835_firmware_gpio_s gpio;
  bool state = false;

  assert(bcm2835_firmware_gpio_initialize(&gpio, 0, 0xc0100000u) == -EINVAL);
  assert(bcm2835_firmware_gpio_initialize(&gpio, 0xfe00b881u,
                                          0xc0100000u) == -EINVAL);
  assert(bcm2835_firmware_gpio_initialize(&gpio, 0xfe00b880u, 0) == -EINVAL);
  assert(bcm2835_firmware_gpio_initialize(NULL, 0xfe00b880u,
                                          0xc0100000u) == -EINVAL);
  assert(bcm2835_firmware_gpio_initialize(&gpio, 0xfe00b880u,
                                          0xc0100000u) == 0);
  assert(bcm2835_firmware_gpio_get_state(NULL, 0, &state) == -EINVAL);
  assert(bcm2835_firmware_gpio_get_state(&gpio, 8, &state) == -EINVAL);
  assert(bcm2835_firmware_gpio_get_state(&gpio, 0, NULL) == -EINVAL);

  property_ret = 0;
  response_words = 2;
  response_value[0] = 0;
  response_value[1] = 1;
  assert(bcm2835_firmware_gpio_get_state(&gpio, 3, &state) == 0 && state);
  assert(request_tag == 0x00030041u && request_words == 2);
  assert(request_value[0] == 131u && request_value[1] == 0);

  response_value[1] = 0;
  assert(bcm2835_firmware_gpio_get_state(&gpio, 0, &state) == 0 && !state);
  state = true;
  response_words = 1;
  assert(bcm2835_firmware_gpio_get_state(&gpio, 0, &state) == -EIO && state);
  response_words = 2;
  response_value[0] = 1;
  assert(bcm2835_firmware_gpio_get_state(&gpio, 0, &state) == -EIO && state);
  response_value[0] = 0;
  response_value[1] = 2;
  assert(bcm2835_firmware_gpio_get_state(&gpio, 0, &state) == -EIO && state);
  property_ret = -ETIMEDOUT;
  assert(bcm2835_firmware_gpio_get_state(&gpio, 0, &state) == -ETIMEDOUT &&
         state);

  property_ret = 0;
  response_words = 5;
  response_value[0] = 0;
  response_value[1] = 1;
  response_value[2] = 0;
  response_value[3] = 1;
  response_value[4] = 0;
  assert(bcm2835_firmware_gpio_get_config(&gpio, 6, &config) == 0);
  assert(request_tag == 0x00030043u && request_words == 5);
  assert(request_value[0] == 134u);
  assert(config.direction == 1 && config.polarity == 0 &&
         config.termination_enabled && !config.termination_pull_up);
  response_words = 4;
  assert(bcm2835_firmware_gpio_get_config(&gpio, 6, &config) == -EIO);
  response_words = 5;
  response_value[1] = 2;
  assert(bcm2835_firmware_gpio_get_config(&gpio, 6, &config) == -EIO);
  assert(bcm2835_firmware_gpio_get_config(&gpio, 6, NULL) == -EINVAL);

  property_ret = 0;
  response_words = 0;
  assert(bcm2835_firmware_gpio_set_state(&gpio, 2, true) == 0);
  assert(request_tag == 0x00038041u && request_words == 2);
  assert(request_value[0] == 130u && request_value[1] == 1);
  response_words = 2;
  response_value[0] = 0;
  response_value[1] = 1;
  assert(bcm2835_firmware_gpio_set_state(&gpio, 2, false) == 0);
  assert(request_value[1] == 0);
  response_value[0] = 1;
  assert(bcm2835_firmware_gpio_set_state(&gpio, 2, false) == -EIO);
  response_words = 3;
  response_value[0] = 0;
  assert(bcm2835_firmware_gpio_set_state(&gpio, 2, false) == -EIO);

  config.direction = 1;
  config.polarity = 1;
  config.termination_enabled = false;
  config.termination_pull_up = true;
  response_words = 0;
  assert(bcm2835_firmware_gpio_set_config(&gpio, 1, &config, true) == 0);
  assert(request_tag == 0x00038043u && request_words == 6);
  assert(request_value[0] == 129u && request_value[1] == 1 &&
         request_value[2] == 1 && request_value[3] == 0 &&
         request_value[4] == 1 && request_value[5] == 1);
  response_words = 6;
  response_value[0] = 0;
  assert(bcm2835_firmware_gpio_set_config(&gpio, 1, &config, true) == 0);
  response_value[0] = 1;
  assert(bcm2835_firmware_gpio_set_config(&gpio, 1, &config, true) == -EIO);
  config.direction = 2;
  assert(bcm2835_firmware_gpio_set_config(&gpio, 1, &config, true) == -EINVAL);
  assert(bcm2835_firmware_gpio_set_config(&gpio, 1, NULL, true) == -EINVAL);

  assert(calls > 0);
  puts("Firmware GPIO driver tests passed.");
  return 0;
}
