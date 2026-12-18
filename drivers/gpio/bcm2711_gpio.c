/****************************************************************************
 * drivers/gpio/bcm2711_gpio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/spinlock.h"

#include "bcm2711_gpio.h"
#include "bcm2711_gpio_internal.h"

#define GPIO_SET0       0x1cu
#define GPIO_CLEAR0     0x28u
#define GPIO_LEVEL0     0x34u
#define GPIO_INPUT      0u
#define GPIO_OUTPUT     1u
#define GPIO_PINS       58u

spinlock_t g_bcm2711_gpio_lock = SP_UNLOCKED;

static int gpio_check(struct bcm2711_gpio_s *gpio, unsigned int pin)
{
  size_t level_end;

  if (pin >= GPIO_PINS)
    {
      return -EINVAL;
    }

  if (gpio == NULL || gpio->base == NULL)
    {
      return -ENODEV;
    }

  level_end = GPIO_LEVEL0 + (pin / 32) * sizeof(uint32_t) + sizeof(uint32_t);
  return gpio->size < level_end ? -EINVAL : 0;
}

static unsigned int gpio_function(struct bcm2711_gpio_s *gpio,
                                  unsigned int pin)
{
  return (gpio->base[pin / 10] >> ((pin % 10) * 3)) & 7u;
}

int bcm2711_gpio_function(struct bcm2711_gpio_s *gpio, unsigned int pin,
                          unsigned int *function)
{
  irqstate_t flags;
  int ret = gpio_check(gpio, pin);

  if (ret < 0 || function == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  *function = gpio_function(gpio, pin);
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return 0;
}

int bcm2711_gpio_read(struct bcm2711_gpio_s *gpio, unsigned int pin,
                      bool *value)
{
  int ret = gpio_check(gpio, pin);

  if (ret < 0 || value == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  *value = (gpio->base[GPIO_LEVEL0 / sizeof(uint32_t) + pin / 32] &
            (1u << (pin % 32))) != 0;
  return 0;
}

static int gpio_direction(struct bcm2711_gpio_s *gpio, unsigned int pin,
                          unsigned int direction, bool value)
{
  irqstate_t flags;
  unsigned int shift;
  uint32_t reg;
  int ret = gpio_check(gpio, pin);

  if (ret < 0)
    {
      return ret;
    }

  flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  if (((gpio->claimed | gpio->reserved) & (UINT64_C(1) << pin)) != 0)
    {
      spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
      return -EBUSY;
    }
  if (gpio_function(gpio, pin) > GPIO_OUTPUT)
    {
      spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
      return -EBUSY;
    }

  if (direction == GPIO_OUTPUT)
    {
      /* Preload the latch before enabling output to avoid a transient. */

      gpio->base[(value ? GPIO_SET0 : GPIO_CLEAR0) / sizeof(uint32_t) +
                 pin / 32] = 1u << (pin % 32);
    }

  shift = (pin % 10) * 3;
  reg = gpio->base[pin / 10];
  gpio->base[pin / 10] = (reg & ~(7u << shift)) | (direction << shift);
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return 0;
}

int bcm2711_gpio_input(struct bcm2711_gpio_s *gpio, unsigned int pin)
{
  return gpio_direction(gpio, pin, GPIO_INPUT, false);
}

int bcm2711_gpio_output(struct bcm2711_gpio_s *gpio, unsigned int pin,
                        bool value)
{
  return gpio_direction(gpio, pin, GPIO_OUTPUT, value);
}

int bcm2711_gpio_write(struct bcm2711_gpio_s *gpio, unsigned int pin,
                       bool value)
{
  irqstate_t flags;
  int ret = gpio_check(gpio, pin);

  if (ret < 0)
    {
      return ret;
    }

  flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  if (((gpio->claimed | gpio->reserved) & (UINT64_C(1) << pin)) != 0)
    {
      spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
      return -EBUSY;
    }
  if (gpio_function(gpio, pin) != GPIO_OUTPUT)
    {
      spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
      return -EPERM;
    }

  gpio->base[(value ? GPIO_SET0 : GPIO_CLEAR0) / sizeof(uint32_t) +
             pin / 32] = 1u << (pin % 32);
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return 0;
}
