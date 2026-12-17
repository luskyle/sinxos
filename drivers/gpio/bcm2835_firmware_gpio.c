/****************************************************************************
 * drivers/gpio/bcm2835_firmware_gpio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Firmware expgpio mailbox protocol cross-checked against Linux v6.12
 * drivers/gpio/gpio-raspberrypi-exp.c (GPL-2.0+). This is an independent
 * Apache-2.0 implementation limited to the eight documented expgpio lines.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "bcm2835_firmware_gpio.h"

#define RPI_FIRMWARE_GET_GPIO_STATE  0x00030041u
#define RPI_FIRMWARE_SET_GPIO_STATE  0x00038041u
#define RPI_FIRMWARE_GET_GPIO_CONFIG 0x00030043u
#define RPI_FIRMWARE_SET_GPIO_CONFIG 0x00038043u

static int firmware_gpio_check(const struct bcm2835_firmware_gpio_s *gpio,
                               unsigned int line)
{
  if (gpio == NULL || gpio->mailbox_base == 0 ||
      gpio->mailbox_bus_address == 0 || line >= BCM2835_FIRMWARE_GPIO_COUNT)
    {
      return -EINVAL;
    }

  return 0;
}

static int firmware_gpio_set_response(const uint32_t *value,
                                      unsigned int response_words,
                                      unsigned int max_words)
{
  if (response_words > max_words)
    {
      return -EIO;
    }

  return response_words == 0 || value[0] == 0 ? 0 : -EIO;
}

int bcm2835_firmware_gpio_initialize(struct bcm2835_firmware_gpio_s *gpio,
                                     uintptr_t mailbox_base,
                                     uint32_t mailbox_bus_address)
{
  if (gpio == NULL || mailbox_base == 0 || (mailbox_base & 3u) != 0 ||
      mailbox_bus_address == 0 || (mailbox_bus_address & 15u) != 0)
    {
      return -EINVAL;
    }

  gpio->mailbox_base = mailbox_base;
  gpio->mailbox_bus_address = mailbox_bus_address;
  return 0;
}

int bcm2835_firmware_gpio_get_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool *state)
{
  uint32_t value[2];
  unsigned int response_words;
  int ret;

  if (state == NULL)
    {
      return -EINVAL;
    }

  ret = firmware_gpio_check(gpio, line);
  if (ret < 0)
    {
      return ret;
    }

  value[0] = BCM2835_FIRMWARE_GPIO_FIRST + line;
  value[1] = 0;
  ret = bcm2835_mailbox_property(gpio->mailbox_base,
                                 gpio->mailbox_bus_address,
                                 RPI_FIRMWARE_GET_GPIO_STATE,
                                 value, 2, &response_words);
  if (ret == 0)
    {
      if (response_words != 2 || value[0] != 0 || value[1] > 1u)
        {
          return -EIO;
        }

      *state = value[1] != 0;
    }

  return ret;
}

int bcm2835_firmware_gpio_get_config(
  struct bcm2835_firmware_gpio_s *gpio, unsigned int line,
  struct bcm2835_firmware_gpio_config_s *config)
{
  uint32_t value[5];
  unsigned int response_words;
  int ret;

  if (config == NULL)
    {
      return -EINVAL;
    }

  ret = firmware_gpio_check(gpio, line);
  if (ret < 0)
    {
      return ret;
    }

  value[0] = BCM2835_FIRMWARE_GPIO_FIRST + line;
  value[1] = 0;
  value[2] = 0;
  value[3] = 0;
  value[4] = 0;
  ret = bcm2835_mailbox_property(gpio->mailbox_base,
                                 gpio->mailbox_bus_address,
                                 RPI_FIRMWARE_GET_GPIO_CONFIG,
                                 value, 5, &response_words);
  if (ret == 0)
    {
      if (response_words != 5 || value[0] != 0 || value[1] > 1u ||
          value[2] > 1u || value[3] > 1u || value[4] > 1u)
        {
          return -EIO;
        }

      config->direction = value[1];
      config->polarity = value[2];
      config->termination_enabled = value[3] != 0;
      config->termination_pull_up = value[4] != 0;
    }

  return ret;
}

int bcm2835_firmware_gpio_set_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool state)
{
  uint32_t value[2];
  unsigned int response_words;
  int ret;

  ret = firmware_gpio_check(gpio, line);
  if (ret < 0)
    {
      return ret;
    }

  value[0] = BCM2835_FIRMWARE_GPIO_FIRST + line;
  value[1] = state ? 1u : 0u;
  ret = bcm2835_mailbox_property(gpio->mailbox_base,
                                 gpio->mailbox_bus_address,
                                 RPI_FIRMWARE_SET_GPIO_STATE,
                                 value, 2, &response_words);
  return ret < 0 ? ret : firmware_gpio_set_response(value, response_words, 2);
}

int bcm2835_firmware_gpio_set_config(
  struct bcm2835_firmware_gpio_s *gpio, unsigned int line,
  const struct bcm2835_firmware_gpio_config_s *config, bool state)
{
  uint32_t value[6];
  unsigned int response_words;
  int ret;

  if (config == NULL || config->direction > 1u || config->polarity > 1u)
    {
      return -EINVAL;
    }

  ret = firmware_gpio_check(gpio, line);
  if (ret < 0)
    {
      return ret;
    }

  value[0] = BCM2835_FIRMWARE_GPIO_FIRST + line;
  value[1] = config->direction;
  value[2] = config->polarity;
  value[3] = config->termination_enabled ? 1u : 0u;
  value[4] = config->termination_pull_up ? 1u : 0u;
  value[5] = state ? 1u : 0u;
  ret = bcm2835_mailbox_property(gpio->mailbox_base,
                                 gpio->mailbox_bus_address,
                                 RPI_FIRMWARE_SET_GPIO_CONFIG,
                                 value, 6, &response_words);
  return ret < 0 ? ret : firmware_gpio_set_response(value, response_words, 6);
}
