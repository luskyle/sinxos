/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/stdint.h"
#include "sinxos/libs/spinlock.h"
#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
#  include "sinxos/libs/dtb.h"
#  include "sinxos/libs/fdt.h"
#endif

#include "raspi4b_gpio.h"

#define GPIO_BASE       (CONFIG_DEVICEIO_BASEADDR + 0x200000)
#define GPIO_SET0       0x1c
#define GPIO_CLEAR0     0x28
#define GPIO_LEVEL0     0x34
#define GPIO_MIN_SIZE   (GPIO_LEVEL0 + sizeof(uint32_t))
#define GPIO_INPUT      0u
#define GPIO_OUTPUT     1u

static volatile uint32_t *g_gpio;
static spinlock_t g_gpio_lock = SP_UNLOCKED;

int raspi4b_gpio_initialize(void)
{
#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
  const void *fdt = fdt_get();
  const unsigned char *cells;
  unsigned long long address;
  unsigned long long size;
  int node;
  int match = -1;
  int length;
  int ret;

  g_gpio = NULL;
  if (fdt == NULL)
    {
      return -ENODEV;
    }

  if (dtb_check(fdt, fdt_get_size()) < 0)
    {
      return -EINVAL;
    }

  node = dtb_path_offset(fdt, "/soc/gpio@7e200000");
  if (node < 0)
    {
      return -ENODEV;
    }

  do
    {
      match = dtb_next_compatible(fdt, match, "brcm,bcm2711-gpio");
    }
  while (match >= 0 && match != node);

  if (match < 0)
    {
      return -ENODEV;
    }

  ret = dtb_node_available_recursive(fdt, node);
  if (ret <= 0)
    {
      return ret == 0 ? -ENODEV : -EINVAL;
    }

  if (dtb_property(fdt, node, "gpio-controller", &length) == NULL ||
      length != 0)
    {
      return -EINVAL;
    }

  cells = dtb_property(fdt, node, "#gpio-cells", &length);
  if (cells == NULL || length != 4 ||
      cells[0] != 0 || cells[1] != 0 || cells[2] != 0 || cells[3] != 2)
    {
      return -EINVAL;
    }

  if (dtb_translate_reg(fdt, node, 0, &address, &size) < 0 ||
      address != GPIO_BASE || size < GPIO_MIN_SIZE ||
      address < CONFIG_DEVICEIO_BASEADDR ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR))
    {
      return -EINVAL;
    }

  g_gpio = (volatile uint32_t *)(uintptr_t)address;
  return 0;
#else
  return -ENOSYS;
#endif
}

static int gpio_check(unsigned int pin)
{
  if (pin < 2 || pin > 27)
    {
      return -EINVAL;
    }

  return g_gpio == NULL ? -ENODEV : 0;
}

static unsigned int gpio_function(unsigned int pin)
{
  return (g_gpio[pin / 10] >> ((pin % 10) * 3)) & 7u;
}

int raspi4b_gpio_function(unsigned int pin, unsigned int *function)
{
  irqstate_t flags;
  int ret = gpio_check(pin);

  if (ret < 0 || function == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  flags = spin_lock_irqsave(&g_gpio_lock);
  *function = gpio_function(pin);
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  return 0;
}

int raspi4b_gpio_read(unsigned int pin, bool *value)
{
  int ret = gpio_check(pin);

  if (ret < 0 || value == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  *value = (g_gpio[GPIO_LEVEL0 / sizeof(uint32_t)] & (1u << pin)) != 0;
  return 0;
}

static int gpio_direction(unsigned int pin, unsigned int direction,
                          bool value)
{
  irqstate_t flags;
  unsigned int shift;
  uint32_t reg;
  int ret = gpio_check(pin);

  if (ret < 0)
    {
      return ret;
    }

  flags = spin_lock_irqsave(&g_gpio_lock);
  if (gpio_function(pin) > GPIO_OUTPUT)
    {
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      return -EBUSY;
    }

  if (direction == GPIO_OUTPUT)
    {
      /* Preload the output latch before selecting output mode. */

      g_gpio[(value ? GPIO_SET0 : GPIO_CLEAR0) / sizeof(uint32_t)] =
        1u << pin;
    }

  shift = (pin % 10) * 3;
  reg = g_gpio[pin / 10];
  g_gpio[pin / 10] = (reg & ~(7u << shift)) | (direction << shift);
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  return 0;
}

int raspi4b_gpio_input(unsigned int pin)
{
  return gpio_direction(pin, GPIO_INPUT, false);
}

int raspi4b_gpio_output(unsigned int pin, bool value)
{
  return gpio_direction(pin, GPIO_OUTPUT, value);
}

int raspi4b_gpio_write(unsigned int pin, bool value)
{
  irqstate_t flags;
  int ret = gpio_check(pin);

  if (ret < 0)
    {
      return ret;
    }

  flags = spin_lock_irqsave(&g_gpio_lock);
  if (gpio_function(pin) != GPIO_OUTPUT)
    {
      spin_unlock_irqrestore(&g_gpio_lock, flags);
      return -EPERM;
    }

  g_gpio[(value ? GPIO_SET0 : GPIO_CLEAR0) / sizeof(uint32_t)] = 1u << pin;
  spin_unlock_irqrestore(&g_gpio_lock, flags);
  return 0;
}
