/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/stdint.h"
#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
#  include "sinxos/libs/dtb.h"
#  include "sinxos/libs/fdt.h"
#endif

#include "raspi4b_gpio.h"
#include "drivers/gpio/bcm2711_gpio.h"

#define GPIO_BASE       (CONFIG_DEVICEIO_BASEADDR + 0x200000)
#define GPIO_LEVEL0     0x34
#define GPIO_MIN_SIZE   (GPIO_LEVEL0 + sizeof(uint32_t))

static struct bcm2711_gpio_s g_gpio;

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

  g_gpio.base = NULL;
  g_gpio.size = 0;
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

  g_gpio.base = (volatile uint32_t *)(uintptr_t)address;
  g_gpio.size = (size_t)size;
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

  return g_gpio.base == NULL ? -ENODEV : 0;
}

int raspi4b_gpio_function(unsigned int pin, unsigned int *function)
{
  int ret = gpio_check(pin);

  if (ret < 0 || function == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  return bcm2711_gpio_function(&g_gpio, pin, function);
}

int raspi4b_gpio_read(unsigned int pin, bool *value)
{
  int ret = gpio_check(pin);

  if (ret < 0 || value == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  return bcm2711_gpio_read(&g_gpio, pin, value);
}

int raspi4b_gpio_read_line(unsigned int pin, bool *value)
{
  if (value == NULL)
    {
      return -EINVAL;
    }

  if (g_gpio.base == NULL)
    {
      return -ENODEV;
    }

  return bcm2711_gpio_read(&g_gpio, pin, value);
}

int raspi4b_gpio_input(unsigned int pin)
{
  int ret = gpio_check(pin);
  return ret < 0 ? ret : bcm2711_gpio_input(&g_gpio, pin);
}

int raspi4b_gpio_output(unsigned int pin, bool value)
{
  int ret = gpio_check(pin);
  return ret < 0 ? ret : bcm2711_gpio_output(&g_gpio, pin, value);
}

int raspi4b_gpio_write(unsigned int pin, bool value)
{
  int ret = gpio_check(pin);

  if (ret < 0)
    {
      return ret;
    }

  return bcm2711_gpio_write(&g_gpio, pin, value);
}
