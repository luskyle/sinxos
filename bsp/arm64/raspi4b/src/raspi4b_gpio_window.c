/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_window.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * BCM2711 pull layout checked against the fixed Linux v6.12 pinctrl source
 * referenced in drivers/pinctrl/README.md. No Linux implementation copied.
 ****************************************************************************/

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"

#include "raspi4b_gpio_window.h"

#define GPIO_BUS_BASE UINT64_C(0x7e200000)
#define GPIO_BASE     (CONFIG_DEVICEIO_BASEADDR + UINT64_C(0x200000))
#define GPIO_SPAN     0xf4u
#define GPIO_PAGE     0x1000u
#define GPIO_LEGACY   0xb4u

static uint32_t be32(const unsigned char *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | p[3];
}

static int compatible(const void *fdt, int node, const char *name)
{
  int match = -1;
  while ((match = dtb_next_compatible(fdt, match, name)) >= 0)
    {
      if (match == node)
        {
          return 1;
        }
    }
  return match == DTB_ERR_NOTFOUND ? 0 : -EINVAL;
}

static int available(const void *fdt, int node)
{
  int ret = dtb_node_available_recursive(fdt, node);
  return ret == 1 ? 0 : ret == 0 ? -ENODEV : -EINVAL;
}

/* Validate the full span, including any documented tail outside reg.
 * The generic reg translator only proves the range actually declared.
 */
static int full_range(const void *fdt, int soc, size_t span)
{
  const unsigned char *p;
  unsigned int matches = 0;
  int parent_cells = dtb_address_cells(fdt, 0);
  int stride;
  int length;
  int offset;
  if ((parent_cells != 1 && parent_cells != 2) ||
      dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1)
    {
      return -ENOTSUP;
    }
  stride = (parent_cells + 2) * 4;
  p = dtb_property(fdt, soc, "ranges", &length);
  if (p == NULL || length <= 0 || length % stride != 0)
    {
      return -EINVAL;
    }
  for (offset = 0; offset < length; offset += stride)
    {
      uint64_t bus = be32(p + offset);
      uint64_t physical = be32(p + offset + 4);
      uint64_t size = be32(p + offset + (parent_cells + 1) * 4);
      if (parent_cells == 2)
        {
          physical = (physical << 32) | be32(p + offset + 8);
        }
      if (size > UINT64_C(0x100000000) - bus)
        {
          return -EINVAL;
        }
      if (bus < GPIO_BUS_BASE + span && GPIO_BUS_BASE < bus + size)
        {
          if (bus > GPIO_BUS_BASE || size < span ||
              GPIO_BUS_BASE - bus > size - span ||
              physical > UINT64_MAX - (GPIO_BUS_BASE - bus) ||
              physical + (GPIO_BUS_BASE - bus) != GPIO_BASE ||
              ++matches > 1)
            {
              return -EINVAL;
            }
        }
    }
  return matches == 1 ? 0 : -EINVAL;
}

static int overlaps(const void *fdt, int soc, int gpio,
                      struct raspi4b_gpio_window_s *window)
{
  int node;
  for (node = dtb_first_child(fdt, soc); node >= 0;
       node = dtb_next_child(fdt, node))
    {
      unsigned int index;
      const void *reg;
      int length;
      int ret = available(fdt, node);
      if (node == gpio || ret == -ENODEV)
        {
          continue;
        }
      if (ret < 0)
        {
          return ret;
        }
      reg = dtb_property(fdt, node, "reg", &length);
      if (reg == NULL && length == DTB_ERR_NOTFOUND)
        {
          continue;
        }
      if (reg == NULL || length <= 0 || length % 8 != 0)
        {
          return -EINVAL;
        }
      for (index = 0; index < (unsigned int)length / 8; index++)
        {
          unsigned long long address;
          unsigned long long size;
          if (dtb_translate_reg(fdt, node, index, &address, &size) < 0)
            {
              return -EINVAL;
            }
          if (size != 0 && address < (uint64_t)window->base +
                                      window->access_size &&
              (uint64_t)window->base < address + size)
            {
              if (compatible(fdt, node, "brcm,bcm2835-gpiomem") != 1 ||
                  length != 8 || address != GPIO_BASE || size != GPIO_PAGE ||
                  window->gpiomem_alias)
                {
                  return -EBUSY;
                }
              window->gpiomem_alias = true;
            }
        }
    }
  return node == DTB_ERR_NOTFOUND ? 0 : -EINVAL;
}

int raspi4b_gpio_window(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_gpio_window_s *window)
{
  struct raspi4b_gpio_window_s result = { 0 };
  const unsigned char *p;
  unsigned long long bus;
  unsigned long long address;
  unsigned long long size;
  int gpio;
  int soc;
  int length;
  int ret;
  if (fdt == NULL || window == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  if (compatible(fdt, 0, "raspberrypi,4-model-b") != 1 ||
      compatible(fdt, 0, "brcm,bcm2711") != 1)
    {
      return -ENODEV;
    }
  gpio = dtb_path_offset(fdt, "/soc/gpio@7e200000");
  soc = dtb_path_offset(fdt, "/soc");
  if (gpio < 0 || soc < 0 || dtb_parent(fdt, soc) != 0 ||
      dtb_parent(fdt, gpio) != soc ||
      compatible(fdt, soc, "simple-bus") != 1 ||
      dtb_next_compatible(fdt, -1, "brcm,bcm2711-gpio") != gpio ||
      dtb_next_compatible(fdt, gpio, "brcm,bcm2711-gpio") != DTB_ERR_NOTFOUND)
    {
      return -ENODEV;
    }
  ret = available(fdt, gpio);
  if (ret < 0)
    {
      return ret;
    }
  p = dtb_property(fdt, gpio, "gpio-controller", &length);
  if (p == NULL || length != 0)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, gpio, "#gpio-cells", &length);
  if (p == NULL || length != 4 || be32(p) != 2)
    {
      return -EINVAL;
    }
  if (dtb_reg(fdt, gpio, 0, &bus, &size) < 0 || bus != GPIO_BUS_BASE ||
      dtb_translate_reg(fdt, gpio, 0, &address, &size) < 0 ||
      address != GPIO_BASE || size > GPIO_PAGE ||
      dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1)
    {
      return -EINVAL;
    }
  result.base = address;
  result.declared_size = size;
  result.bcm2711_pull_tail = size == GPIO_LEGACY;
  if (size < GPIO_SPAN && !result.bcm2711_pull_tail)
    {
      return -EINVAL;
    }
  result.access_size = size < GPIO_SPAN ? GPIO_SPAN : size;
  if (dtb_reg(fdt, gpio, 1, &address, &size) != DTB_ERR_NOTFOUND ||
      result.base < CONFIG_DEVICEIO_BASEADDR ||
      result.base - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      result.access_size >
        CONFIG_DEVICEIO_SIZE - (result.base - CONFIG_DEVICEIO_BASEADDR))
    {
      return -EINVAL;
    }
  ret = full_range(fdt, soc, result.access_size);
  if (ret == 0)
    {
      ret = overlaps(fdt, soc, gpio, &result);
    }
  if (ret == 0)
    {
      *window = result;
    }
  return ret;
}
