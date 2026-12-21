/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_irq_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"

#include "raspi4b_gpio_irq_resources.h"
#include "raspi4b_gpio_window.h"

#define GPIO_PATH "/soc/gpio@7e200000"
#define GPIO_IRQ_COUNT 2u

static uint32_t be32(const unsigned char *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | p[3];
}

int raspi4b_gpio_irq_resources(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_gpio_irq_resources_s *resources)
{
  struct raspi4b_gpio_irq_resources_s result = { 0 };
  struct raspi4b_gpio_window_s window;
  const unsigned char *p;
  int length;
  int ret;

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  result.node = dtb_path_offset(fdt, GPIO_PATH);
  if (result.node < 0)
    {
      return -ENODEV;
    }
  ret = raspi4b_gpio_window(fdt, fdt_size, &window);
  if (ret < 0)
    {
      return ret;
    }

  p = dtb_property(fdt, result.node, "interrupt-controller", &length);
  if (p == NULL || length != 0)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, result.node, "#interrupt-cells", &length);
  if (p == NULL || length != sizeof(uint32_t) || be32(p) != 2u)
    {
      return -EINVAL;
    }

  for (unsigned int i = 0; i < GPIO_IRQ_COUNT; i++)
    {
      ret = dtb_gicv2_interrupt(fdt, result.node, i,
                                &result.irq[i], &result.flags[i]);
      if (ret < 0 || result.irq[i] != 145u + i || result.flags[i] != 4u)
        {
          return -EINVAL;
        }
    }
  unsigned int extra_irq;
  unsigned int extra_flags;
  if (dtb_gicv2_interrupt(fdt, result.node, GPIO_IRQ_COUNT,
                          &extra_irq, &extra_flags) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }

  result.base = window.base;
  result.declared_size = window.declared_size;
  result.access_size = window.access_size;
  *resources = result;
  return 0;
}
