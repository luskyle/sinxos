/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_irq_board.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"

#include "raspi4b_gpio.h"
#include "raspi4b_gpio_irq.h"

int raspi4b_gpio_irq_initialize_board(struct raspi4b_gpio_irq_s *owner)
{
  if (owner == NULL)
    {
      return -EINVAL;
    }
  if (owner->identity != NULL)
    {
      return -EBUSY;
    }

  struct bcm2711_gpio_s *gpio = raspi4b_gpio_controller();
  if (gpio == NULL)
    {
      int ret = raspi4b_gpio_initialize();
      if (ret < 0)
        {
          return ret;
        }
      gpio = raspi4b_gpio_controller();
      if (gpio == NULL)
        {
          return -ENODEV;
        }
    }

  struct bcm2711_gpio_irq_io_s io;
  int ret = raspi4b_gpio_irq_mmio_io(gpio, &io);
  if (ret < 0)
    {
      return ret;
    }

  struct raspi4b_gpio_irq_config_s config =
    {
      .fdt = fdt_get(),
      .fdt_size = fdt_get_size(),
      .gpio = gpio,
      .mmio_base = (uintptr_t)gpio->base,
      .mmio_size = gpio->size,
      .io = io
    };
  return raspi4b_gpio_irq_initialize(owner, &config);
}
