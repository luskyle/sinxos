/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/stdint.h"
#ifdef CONFIG_RASPI4B_PINCTRL
#  include "sinxos/string.h"
#endif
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
#ifdef CONFIG_RASPI4B_PINCTRL
static struct raspi4b_gpio_window_s g_pin_window;
#endif

int raspi4b_gpio_initialize(void)
{
  /* Registration is serialized by the BSP. Never invalidate the mapping
   * while a pin controller or a client still owns it, even with a bad DTB.
   */
  if (g_gpio.pinctrl != NULL || g_gpio.claimed != 0 || g_gpio.reserved != 0)
    {
      return -EBUSY;
    }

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
#ifdef CONFIG_RASPI4B_PINCTRL
  memset(&g_pin_window, 0, sizeof(g_pin_window));
#endif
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

struct bcm2711_gpio_s *raspi4b_gpio_controller(void)
{
  return g_gpio.base == NULL ? NULL : &g_gpio;
}

#ifdef CONFIG_RASPI4B_PINCTRL
int raspi4b_gpio_pinctrl_prepare(struct raspi4b_gpio_window_s *window)
{
  struct raspi4b_gpio_window_s result;
  int ret;
  if (window == NULL)
    {
      return -EINVAL;
    }
  if (g_gpio.pinctrl != NULL || g_gpio.claimed != 0 || g_gpio.reserved != 0)
    {
      return -EBUSY;
    }
  if (g_gpio.base == NULL)
    {
      ret = raspi4b_gpio_initialize();
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = raspi4b_gpio_window(fdt_get(), fdt_get_size(), &result);
  if (ret < 0)
    {
      return ret;
    }
  if ((uintptr_t)g_gpio.base != result.base ||
      g_gpio.size != (g_pin_window.base == 0 ? result.declared_size :
                                               g_pin_window.access_size))
    {
      return -EUCLEAN;
    }
  if (g_pin_window.base != 0 &&
      (g_pin_window.base != result.base ||
       g_pin_window.declared_size != result.declared_size ||
       g_pin_window.access_size != result.access_size ||
       g_pin_window.bcm2711_pull_tail != result.bcm2711_pull_tail ||
       g_pin_window.gpiomem_alias != result.gpiomem_alias))
    {
      return -EUCLEAN;
    }
  g_gpio.size = result.access_size;
  g_pin_window = result;
  *window = result;
  return 0;
}
#endif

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

int raspi4b_gpio_line_function(unsigned int pin, unsigned int *function)
{
  if (function == NULL)
    {
      return -EINVAL;
    }
  if (g_gpio.base == NULL)
    {
      return -ENODEV;
    }

  return bcm2711_gpio_function(&g_gpio, pin, function);
}

int raspi4b_gpio_write_line(unsigned int pin, bool value)
{
  if (g_gpio.base == NULL)
    {
      return -ENODEV;
    }

  return bcm2711_gpio_write(&g_gpio, pin, value);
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
